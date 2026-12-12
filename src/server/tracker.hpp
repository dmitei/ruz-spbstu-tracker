#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace server {

using Date = std::chrono::sys_days;
using Json = nlohmann::json;

struct ApiError : std::runtime_error {
    ApiError(int code, const char* message) : std::runtime_error(message), status(code) {}
    int status;
};

struct Target {
    std::string type;
    std::int64_t id;
};

Date parse_date(std::string_view value);
std::string format_date(Date date);
Date today_in_petersburg();
Date monday_of(Date date);
Json compare_schedules(const Json& before, const Json& after);

class IRuzClient {
public:
    virtual ~IRuzClient() = default;
    virtual Json search(std::string_view type, std::string_view query) = 0;
    virtual std::string name(const Target& target) = 0;
    virtual Json schedule(const Target& target, Date week) = 0;
};

class RuzClient final : public IRuzClient {
public:
    explicit RuzClient(std::string origin);
    Json search(std::string_view type, std::string_view query) override;
    std::string name(const Target& target) override;
    Json schedule(const Target& target, Date week) override;

private:
    Json get(const std::string& path);
    std::string origin_;
};

class Tracker {
public:
    Tracker(std::string database_url, IRuzClient& ruz, std::chrono::seconds cache_ttl);
    Json search(std::string_view query);
    Json get_schedule(const Target& target, Date from, Date to);
    Json list_favorites(const std::string& username);
    Json add_favorite(const std::string& username, const Target& target);
    void remove_favorite(const std::string& username, std::int64_t id);
    Json list_changes(const std::string& username, const std::string& since);
    Json list_notifications(const std::string& username);
    void mark_notification_read(const std::string& username, std::int64_t id);
    void poll_changes(const std::atomic_bool& stop);

private:
    Json refresh_week(const Target& target, Date week, bool force);
    std::string database_url_;
    IRuzClient& ruz_;
    std::chrono::seconds cache_ttl_;
};

}
