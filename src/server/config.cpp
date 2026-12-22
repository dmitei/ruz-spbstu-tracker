#include <server/config.hpp>

#include <charconv>
#include <ostream>
#include <stdexcept>
#include <string_view>

namespace server {

Config parse_arguments(int argc, char* argv[]) {
    Config config;
    for (int i = 1; i < argc; ++i) {
        const std::string_view option = argv[i];
        if (option == "--help") {
            config.help = true;
            continue;
        }
        if (option == "--demo-changes" &&
            (i + 1 == argc || std::string_view(argv[i + 1]).starts_with("--"))) {
            config.demo_changes = 3;
            continue;
        }
        if (option != "--mode" && option != "--monitor-shard" &&
            option != "--monitor-interval" && option != "--demo-changes" &&
            option != "--host" && option != "--port" && option != "--database-url" &&
            option != "--ruz-host") {
            throw std::invalid_argument("Unknown option: " + std::string(option));
        }
        if (i + 1 == argc || std::string_view(argv[i + 1]).starts_with("--") ||
            std::string_view(argv[i + 1]).empty()) {
            throw std::invalid_argument(std::string(option) + " requires a value");
        }

        const std::string_view value = argv[++i];
        if (option == "--mode") {
            if (value == "api") {
                config.mode = RunMode::api;
            } else if (value == "monitor") {
                config.mode = RunMode::monitor;
            } else if (value == "combined") {
                config.mode = RunMode::combined;
            } else {
                throw std::invalid_argument("--mode must be api, monitor or combined");
            }
        } else if (option == "--monitor-shard") {
            const auto end = value.data() + value.size();
            const auto index = std::from_chars(value.data(), end, config.shard_index);
            if (index.ec != std::errc{} || index.ptr == end || *index.ptr != '/') {
                throw std::invalid_argument("--monitor-shard requires INDEX/COUNT");
            }
            const auto count = std::from_chars(index.ptr + 1, end, config.shard_count);
            if (count.ec != std::errc{} || count.ptr != end || config.shard_index < 0 ||
                config.shard_index >= config.shard_count) {
                throw std::invalid_argument("--monitor-shard requires 0 <= INDEX < COUNT");
            }
        } else if (option == "--host") {
            config.host = value;
        } else if (option == "--port") {
            const auto end = value.data() + value.size();
            const auto parsed = std::from_chars(value.data(), end, config.port);
            if (parsed.ec != std::errc{} || parsed.ptr != end ||
                config.port < 1 || config.port > 65535) {
                throw std::invalid_argument("--port must be an integer between 1 and 65535");
            }
        } else if (option == "--monitor-interval" || option == "--demo-changes") {
            int number{};
            const auto end = value.data() + value.size();
            const auto parsed = std::from_chars(value.data(), end, number);
            const bool demo = option == "--demo-changes";
            if (parsed.ec != std::errc{} || parsed.ptr != end ||
                number < (demo ? 0 : 1) || number > (demo ? 50 : 86400)) {
                throw std::invalid_argument(demo ? "--demo-changes must be between 0 and 50"
                                                 : "--monitor-interval must be between 1 and 86400 seconds");
            }
            (demo ? config.demo_changes : config.monitor_interval) = number;
        } else if (option == "--database-url") {
            config.database_url = value;
        } else {
            if (value.find_first_of("/?#:@ \t\r\n") != std::string_view::npos) {
                throw std::invalid_argument("--ruz-host must be an HTTPS hostname without a scheme or path");
            }
            config.ruz_host = value;
        }
    }
    if (!config.help && config.mode == RunMode::monitor && config.database_url.empty()) {
        throw std::invalid_argument("Monitor mode requires --database-url");
    }
    return config;
}

void print_usage(std::ostream& output) {
    output << "Usage: server [--mode combined|api|monitor] [--host ADDRESS] [--port PORT] [--database-url URL] "
              "[--ruz-host HOSTNAME] [--monitor-interval SECONDS] [--monitor-shard INDEX/COUNT] [--demo-changes [COUNT]] [--help]\n"
           << "Default mode: combined (API and monitor). Default shard: 0/1.\n"
           << "Default listener: 0.0.0.0:8080\n"
           << "Default RUZ host: ruz.spbstu.ru (HTTPS)\n"
           << "Monitor interval: 300 seconds by default. Demo mode generates 3 changes by default.\n"
           << "Set --database-url to enable registration, favorites and notifications.\n";
}

}
