#include "tracker.hpp"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <mutex>
#include <thread>

#include <httplib.h>

namespace server {

namespace {

std::string resource_path(const Target& target) {
    return "/api/v1/ruz/" + target.type + "s/" + std::to_string(target.id);
}

std::string encode_query(std::string_view value) {
    constexpr char hex[] = "0123456789ABCDEF";
    std::string encoded;
    for (const auto byte : value) {
        const auto character = static_cast<unsigned char>(byte);
        if ((character >= 'a' && character <= 'z') ||
            (character >= 'A' && character <= 'Z') ||
            (character >= '0' && character <= '9') || character == '-' || character == '_' ||
            character == '.' || character == '~') {
            encoded.push_back(static_cast<char>(character));
        } else {
            encoded.push_back('%');
            encoded.push_back(hex[character >> 4]);
            encoded.push_back(hex[character & 0x0f]);
        }
    }
    return encoded;
}

Json sorted_list(const Json& raw, std::string_view label) {
    auto values = Json::array();
    if (raw.is_null()) {
        return values;
    }
    if (!raw.is_array()) {
        throw ApiError(502, "RUZ returned an invalid lesson participant list");
    }
    for (const auto& entry : raw) {
        values.push_back({{"id", entry.at("id").get<std::int64_t>()},
                          {"name", entry.at(label).get<std::string>()}});
    }
    std::ranges::sort(values.get_ref<Json::array_t&>(), {}, [](const Json& value) { return value.dump(); });
    return values;
}

std::string timestamp(const std::string& date, const std::string& time) {
    if (time.size() != 5 || time[2] != ':' ||
        time.substr(0, 2).find_first_not_of("0123456789") != std::string::npos ||
        time.substr(3, 2).find_first_not_of("0123456789") != std::string::npos ||
        time.substr(0, 2) > "23" || time.substr(3, 2) > "59") {
        throw ApiError(502, "RUZ returned an invalid lesson time");
    }
    return date + "T" + time + ":00+03:00";
}

}

Date parse_date(std::string_view value) {
    if (value.size() != 10 || value[4] != '-' || value[7] != '-') {
        throw ApiError(400, "Date must use the YYYY-MM-DD format");
    }
    const auto number = [](std::string_view part) {
        if (part.find_first_not_of("0123456789") != std::string_view::npos) {
            throw ApiError(400, "Invalid date");
        }
        int result{};
        std::from_chars(part.data(), part.data() + part.size(), result);
        return result;
    };
    const auto year = std::chrono::year(number(value.substr(0, 4)));
    const auto date = year / number(value.substr(5, 2)) / number(value.substr(8, 2));
    if (!date.ok() || int(year) < 1) {
        throw ApiError(400, "Invalid date");
    }
    return Date(date);
}

std::string format_date(Date date) {
    const auto calendar = std::chrono::year_month_day(date);
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%04d-%02u-%02u",
                  int(calendar.year()), unsigned(calendar.month()), unsigned(calendar.day()));
    return buffer;
}

Date today_in_petersburg() {
    return std::chrono::floor<std::chrono::days>(
        std::chrono::system_clock::now() + std::chrono::hours(3));
}

Date monday_of(Date date) {
    return date - std::chrono::days(std::chrono::weekday(date).iso_encoding() - 1);
}

RuzClient::RuzClient(std::string origin) : origin_(std::move(origin)) {}

Json RuzClient::search(std::string_view type, std::string_view query) {
    if (type != "group" && type != "teacher") {
        throw ApiError(400, "Search type must be group or teacher");
    }
    const auto key = type == "group" ? "groups" : "teachers";
    auto response = get("/api/v1/ruz/search/" + std::string(key) + "?q=" + encode_query(query));
    if (!response.contains(key) || response.at(key).is_null()) {
        return Json::array();
    }
    if (!response.at(key).is_array()) {
        throw ApiError(502, "RUZ returned invalid search results");
    }
    Json results = Json::array();
    try {
        for (const auto& item : response.at(key)) {
            results.push_back({
                {"id", item.at("id")},
                {"name", item.at(type == "group" ? "name" : "full_name")},
                {"type", type}
            });
        }
    } catch (const Json::exception&) {
        throw ApiError(502, "RUZ returned invalid search results");
    }
    return results;
}

Json RuzClient::get(const std::string& path) {
    using namespace std::chrono_literals;
    static std::mutex throttle;
    static auto next_request = std::chrono::steady_clock::now();

    httplib::Client http(origin_);
    http.set_connection_timeout(1, 0);
    http.set_read_timeout(1, 500000);
    http.set_write_timeout(1, 0);
    for (int attempt = 0; attempt < 2; ++attempt) {
        {
            std::lock_guard lock(throttle);
            std::this_thread::sleep_until(next_request);
            next_request = std::chrono::steady_clock::now() + 150ms;
        }
        const auto response = http.Get(path);
        if (!response || response->status == 429 || response->status >= 500) {
            if (attempt == 0) {
                std::this_thread::sleep_for(250ms);
            }
            continue;
        }
        if (response->status == 404) {
            throw ApiError(404, "Group or teacher was not found");
        }
        if (response->status != 200) {
            break;
        }
        auto json = Json::parse(response->body, nullptr, false);
        if (json.is_object()) {
            return json;
        }
        break;
    }
    throw ApiError(502, "RUZ did not return valid data");
}

std::string RuzClient::name(const Target& target) {
    try {
        return get(resource_path(target))
            .at(target.type == "group" ? "name" : "full_name").get<std::string>();
    } catch (const Json::exception&) {
        throw ApiError(502, "RUZ returned invalid group or teacher data");
    }
}

Json RuzClient::schedule(const Target& target, Date week) {
    const auto path = target.type == "group"
        ? "/api/v1/ruz/scheduler/" + std::to_string(target.id)
        : resource_path(target) + "/scheduler";
    const auto raw = get(path + "?date=" + format_date(week));
    try {
        auto expected_week = format_date(week);
        std::ranges::replace(expected_week, '-', '.');
        if (raw.at("week").at("date_start") != expected_week) {
            throw ApiError(502, "RUZ returned a schedule for a different week");
        }

        auto lessons = Json::array();
        const auto& days = raw.at("days");
        if (days.is_null()) {
            return lessons;
        }
        if (!days.is_array()) {
            throw ApiError(502, "RUZ returned an invalid schedule");
        }

        for (const auto& day : days) {
            const auto date = day.at("date").get<std::string>();
            const auto calendar_day = parse_date(date);
            if (calendar_day < week || calendar_day >= week + std::chrono::days(7) ||
                !day.at("lessons").is_array()) {
                throw ApiError(502, "RUZ returned invalid schedule day data");
            }
            for (const auto& lesson : day.at("lessons")) {
                auto location = Json::array();
                const auto& rooms = lesson.at("auditories");
                if (!rooms.is_null() && !rooms.is_array()) {
                    throw ApiError(502, "RUZ returned invalid location data");
                }
                for (const auto& room : rooms) {
                    auto name = room.at("name").get<std::string>();
                    if (room.contains("building") && !room.at("building").is_null()) {
                        name = room.at("building").at("name").get<std::string>() + ", " + name;
                    }
                    location.push_back(name);
                }
                std::ranges::sort(location.get_ref<Json::array_t&>(), std::less<>{});
                auto groups = sorted_list(lesson.at("groups"), "name");
                if (groups.empty() && target.type == "group") {
                    groups.push_back({{"id", target.id}});
                }
                lessons.push_back({
                    {"id", lesson.value("id", Json(nullptr))},
                    {"name", lesson.at("subject").get<std::string>()},
                    {"start_time", timestamp(date, lesson.at("time_start").get<std::string>())},
                    {"end_time", timestamp(date, lesson.at("time_end").get<std::string>())},
                    {"location", location},
                    {"groups", groups},
                    {"teachers", sorted_list(lesson.at("teachers"), "full_name")},
                    {"lesson_type", lesson.value("typeObj", Json(nullptr))},
                    {"additional_info", lesson.value("additional_info", Json(nullptr))}
                });
            }
        }
        return lessons;
    } catch (const Json::exception&) {
        throw ApiError(502, "RUZ returned invalid lesson data");
    } catch (const ApiError& error) {
        if (error.status == 400) {
            throw ApiError(502, "RUZ returned an invalid lesson date");
        }
        throw;
    }
}

}
