#include <server/database.hpp>

#include <server/schema.hpp>
#include <pqxx/pqxx>
#include <openssl/sha.h>
#include <array>

namespace server {

namespace {

std::string sha256(const std::string& value) {
    std::array<unsigned char, SHA256_DIGEST_LENGTH> bytes{};
    if (!SHA256(reinterpret_cast<const unsigned char*>(value.data()), value.size(), bytes.data())) {
        throw std::runtime_error("Could not calculate SHA-256");
    }
    constexpr char hex[] = "0123456789abcdef";
    std::string digest;
    digest.reserve(bytes.size() * 2);
    for (auto byte : bytes) {
        digest.push_back(hex[byte >> 4]);
        digest.push_back(hex[byte & 15]);
    }
    return digest;
}

Json favorite_json(const pqxx::row_ref& row) {
    return {
        {"id", row["id"].as<std::int64_t>()},
        {"type", row["type"].as<std::string>()},
        {"object", {
            {"id", row["object_id"].as<std::int64_t>()},
            {"name", row["name"].as<std::string>()}
        }}
    };
}

}

Database::Database(std::string url) : url_(std::move(url)) {
    pqxx::connection connection(url_);
    pqxx::work transaction(connection);
    transaction.exec("SELECT pg_advisory_xact_lock(706423871)");
    transaction.exec(schema);
    transaction.commit();
}

bool Database::register_user(const std::string& name, const std::string& token) const {
    pqxx::connection connection(url_);
    pqxx::work transaction(connection);
    const auto inserted = transaction.exec(R"sql(
        INSERT INTO users (name, token) VALUES ($1, $2)
        ON CONFLICT (name) DO NOTHING RETURNING id
    )sql", pqxx::params{name, sha256(token)});
    transaction.commit();
    return !inserted.empty();
}

std::optional<std::int64_t> Database::find_user(const std::string& token) const {
    pqxx::connection connection(url_);
    pqxx::read_transaction transaction(connection);
    const auto result = transaction.exec(
        "SELECT id FROM users WHERE token = $1", pqxx::params{sha256(token)});
    if (result.empty()) {
        return std::nullopt;
    }
    return result.front()[0].as<std::int64_t>();
}

Json Database::list_favorites(std::int64_t user_id) const {
    pqxx::connection connection(url_);
    pqxx::read_transaction transaction(connection);
    const auto result = transaction.exec(
        "SELECT id, type, object_id, name FROM favourite_targets WHERE user_id = $1 ORDER BY id",
        pqxx::params{user_id});
    Json favorites = Json::array();
    for (const auto& row : result) {
        favorites.push_back(favorite_json(row));
    }
    return favorites;
}

std::optional<Json> Database::add_favorite(std::int64_t user_id, const NamedTarget& target) const {
    pqxx::connection connection(url_);
    pqxx::work transaction(connection);
    const bool group = target.target.type == TargetType::group;
    transaction.exec(group ? R"sql(
        INSERT INTO groups (faculty_id, ruz_id, data)
        SELECT id, $1::bigint, jsonb_build_object('id', $1::bigint, 'name', $2::text)
        FROM faculties WHERE ruz_id = 0
        ON CONFLICT (ruz_id) DO NOTHING
    )sql" : R"sql(
        INSERT INTO professors (ruz_id, data)
        VALUES ($1::bigint, jsonb_build_object('id', $1::bigint, 'full_name', $2::text))
        ON CONFLICT (ruz_id) DO NOTHING
    )sql", pqxx::params{target.target.id, target.name});
    const auto result = transaction.exec(R"sql(
        INSERT INTO favourites (user_id, name, group_id, professor_id)
        VALUES ($1, $2, CASE WHEN $3 THEN (SELECT id FROM groups WHERE ruz_id = $4) END,
                        CASE WHEN NOT $3 THEN (SELECT id FROM professors WHERE ruz_id = $4) END)
        ON CONFLICT DO NOTHING RETURNING id
    )sql", pqxx::params{user_id, target.name, group, target.target.id});
    transaction.commit();
    if (result.empty()) {
        return std::nullopt;
    }
    return Json{{"id", result[0][0].as<std::int64_t>()}, {"type", type_name(target.target.type)},
                {"object", {{"id", target.target.id}, {"name", target.name}}}};
}

bool Database::remove_favorite(std::int64_t user_id, std::int64_t favorite_id) const {
    pqxx::connection connection(url_);
    pqxx::work transaction(connection);
    const auto removed = transaction.exec(
        "DELETE FROM favourites WHERE user_id = $1 AND id = $2 RETURNING id",
        pqxx::params{user_id, favorite_id});
    transaction.commit();
    return !removed.empty();
}

std::optional<Json> Database::cached_schedule(std::int64_t user, Target target, Date date) const {
    pqxx::connection connection(url_);
    pqxx::read_transaction tx(connection);
    const auto rows = tx.exec(R"sql(
        SELECT p.payload FROM favourite_targets f
        JOIN schedule s ON s.group_id = f.group_id OR s.professor_id = f.professor_id
        JOIN schedule_payloads p ON p.id = s.id
        WHERE f.user_id = $1 AND f.type = $2 AND f.object_id = $3
          AND s.date_start = $4
    )sql", pqxx::params{user, type_name(target.type), target.id, format_date(week_start(date))});
    if (rows.empty()) {
        return std::nullopt;
    }
    return Json::parse(rows[0][0].as<std::string>());
}

namespace {

std::optional<std::int64_t> insert_snapshot(pqxx::work& tx, const pqxx::row_ref& owner,
                                           const Json& schedule, const std::string& hash) {
    const auto& week = schedule.at("week");
    auto details = schedule;
    details.erase("week");
    details.erase("days");
    const auto rows = tx.exec(R"sql(
        INSERT INTO schedule (group_id, professor_id, date_start, date_end, is_odd, days, days_hash, details)
        VALUES (nullif($1::bigint, 0), nullif($2::bigint, 0), to_date($3, 'YYYY.MM.DD'),
                to_date($4, 'YYYY.MM.DD'), $5, $6, $7, $8)
        ON CONFLICT DO NOTHING RETURNING id
    )sql", pqxx::params{owner["group_id"].as<std::int64_t>(0), owner["professor_id"].as<std::int64_t>(0),
                        week.at("date_start").get<std::string>(), week.at("date_end").get<std::string>(),
                        week.at("is_odd").get<bool>(), schedule.at("days").dump(), hash, details.dump()});
    if (rows.empty()) {
        return std::nullopt;
    }
    return rows[0][0].as<std::int64_t>();
}

}

void Database::track_schedule(std::int64_t user, Target target, const Json& schedule) const {
    pqxx::connection connection(url_);
    pqxx::work tx(connection);
    const auto rows = tx.exec(R"sql(
        SELECT group_id, professor_id FROM favourite_targets
        WHERE user_id = $1 AND type = $2 AND object_id = $3
    )sql", pqxx::params{user, type_name(target.type), target.id});
    if (!rows.empty()) {
        // A first view establishes the baseline and never emits a notification.
        insert_snapshot(tx, rows[0], schedule, sha256(schedule.at("days").dump()));
    }
    tx.commit();
}

std::vector<ScheduleCheck> Database::due_schedules(int interval_seconds, int shard_index, int shard_count) const {
    pqxx::connection connection(url_);
    pqxx::read_transaction tx(connection);
    const auto rows = tx.exec(R"sql(
        SELECT s.id, s.group_id IS NOT NULL, coalesce(g.ruz_id, p.ruz_id),
               to_char(s.date_start, 'YYYY-MM-DD')
        FROM schedule s LEFT JOIN groups g ON g.id = s.group_id
        LEFT JOIN professors p ON p.id = s.professor_id
        WHERE s.updated_at <= now() - make_interval(secs => $1)
          AND mod(coalesce(g.ruz_id, p.ruz_id), $3::integer) = $2
          AND EXISTS (SELECT 1 FROM favourites f
                      WHERE f.group_id = s.group_id OR f.professor_id = s.professor_id)
        ORDER BY s.updated_at, s.id
    )sql", pqxx::params{interval_seconds, shard_index, shard_count});
    std::vector<ScheduleCheck> checks;
    for (const auto& row : rows) {
        const auto type = row[1].as<bool>() ? TargetType::group : TargetType::teacher;
        checks.push_back({row[0].as<std::int64_t>(), {type, row[2].as<std::int64_t>()},
                          parse_date(row[3].as<std::string>())});
    }
    return checks;
}

void Database::refresh_schedule(const ScheduleCheck& check, const Json& schedule) const {
    const auto hash = sha256(schedule.at("days").dump());
    pqxx::connection connection(url_);
    pqxx::work tx(connection);
    // A concurrent monitor may already have superseded the snapshot during the HTTP call.
    const auto rows = tx.exec(R"sql(
        SELECT group_id, professor_id, days_hash FROM schedule
        WHERE id = $1 FOR UPDATE
    )sql", pqxx::params{check.id});
    if (rows.empty()) {
        return;
    }
    if (rows[0]["days_hash"].as<std::string>() == hash) {
        tx.exec("UPDATE schedule SET updated_at = now() WHERE id = $1", pqxx::params{check.id});
    } else {
        // Archive and replace the entire week atomically. IDs never change for readers.
        tx.exec(R"sql(
            INSERT INTO schedule_history (id, payload, days_hash, updated_at)
            SELECT s.id, p.payload, s.days_hash, s.updated_at
            FROM schedule s JOIN schedule_payloads p USING (id) WHERE s.id = $1
        )sql", pqxx::params{check.id});
        tx.exec(R"sql(
            WITH archived AS (
                DELETE FROM notifications WHERE schedule_id = $1
                RETURNING id, user_id, schedule_id, created_at, read_at
            ) INSERT INTO notification_history SELECT * FROM archived
        )sql", pqxx::params{check.id});
        tx.exec("DELETE FROM schedule WHERE id = $1", pqxx::params{check.id});
        const auto id = insert_snapshot(tx, rows[0], schedule, hash).value();
        tx.exec(R"sql(
            INSERT INTO notifications (user_id, schedule_id)
            SELECT f.user_id, s.id FROM schedule s JOIN favourites f
            ON s.group_id = f.group_id OR s.professor_id = f.professor_id
            WHERE s.id = $1
        )sql", pqxx::params{id});
    }
    tx.commit();
}

Json Database::list_changes(std::int64_t user) const {
    pqxx::connection connection(url_);
    pqxx::read_transaction tx(connection);
    const auto rows = tx.exec(R"sql(
        SELECT id, payload FROM unread_changes WHERE user_id = $1 ORDER BY id DESC
    )sql", pqxx::params{user});
    auto changes = Json::array();
    for (const auto& row : rows) {
        auto change = Json::parse(row[1].as<std::string>());
        change["change_id"] = row[0].as<std::int64_t>();
        changes.push_back(std::move(change));
    }
    return changes;
}

bool Database::mark_change_read(std::int64_t user, std::int64_t id) const {
    pqxx::connection connection(url_);
    pqxx::work tx(connection);
    auto rows = tx.exec(R"sql(
        UPDATE notifications SET read_at = coalesce(read_at, now())
        WHERE user_id = $1 AND id = $2 RETURNING id
    )sql", pqxx::params{user, id});
    if (rows.empty()) {
        // A separate statement also sees an archive committed while the first UPDATE waited.
        rows = tx.exec(R"sql(
            UPDATE notification_history SET read_at = coalesce(read_at, now())
            WHERE user_id = $1 AND id = $2 RETURNING id
        )sql", pqxx::params{user, id});
    }
    tx.commit();
    return !rows.empty();
}

}
