#pragma once

#include <server/target.hpp>

#include <chrono>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace server {

using Date = std::chrono::sys_days;
using Json = nlohmann::json;

Date parse_date(std::string_view value);
Date current_ruz_date();
Date week_start(Date date);
std::string format_date(Date date);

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
