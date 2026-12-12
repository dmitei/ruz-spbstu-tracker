#pragma once

#include <iosfwd>
#include <string>

namespace server {

struct Config {
    std::string host = "0.0.0.0";
    int port = 8080;
    std::string database_url;
    std::string ruz_host = "ruz.spbstu.ru";
    bool help = false;
};

Config parse_arguments(int argc, char* argv[]);
void print_usage(std::ostream& output);

}
