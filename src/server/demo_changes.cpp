#include <server/demo_changes.hpp>

#include <algorithm>
#include <array>
#include <random>

namespace server {
namespace {

std::string week_date(Date date) {
    auto text = format_date(date);
    std::replace(text.begin(), text.end(), '-', '.');
    return text;
}

Json generate_changes(int count) {
    using std::chrono::days;
    static constexpr std::array subjects{"Mathematics", "Physics", "Programming", "History"};
    std::mt19937 engine(std::random_device{}());
    std::uniform_int_distribution<int> number(100, 999);
    std::uniform_int_distribution<int> weekday(1, 6);
    std::uniform_int_distribution<int> subject(0, subjects.size() - 1);
    const auto monday = week_start(current_ruz_date());
    auto changes = Json::array();
    for (int i = 1; i <= count; ++i) {
        const auto day = weekday(engine);
        const auto room = number(engine);
        const auto group = Json{{"id", 1900000000 + i}, {"name", "Demo group " + std::to_string(number(engine))}};
        const auto teacher = Json{{"id", 1800000000 + i}, {"full_name", "Demo teacher " + std::to_string(number(engine))}};
        const Json lesson{
            {"subject", subjects[subject(engine)]}, {"time_start", "10:00"}, {"time_end", "11:40"},
            {"groups", Json::array({group})}, {"teachers", Json::array({teacher})},
            {"auditories", Json::array({Json{{"id", room}, {"name", std::to_string(room)}}})}
        };
        const Json entry{{"weekday", day}, {"date", format_date(monday + days(day - 1))},
                         {"lessons", Json::array({lesson})}};
        changes.push_back({
            {"change_id", i},
            {"week", {{"date_start", week_date(monday)}, {"date_end", week_date(monday + days(6))},
                      {"is_odd", true}}},
            {"days", Json::array({entry})},
            {i % 2 ? "group" : "teacher", i % 2 ? group : teacher}
        });
    }
    return changes;
}

}

Json DemoChanges::list(std::int64_t user) {
    std::lock_guard lock(mutex_);
    auto& changes = unread_[user];
    if (changes.is_null()) {
        changes = generate_changes(count_);
    }
    return changes;
}

std::optional<Json> DemoChanges::schedule(std::int64_t user, Target target, Date date) {
    std::lock_guard lock(mutex_);
    const auto it = unread_.find(user);
    if (it == unread_.end()) {
        return std::nullopt;
    }
    const auto key = std::string(type_name(target.type));
    for (const auto& change : it->second) {
        if (change.contains(key) && change.at(key).at("id") == target.id &&
            change.at("week").at("date_start") == week_date(week_start(date))) {
            auto result = change;
            result.erase("change_id");
            return result;
        }
    }
    return std::nullopt;
}

bool DemoChanges::mark_read(std::int64_t user, std::int64_t id) {
    std::lock_guard lock(mutex_);
    const auto it = unread_.find(user);
    if (it == unread_.end() || id > count_) {
        return false;
    }
    auto& changes = it->second;
    const auto item = std::find_if(changes.begin(), changes.end(), [id](const Json& change) {
        return change.at("change_id") == id;
    });
    if (item != changes.end()) {
        changes.erase(item);
    }
    return true;
}

}
