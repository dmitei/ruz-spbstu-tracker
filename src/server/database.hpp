#pragma once

#include <server/ruz_client.hpp>
#include <vector>

#include <cstdint>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

namespace server {

struct ScheduleCheck {
    std::int64_t id;
    Target target;
    Date week;
};

class Database {
public:
    explicit Database(std::string url);
    bool register_user(const std::string& name, const std::string& token) const;
    std::optional<std::int64_t> find_user(const std::string& token) const;
    nlohmann::json list_favorites(std::int64_t user_id) const;
    std::optional<nlohmann::json> add_favorite(std::int64_t user_id, const NamedTarget& target) const;
    bool remove_favorite(std::int64_t user_id, std::int64_t favorite_id) const;

    std::optional<Json> catalogue(TargetType type) const;
    void save_catalogue(TargetType type, const Json& data) const;
    std::vector<TargetType> stale_catalogues() const;
    std::optional<NamedTarget> cached_target(Target target) const;

    std::optional<Json> cached_schedule(std::int64_t user, Target target, Date date) const;
    void track_schedule(std::int64_t user, Target target, const Json& schedule) const;
    std::vector<ScheduleCheck> due_schedules(int interval_seconds, int shard_index = 0, int shard_count = 1) const;
    void refresh_schedule(const ScheduleCheck& check, const Json& schedule) const;
    Json list_changes(std::int64_t user) const;
    bool mark_change_read(std::int64_t user, std::int64_t id) const;

private:
    std::string url_;
};

}
