#include "client_config.hpp"

#include <stdexcept>
#include <string_view>

namespace client {

ClientConfig ClientConfig::parse(int argc, const char* const argv[]) {
    ClientConfig config;

    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];

        if (arg == "--help") {
            config.show_help = true;
            return config;
        }

        auto require_value = [&](std::string_view opt_name) -> std::string_view {
            if (i + 1 >= argc) {
                throw std::invalid_argument("Параметр " + std::string(opt_name) + " требует значения");
            }
            return argv[++i];
        };

        if (arg == "--host" || arg == "-h") {
            config.host = std::string(require_value(arg));
        } else if (arg == "--port" || arg == "-p") {
            std::string_view val = require_value(arg);
            try {
                size_t pos = 0;
                int port_int = std::stoi(std::string(val), &pos);
                if (pos != val.size() || port_int < 1 || port_int > 65535) {
                    throw std::out_of_range("");
                }
                config.port = static_cast<uint16_t>(port_int);
            } catch (...) {
                throw std::invalid_argument("Некорректный номер порта: " + std::string(val));
            }
        } else if (arg == "--username" || arg == "-u") {
            config.username = std::string(require_value(arg));
            if (config.username.empty()) {
                throw std::invalid_argument("Имя пользователя не может быть пустым");
            }
        } else {
            throw std::invalid_argument("Неизвестный параметр: " + std::string(arg));
        }
    }

    return config;
}

void ClientConfig::print_help(std::ostream& os) {
    os << "Запуск: client [параметры]\n"
       << "Параметры:\n"
       << "  -h, --host <addr>      Адрес сервера (по умолчанию 127.0.0.1)\n"
       << "  -p, --port <port>      Порт сервера (по умолчанию 8080)\n"
       << "  -u, --username <name>  Имя пользователя (по умолчанию student)\n"
       << "      --help             Показать справку\n";
}

}