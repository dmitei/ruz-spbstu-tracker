#include <server/ruz_client.hpp>

#include <httplib.h>
#include <common/schedule_dto.hpp>

#include <charconv>
#include <cstdio>
#include <stdexcept>

namespace server {
namespace {

void configure(httplib::SSLClient& https) {
    https.set_connection_timeout(2, 0);
    https.set_read_timeout(3, 0);
    https.set_write_timeout(2, 0);
    https.set_keep_alive(true);
}

std::optional<Json> fetch(httplib::SSLClient& https, const std::string& path, bool target_lookup = false) {
    const auto response = https.Get("/api/v1/ruz/" + path);
    if (response && response->status == 404 && target_lookup) {
        return std::nullopt;
    }
    if (!response || response->status != 200) {
        throw std::runtime_error("RUZ request failed");
    }

    auto json = Json::parse(response->body, nullptr, false);
    if (!json.is_object()) {
        throw std::runtime_error("RUZ returned invalid JSON");
    }
    // RUZ also reports missing group and teacher IDs in a JSON body with HTTP 200.
    if (json.contains("error") && json["error"] == true) {
        if (target_lookup) {
            return std::nullopt;
        }
        throw std::runtime_error("RUZ returned an error");
    }
    return json;
}

std::string resource_path(Target target) {
    return std::string(type_name(target.type)) + "s/" + std::to_string(target.id);
}

}

Date week_start(Date date) {
    return date - std::chrono::days(std::chrono::weekday(date).iso_encoding() - 1);
}

std::string format_date(Date date) {
    const std::chrono::year_month_day calendar(date);
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%04d-%02u-%02u",
                  int(calendar.year()), unsigned(calendar.month()), unsigned(calendar.day()));
    return buffer;
}

Date parse_date(std::string_view value) {
    if (value.size() != 10 || value[4] != '-' || value[7] != '-') {
        throw std::invalid_argument("Date must use the YYYY-MM-DD format");
    }
    const auto number = [](std::string_view part) {
        int result{};
        const auto end = part.data() + part.size();
        const auto parsed = std::from_chars(part.data(), end, result);
        if (parsed.ec != std::errc{} || parsed.ptr != end || part.front() == '-') {
            throw std::invalid_argument("Invalid date");
        }
        return result;
    };
    const auto year = std::chrono::year(number(value.substr(0, 4)));
    const auto date = year / number(value.substr(5, 2)) / number(value.substr(8, 2));
    if (int(year) < 1 || !date.ok()) {
        throw std::invalid_argument("Invalid date");
    }
    return Date(date);
}

Date current_ruz_date() {
    return std::chrono::floor<std::chrono::days>(
        std::chrono::system_clock::now() + std::chrono::hours(3));
}

RuzClient::RuzClient(std::string host) : host_(std::move(host)) {}

Json RuzClient::groups() const {
    httplib::SSLClient https(host_);
    configure(https);
    const auto directory = *fetch(https, "faculties");
    const auto& faculties = directory.at("faculties");
    if (!faculties.is_array()) {
        throw std::runtime_error("RUZ returned an invalid faculty list");
    }

    auto groups = Json::array();
    for (const auto& faculty : faculties) {
        const auto id = faculty.at("id").get<std::int64_t>();
        auto entry = *fetch(https, "faculties/" + std::to_string(id) + "/groups");
        if (!entry.at("faculty").is_object() || !entry.at("groups").is_array()) {
            throw std::runtime_error("RUZ returned an invalid group list");
        }
        groups.push_back(std::move(entry));
    }
    return groups;
}

Json RuzClient::teachers() const {
    httplib::SSLClient https(host_);
    configure(https);
    auto directory = *fetch(https, "teachers");
    if (!directory.at("teachers").is_array()) {
        throw std::runtime_error("RUZ returned an invalid teacher list");
    }
    return directory;
}

std::optional<NamedTarget> RuzClient::find_target(Target target) const {
    httplib::SSLClient https(host_);
    configure(https);
    const auto resource = fetch(https, resource_path(target), true);
    if (!resource) {
        return std::nullopt;
    }
    const char* field = target.type == TargetType::group ? "name" : "full_name";
    return NamedTarget{target, resource->at(field).get<std::string>()};
}

std::optional<Json> RuzClient::schedule(Target target, Date date) const {
    httplib::SSLClient https(host_);
    configure(https);
    const auto week = week_start(date);
    const auto path = target.type == TargetType::group
        ? "scheduler/" + std::to_string(target.id)
        : resource_path(target) + "/scheduler";
    auto schedule = fetch(https, path + "?date=" + format_date(week), true);
    if (schedule) {
        auto expected_week = format_date(week);
        expected_week[4] = expected_week[7] = '.';
        auto expected_end = format_date(week + std::chrono::days(6));
        expected_end[4] = expected_end[7] = '.';
        const auto parsed = schedule->get<common::ScheduleResponse>();
        const auto& owner = target.type == TargetType::group ? parsed.group : parsed.teacher;
        if (parsed.week.date_start != expected_week || parsed.week.date_end != expected_end ||
            !owner || owner->id != target.id) {
            throw std::runtime_error("RUZ returned an invalid schedule");
        }
    }
    return schedule;
}

}
