#pragma once

#include <iosfwd>
#include <string>

namespace server {

enum class RunMode { combined, api, monitor };

struct Config {
    RunMode mode = RunMode::combined;
    int shard_index = 0;
    int shard_count = 1;
    std::string host = "0.0.0.0";
    int port = 8080;
    std::string database_url;
    std::string ruz_host = "ruz.spbstu.ru";
    int monitor_interval = 300;
    int demo_changes = 0;
    bool help = false;
};

Config parse_arguments(int argc, char* argv[]);
void print_usage(std::ostream& output);

}
