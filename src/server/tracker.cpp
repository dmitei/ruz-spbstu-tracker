#include "tracker.hpp"

#include <algorithm>
#include <iostream>
#include <map>
#include <memory>
#include <vector>

#include <libpq-fe.h>

namespace server {

namespace {

using Result = std::unique_ptr<PGresult, decltype(&PQclear)>;

class DatabaseConnection {
public:
    explicit DatabaseConnection(const std::string& url)
        : connection_(connect(url), PQfinish) {
        if (!connection_ || PQstatus(connection_.get()) != CONNECTION_OK) {
            throw std::runtime_error("Could not connect to PostgreSQL");
        }
        PQsetNoticeReceiver(connection_.get(), [](void*, const PGresult*) {}, nullptr);
        run("SET statement_timeout = '10s'");
    }

    Result run(const char* sql, const std::vector<std::string>& params = {}) {
        std::vector<const char*> arguments;
        for (const auto& value : params) {
            arguments.push_back(value.c_str());
        }
        auto* connection = connection_.get();
        Result result(params.empty() ? PQexec(connection, sql)
                                     : PQexecParams(connection, sql, static_cast<int>(arguments.size()),
                                                    nullptr, arguments.data(), nullptr, nullptr, 0),
                      PQclear);
        if (!result || (PQresultStatus(result.get()) != PGRES_COMMAND_OK &&
                        PQresultStatus(result.get()) != PGRES_TUPLES_OK)) {
            const auto* code = result ? PQresultErrorField(result.get(), PG_DIAG_SQLSTATE) : nullptr;
            throw std::runtime_error(code
                ? std::string("PostgreSQL query failed, SQLSTATE ") + code
                : "PostgreSQL query failed");
        }
        return result;
    }

private:
    static PGconn* connect(const std::string& url) {
        const char* keys[] = {"connect_timeout", "dbname", nullptr};
        const char* values[] = {"3", url.c_str(), nullptr};
        return PQconnectdbParams(keys, values, 1);
    }

    std::unique_ptr<PGconn, decltype(&PQfinish)> connection_;
};

Json read_json(const Result& result) {
    return Json::parse(PQgetvalue(result.get(), 0, 0));
}

std::string lesson_key(const Json& lesson) {
    if (!lesson.at("id").is_null()) {
        return Json::array({"id", lesson.at("id")}).dump();
    }
    auto groups = Json::array();
    for (const auto& group : lesson.at("groups")) {
        groups.push_back(group.at("id"));
    }
    std::ranges::sort(groups.get_ref<Json::array_t&>(), std::less<>{});
    return Json::array({groups, lesson.at("start_time"), lesson.at("name")}).dump();
}

using LessonsByKey = std::map<std::string, std::vector<Json>>;

LessonsByKey index_lessons(const Json& lessons) {
    LessonsByKey result;
    for (const auto& lesson : lessons) {
        result[lesson_key(lesson)].push_back(lesson);
    }
    for (auto& [key, entries] : result) {
        std::ranges::sort(entries, {}, [](const Json& value) { return value.dump(); });
    }
    return result;
}

void append_change(Json& changes, const char* type, const Json& before, const Json& after) {
    changes.push_back({{"change_type", type}, {"old_data", before}, {"new_data", after}});
}

}

Json compare_schedules(const Json& before, const Json& after) {
    auto older = index_lessons(before);
    auto newer = index_lessons(after);
    auto changes = Json::array();

    for (auto& [key, previous] : older) {
        auto& current = newer[key];
        std::vector<Json> unmatched;
        for (const auto& lesson : previous) {
            const auto match = std::ranges::find(current, lesson);
            if (match != current.end()) {
                current.erase(match);
            } else {
                unmatched.push_back(lesson);
            }
        }
        const auto modified = std::min(unmatched.size(), current.size());
        for (std::size_t i = 0; i < modified; ++i) {
            append_change(changes, "modified", unmatched[i], current[i]);
        }
        for (std::size_t i = modified; i < unmatched.size(); ++i) {
            append_change(changes, "removed", unmatched[i], nullptr);
        }
        current.erase(current.begin(), current.begin() + modified);
    }
    for (const auto& [key, entries] : newer) {
        for (const auto& lesson : entries) {
            append_change(changes, "added", nullptr, lesson);
        }
    }
    return changes;
}

Tracker::Tracker(std::string database_url, IRuzClient& ruz, std::chrono::seconds cache_ttl)
    : database_url_(std::move(database_url)), ruz_(ruz), cache_ttl_(cache_ttl) {
    DatabaseConnection db(database_url_);
    db.run(R"sql(
        BEGIN;
        SELECT pg_advisory_xact_lock(706423871);
        CREATE TABLE IF NOT EXISTS tracker_users (
            username text PRIMARY KEY
        );
        CREATE TABLE IF NOT EXISTS tracker_favorites (
            id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
            username text NOT NULL REFERENCES tracker_users(username),
            type text NOT NULL CHECK (type IN ('group', 'teacher')),
            object_id bigint NOT NULL CHECK (object_id > 0),
            name text NOT NULL,
            created_at timestamptz NOT NULL DEFAULT clock_timestamp(),
            UNIQUE (username, type, object_id)
        );
        CREATE TABLE IF NOT EXISTS tracker_schedules (
            type text NOT NULL,
            object_id bigint NOT NULL,
            week date NOT NULL,
            lessons jsonb NOT NULL,
            fetched_at timestamptz NOT NULL DEFAULT clock_timestamp(),
            PRIMARY KEY (type, object_id, week)
        );
        CREATE TABLE IF NOT EXISTS tracker_changes (
            id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
            type text NOT NULL,
            object_id bigint NOT NULL,
            change_type text NOT NULL CHECK (change_type IN ('added', 'removed', 'modified')),
            old_data jsonb,
            new_data jsonb,
            detected_at timestamptz NOT NULL DEFAULT clock_timestamp()
        );
        CREATE TABLE IF NOT EXISTS tracker_notifications (
            id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
            username text NOT NULL REFERENCES tracker_users(username),
            change_id bigint NOT NULL REFERENCES tracker_changes(id) ON DELETE CASCADE,
            created_at timestamptz NOT NULL DEFAULT clock_timestamp(),
            is_read boolean NOT NULL DEFAULT false,
            UNIQUE (username, change_id)
        );
        CREATE INDEX IF NOT EXISTS tracker_notifications_user_idx
            ON tracker_notifications (username, created_at DESC, id DESC);
        CREATE INDEX IF NOT EXISTS tracker_changes_target_date_idx
            ON tracker_changes (type, object_id, detected_at, id);
        COMMIT;
    )sql");
}

Json Tracker::search(std::string_view query) {
    if (query.empty() || query.size() > 200) {
        throw ApiError(400, "Search query must contain between 1 and 200 bytes");
    }
    auto results = Json::array();
    for (const auto type : {std::string_view("group"), std::string_view("teacher")}) {
        auto found = ruz_.search(type, query);
        for (auto& item : found) {
            results.push_back(std::move(item));
        }
    }
    return results;
}

Json Tracker::refresh_week(const Target& target, Date week, bool force) {
    DatabaseConnection db(database_url_);
    const std::vector<std::string> target_week{target.type, std::to_string(target.id),
                                               format_date(week)};
    const std::vector<std::string> cache_params{target_week[0], target_week[1], target_week[2],
                                                std::to_string(cache_ttl_.count())};
    const auto read = [&] {
        return db.run(R"sql(
            SELECT lessons,
                   fetched_at > clock_timestamp() - ($4::integer * interval '1 second')
            FROM tracker_schedules
            WHERE type = $1 AND object_id = $2 AND week = $3
        )sql", cache_params);
    };
    const auto fresh = [&](const Result& result) {
        return !force && PQntuples(result.get()) != 0 && *PQgetvalue(result.get(), 0, 1) == 't';
    };

    auto existing = read();
    if (fresh(existing)) {
        return read_json(existing);
    }
    db.run("BEGIN");
    db.run("SELECT pg_advisory_xact_lock(hashtext($1 || ':' || $2 || ':' || $3), 617)",
           target_week);
    existing = read();
    if (fresh(existing)) {
        db.run("COMMIT");
        return read_json(existing);
    }

    auto lessons = ruz_.schedule(target, week);
    if (PQntuples(existing.get()) != 0) {
        const auto changes = compare_schedules(read_json(existing), lessons);
        if (!changes.empty()) {
            db.run(R"sql(
                WITH new_changes AS (
                    INSERT INTO tracker_changes (type, object_id, change_type, old_data, new_data)
                    SELECT $1, $2, change_type, old_data, new_data
                    FROM jsonb_to_recordset($3::jsonb)
                        AS change(change_type text, old_data jsonb, new_data jsonb)
                    RETURNING id
                )
                INSERT INTO tracker_notifications (username, change_id)
                SELECT favorite.username, new_changes.id
                FROM new_changes
                JOIN tracker_favorites AS favorite
                    ON favorite.type = $1 AND favorite.object_id = $2::bigint
                ON CONFLICT (username, change_id) DO NOTHING
            )sql", {target_week[0], target_week[1], changes.dump()});
        }
    }
    db.run(R"sql(
        INSERT INTO tracker_schedules (type, object_id, week, lessons)
        VALUES ($1, $2, $3, $4)
        ON CONFLICT (type, object_id, week) DO UPDATE
        SET lessons = EXCLUDED.lessons, fetched_at = clock_timestamp()
    )sql", {target_week[0], target_week[1], target_week[2], lessons.dump()});
    db.run("COMMIT");
    return lessons;
}

Json Tracker::get_schedule(const Target& target, Date from, Date to) {
    using namespace std::chrono;
    if (to < from || to - from > days(30)) {
        throw ApiError(400, "Date range must be valid and at most 31 days");
    }
    auto lessons = Json::array();
    const auto first = format_date(from);
    const auto last = format_date(to);
    for (auto week = monday_of(from); week <= to; week += days(7)) {
        for (auto& lesson : refresh_week(target, week, false)) {
            const auto date = lesson.at("start_time").get_ref<const std::string&>().substr(0, 10);
            if (date >= first && date <= last) {
                lessons.push_back(std::move(lesson));
            }
        }
    }
    std::ranges::stable_sort(lessons.get_ref<Json::array_t&>(), {}, [](const Json& lesson) {
        return lesson.at("start_time").get_ref<const std::string&>();
    });
    return lessons;
}

Json Tracker::list_favorites(const std::string& username) {
    DatabaseConnection db(database_url_);
    db.run("INSERT INTO tracker_users VALUES ($1) ON CONFLICT DO NOTHING", {username});
    return read_json(db.run(R"sql(
        SELECT COALESCE(jsonb_agg(to_jsonb(favorite) ORDER BY favorite.id), '[]'::jsonb)
        FROM (SELECT id, type, object_id, name FROM tracker_favorites WHERE username = $1)
             AS favorite
    )sql", {username}));
}

Json Tracker::add_favorite(const std::string& username, const Target& target) {
    DatabaseConnection db(database_url_);
    const auto object_id = std::to_string(target.id);
    const auto existing = db.run(
        "SELECT id FROM tracker_favorites WHERE username = $1 AND type = $2 AND object_id = $3",
        {username, target.type, object_id});
    if (PQntuples(existing.get()) != 0) {
        throw ApiError(409, "Object is already in favorites");
    }

    const auto name = ruz_.name(target);
    db.run("BEGIN");
    db.run("INSERT INTO tracker_users VALUES ($1) ON CONFLICT DO NOTHING", {username});
    const auto added = db.run(R"sql(
        WITH favorite AS (
            INSERT INTO tracker_favorites (username, type, object_id, name)
            VALUES ($1, $2, $3, $4)
            ON CONFLICT (username, type, object_id) DO NOTHING
            RETURNING id, type, object_id, name
        ) SELECT to_jsonb(favorite) FROM favorite
    )sql", {username, target.type, object_id, name});
    if (PQntuples(added.get()) == 0) {
        throw ApiError(409, "Object is already in favorites");
    }
    db.run("COMMIT");
    return read_json(added);
}

void Tracker::remove_favorite(const std::string& username, std::int64_t id) {
    DatabaseConnection db(database_url_);
    const auto removed = db.run(
        "DELETE FROM tracker_favorites WHERE username = $1 AND id = $2 RETURNING id",
        {username, std::to_string(id)});
    if (PQntuples(removed.get()) == 0) {
        throw ApiError(404, "Favorite was not found");
    }
}

Json Tracker::list_changes(const std::string& username, const std::string& since) {
    DatabaseConnection db(database_url_);
    db.run("INSERT INTO tracker_users VALUES ($1) ON CONFLICT DO NOTHING", {username});
    return read_json(db.run(R"sql(
        SELECT COALESCE(jsonb_agg(to_jsonb(change) ORDER BY change.detected_at, change.id),
                        '[]'::jsonb)
        FROM tracker_changes AS change
        JOIN tracker_favorites AS favorite
             ON favorite.type = change.type AND favorite.object_id = change.object_id
        WHERE favorite.username = $1
             AND change.detected_at >= COALESCE(NULLIF($2, '')::timestamptz, '-infinity')
    )sql", {username, since}));
}

Json Tracker::list_notifications(const std::string& username) {
    DatabaseConnection db(database_url_);
    db.run("INSERT INTO tracker_users VALUES ($1) ON CONFLICT DO NOTHING", {username});
    return read_json(db.run(R"sql(
        SELECT COALESCE(jsonb_agg(to_jsonb(notification) ORDER BY notification.created_at DESC,
                                   notification.id DESC), '[]'::jsonb)
        FROM (
            SELECT notification.id, notification.change_id, notification.created_at,
                   notification.is_read, change.type, change.object_id,
                   change.change_type, change.old_data, change.new_data,
                   change.detected_at
            FROM tracker_notifications AS notification
            JOIN tracker_changes AS change ON change.id = notification.change_id
            WHERE notification.username = $1
            ORDER BY notification.created_at DESC, notification.id DESC
            LIMIT 200
        ) AS notification
    )sql", {username}));
}

void Tracker::mark_notification_read(const std::string& username, std::int64_t id) {
    DatabaseConnection db(database_url_);
    const auto updated = db.run(R"sql(
        UPDATE tracker_notifications
        SET is_read = true
        WHERE username = $1 AND id = $2
        RETURNING id
    )sql", {username, std::to_string(id)});
    if (PQntuples(updated.get()) == 0) {
        throw ApiError(404, "Notification was not found");
    }
}

void Tracker::poll_changes(const std::atomic_bool& stop) {
    using namespace std::chrono;
    DatabaseConnection db(database_url_);
    const auto targets = db.run("SELECT DISTINCT type, object_id FROM tracker_favorites");
    const auto current = monday_of(today_in_petersburg());

    for (int row = 0; row < PQntuples(targets.get()); ++row) {
        const Target target{PQgetvalue(targets.get(), row, 0),
                            std::stoll(PQgetvalue(targets.get(), row, 1))};
        for (const auto week : {current, current + days(7)}) {
            if (stop.load()) {
                return;
            }
            try {
                refresh_week(target, week, true);
            } catch (const std::exception& error) {
                std::cerr << "Failed to refresh schedule for " << target.type << ' ' << target.id
                          << " (" << format_date(week) << "): " << error.what() << '\n';
            }
        }
    }
}

}
