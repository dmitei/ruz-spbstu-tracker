#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace server {

using Date = std::chrono::sys_days;
using Json = nlohmann::json;

enum class TargetType { group, teacher };

struct Target {
    TargetType type;
    std::int64_t id;
};

struct NamedTarget {
    Target target;
    std::string name;
};

constexpr std::string_view type_name(TargetType type) {
    return type == TargetType::group ? "group" : "teacher";
}

Date parse_date(std::string_view value);
Date current_ruz_date();

class RuzClient {
public:
    explicit RuzClient(std::string host);
    Json groups() const;
    Json teachers() const;
    std::optional<NamedTarget> find_target(Target target) const;
    std::optional<Json> schedule(Target target, Date date) const;

private:
    std::string host_;
};

}
