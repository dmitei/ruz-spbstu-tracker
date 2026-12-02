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

Json sorted_list(const Json& raw, std::string_view label) {
    auto values = Json::array();
    if (raw.is_null()) {
        return values;
    }
    if (!raw.is_array()) {
        throw ApiError(502, "РУЗ вернул некорректный список участников занятия");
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
        throw ApiError(502, "РУЗ вернул некорректное время занятия");
    }
    return date + "T" + time + ":00+03:00";
}

}

Date parse_date(std::string_view value) {
    if (value.size() != 10 || value[4] != '-' || value[7] != '-') {
        throw ApiError(400, "Укажите дату в формате YYYY-MM-DD");
    }
    const auto number = [](std::string_view part) {
        if (part.find_first_not_of("0123456789") != std::string_view::npos) {
            throw ApiError(400, "Некорректная дата");
        }
        int result{};
        std::from_chars(part.data(), part.data() + part.size(), result);
        return result;
    };
    const auto year = std::chrono::year(number(value.substr(0, 4)));
    const auto date = year / number(value.substr(5, 2)) / number(value.substr(8, 2));
    if (!date.ok() || int(year) < 1) {
        throw ApiError(400, "Некорректная дата");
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
            throw ApiError(404, "Группа или преподаватель не найдены");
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
    throw ApiError(502, "Не удалось получить корректные данные от РУЗ");
}

std::string RuzClient::name(const Target& target) {
    try {
        return get(resource_path(target))
            .at(target.type == "group" ? "name" : "full_name").get<std::string>();
    } catch (const Json::exception&) {
        throw ApiError(502, "РУЗ вернул некорректные данные о группе или преподавателе");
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
            throw ApiError(502, "РУЗ вернул расписание на другую неделю");
        }

        auto lessons = Json::array();
        const auto& days = raw.at("days");
        if (days.is_null()) {
            return lessons;
        }
        if (!days.is_array()) {
            throw ApiError(502, "РУЗ вернул некорректное расписание");
        }

        for (const auto& day : days) {
            const auto date = day.at("date").get<std::string>();
            const auto calendar_day = parse_date(date);
            if (calendar_day < week || calendar_day >= week + std::chrono::days(7) ||
                !day.at("lessons").is_array()) {
                throw ApiError(502, "РУЗ вернул некорректные данные о дне занятий");
            }
            for (const auto& lesson : day.at("lessons")) {
                auto location = Json::array();
                const auto& rooms = lesson.at("auditories");
                if (!rooms.is_null() && !rooms.is_array()) {
                    throw ApiError(502, "РУЗ вернул некорректные данные об аудиториях");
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
        throw ApiError(502, "РУЗ вернул некорректные данные о занятии");
    } catch (const ApiError& error) {
        if (error.status == 400) {
            throw ApiError(502, "РУЗ вернул некорректную дату занятия");
        }
        throw;
    }
}

}
