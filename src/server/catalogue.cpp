#include <server/database.hpp>

#include <pqxx/pqxx>

namespace server {

std::optional<Json> Database::catalogue(TargetType type) const {
    pqxx::connection connection(url_);
    pqxx::read_transaction tx(connection);
    const auto rows = tx.exec(type == TargetType::group ? R"sql(
        SELECT jsonb_agg(jsonb_build_object(
            'faculty', jsonb_build_object('id', f.ruz_id, 'name', f.name, 'abbr', f.abbr),
            'groups', coalesce(entries.items, '[]'::jsonb)) ORDER BY f.position)
        FROM faculties f LEFT JOIN (
            SELECT faculty_id, jsonb_agg(data ORDER BY position) AS items
            FROM groups WHERE position IS NOT NULL GROUP BY faculty_id
        ) entries ON entries.faculty_id = f.id
        WHERE f.position IS NOT NULL
    )sql" : R"sql(
        SELECT jsonb_build_object('teachers', jsonb_agg(
            CASE WHEN data ? 'ruz_oid' THEN (data - 'ruz_oid') || jsonb_build_object('oid', data->'ruz_oid')
                 ELSE data END ORDER BY position))
        FROM professors WHERE position IS NOT NULL HAVING count(*) > 0
    )sql");
    if (rows.empty() || rows[0][0].is_null()) {
        return std::nullopt;
    }
    return Json::parse(rows[0][0].as<std::string>());
}

void Database::save_catalogue(TargetType type, const Json& data) const {
    pqxx::connection connection(url_);
    pqxx::work tx(connection);
    // Keep unlisted objects for existing favourites and historical schedules.
    tx.exec(R"sql(
        INSERT INTO catalogue_updates (kind, updated_at) VALUES ($1, now())
        ON CONFLICT (kind) DO UPDATE SET updated_at = now()
    )sql", pqxx::params{type_name(type)});
    if (type == TargetType::group) {
        const auto body = data.dump();
        tx.exec("UPDATE faculties SET position = NULL WHERE position IS NOT NULL");
        tx.exec("UPDATE groups SET position = NULL WHERE position IS NOT NULL");
        tx.exec(R"sql(
            INSERT INTO faculties (ruz_id, name, abbr, position)
            SELECT (item->'faculty'->>'id')::integer, item->'faculty'->>'name',
                   item->'faculty'->>'abbr', pos
            FROM jsonb_array_elements($1::jsonb) WITH ORDINALITY AS entry(item, pos)
            ON CONFLICT (ruz_id) DO UPDATE SET name = excluded.name, abbr = excluded.abbr,
                position = excluded.position
        )sql", pqxx::params{body});
        tx.exec(R"sql(
            INSERT INTO groups (faculty_id, ruz_id, data, position)
            SELECT f.id, (g.item->>'id')::integer, g.item, g.pos
            FROM jsonb_array_elements($1::jsonb) AS entry
            JOIN faculties f ON f.ruz_id = (entry->'faculty'->>'id')::integer
            CROSS JOIN LATERAL jsonb_array_elements(entry->'groups') WITH ORDINALITY AS g(item, pos)
            ON CONFLICT (ruz_id) DO UPDATE SET faculty_id = excluded.faculty_id,
                data = excluded.data, position = excluded.position
        )sql", pqxx::params{body});
    } else {
        tx.exec("UPDATE professors SET position = NULL WHERE position IS NOT NULL");
        tx.exec(R"sql(
            INSERT INTO professors (ruz_id, data, position)
            SELECT (item->>'id')::integer,
                   CASE WHEN item ? 'oid' THEN (item - 'oid') || jsonb_build_object('ruz_oid', item->'oid')
                        ELSE item END, pos
            FROM jsonb_array_elements($1::jsonb) WITH ORDINALITY AS entry(item, pos)
            ON CONFLICT (ruz_id) DO UPDATE SET data = excluded.data, position = excluded.position
        )sql", pqxx::params{data.at("teachers").dump()});
    }
    tx.commit();
}

std::vector<TargetType> Database::stale_catalogues() const {
    pqxx::connection connection(url_);
    pqxx::read_transaction tx(connection);
    std::vector<TargetType> types;
    for (const auto& row : tx.exec(
             "SELECT kind FROM catalogue_updates WHERE updated_at < now() - interval '1 hour'")) {
        types.push_back(row[0].as<std::string>() == "group" ? TargetType::group : TargetType::teacher);
    }
    return types;
}

std::optional<NamedTarget> Database::cached_target(Target target) const {
    pqxx::connection connection(url_);
    pqxx::read_transaction tx(connection);
    const auto rows = tx.exec(target.type == TargetType::group
        ? "SELECT data->>'name' FROM groups WHERE ruz_id = $1 AND position IS NOT NULL"
        : "SELECT data->>'full_name' FROM professors WHERE ruz_id = $1 AND position IS NOT NULL",
        pqxx::params{target.id});
    if (rows.empty()) {
        return std::nullopt;
    }
    return NamedTarget{target, rows[0][0].as<std::string>()};
}

}
