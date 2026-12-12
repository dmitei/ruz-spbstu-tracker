#pragma once

#include <server/ruz_client.hpp>

namespace server {

class Database {
public:
    explicit Database(std::string url);
    bool register_user(const std::string& name, const std::string& token) const;
    std::optional<std::int64_t> find_user(const std::string& token) const;
    Json list_favorites(std::int64_t user_id) const;
    std::optional<Json> add_favorite(std::int64_t user_id, const NamedTarget& target) const;
    bool remove_favorite(std::int64_t user_id, std::int64_t favorite_id) const;

private:
    std::string url_;
};

}
