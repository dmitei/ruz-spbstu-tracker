#include <server/database/database.hpp>

#include <pqxx/pqxx>

namespace server {

using Json = nlohmann::json;

namespace {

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
    transaction.exec(R"sql(
        CREATE TABLE IF NOT EXISTS server_users (
            id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
            name text NOT NULL UNIQUE,
            token text NOT NULL UNIQUE
        )
    )sql");
    transaction.exec(R"sql(
        CREATE TABLE IF NOT EXISTS server_favorites (
            id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
            user_id bigint NOT NULL REFERENCES server_users(id) ON DELETE CASCADE,
            type text NOT NULL CHECK (type IN ('group', 'teacher')),
            object_id bigint NOT NULL CHECK (object_id > 0),
            name text NOT NULL,
            UNIQUE (user_id, type, object_id)
        )
    )sql");
    transaction.commit();
}

bool Database::register_user(const std::string& name, const std::string& token) const {
    pqxx::connection connection(url_);
    pqxx::work transaction(connection);
    const auto inserted = transaction.exec(R"sql(
        INSERT INTO server_users (name, token) VALUES ($1, $2)
        ON CONFLICT (name) DO NOTHING RETURNING id
    )sql", pqxx::params{name, token});
    transaction.commit();
    return !inserted.empty();
}

std::optional<std::int64_t> Database::find_user(const std::string& token) const {
    pqxx::connection connection(url_);
    pqxx::read_transaction transaction(connection);
    const auto result = transaction.exec(
        "SELECT id FROM server_users WHERE token = $1", pqxx::params{token});
    if (result.empty()) {
        return std::nullopt;
    }
    return result.front()[0].as<std::int64_t>();
}

Json Database::list_favorites(std::int64_t user_id) const {
    pqxx::connection connection(url_);
    pqxx::read_transaction transaction(connection);
    const auto result = transaction.exec(
        "SELECT id, type, object_id, name FROM server_favorites WHERE user_id = $1 ORDER BY id",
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
    const auto result = transaction.exec(R"sql(
        INSERT INTO server_favorites (user_id, type, object_id, name)
        VALUES ($1, $2, $3, $4)
        ON CONFLICT (user_id, type, object_id) DO NOTHING
        RETURNING id, type, object_id, name
    )sql", pqxx::params{user_id, type_name(target.target.type), target.target.id, target.name});
    transaction.commit();
    if (result.empty()) {
        return std::nullopt;
    }
    return favorite_json(result.front());
}

bool Database::remove_favorite(std::int64_t user_id, std::int64_t favorite_id) const {
    pqxx::connection connection(url_);
    pqxx::work transaction(connection);
    const auto removed = transaction.exec(
        "DELETE FROM server_favorites WHERE user_id = $1 AND id = $2 RETURNING id",
        pqxx::params{user_id, favorite_id});
    transaction.commit();
    return !removed.empty();
}

}
