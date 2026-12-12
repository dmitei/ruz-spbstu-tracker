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
        if (option != "--host" && option != "--port" && option != "--database-url" &&
            option != "--ruz-host") {
            throw std::invalid_argument("Unknown option: " + std::string(option));
        }
        if (i + 1 == argc || std::string_view(argv[i + 1]).starts_with("--") ||
            std::string_view(argv[i + 1]).empty()) {
            throw std::invalid_argument(std::string(option) + " requires a value");
        }

        const std::string_view value = argv[++i];
        if (option == "--host") {
            config.host = value;
        } else if (option == "--port") {
            const auto end = value.data() + value.size();
            const auto parsed = std::from_chars(value.data(), end, config.port);
            if (parsed.ec != std::errc{} || parsed.ptr != end ||
                config.port < 1 || config.port > 65535) {
                throw std::invalid_argument("--port must be an integer between 1 and 65535");
            }
        } else if (option == "--database-url") {
            config.database_url = value;
        } else {
            if (value.find_first_of("/?#:@ \t\r\n") != std::string_view::npos) {
                throw std::invalid_argument("--ruz-host must be an HTTPS hostname without a scheme or path");
            }
            config.ruz_host = value;
        }
    }
    return config;
}

void print_usage(std::ostream& output) {
    output << "Usage: server [--host ADDRESS] [--port PORT] [--database-url URL] "
              "[--ruz-host HOSTNAME] [--help]\n"
           << "Default listener: 0.0.0.0:8080\n"
           << "Default RUZ host: ruz.spbstu.ru (HTTPS)\n"
           << "Set --database-url to enable registration and favorites.\n";
}

}
