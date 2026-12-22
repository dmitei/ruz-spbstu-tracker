#pragma once

#include <server/ruz_client.hpp>

#include <cstdint>
#include <mutex>
#include <unordered_map>

namespace server {

class DemoChanges {
public:
    explicit DemoChanges(int count) : count_(count) {}
    Json list(std::int64_t user);
    std::optional<Json> schedule(std::int64_t user, Target target, Date date);
    bool mark_read(std::int64_t user, std::int64_t id);

private:
    int count_;
    std::mutex mutex_;
    std::unordered_map<std::int64_t, Json> unread_;
};

}
