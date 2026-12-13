#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace server {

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

}
