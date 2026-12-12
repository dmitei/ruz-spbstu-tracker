#include <server/application.hpp>
#include <server/config.hpp>

#include <exception>
#include <iostream>
#include <stdexcept>

int main(int argc, char* argv[]) {
    server::Config config;
    try {
        config = server::parse_arguments(argc, argv);
    } catch (const std::invalid_argument& error) {
        std::cerr << error.what() << '\n';
        server::print_usage(std::cerr);
        return 1;
    }

    if (config.help) {
        server::print_usage(std::cout);
        return 0;
    }

    try {
        return server::run(config);
    } catch (const std::exception&) {
        std::cerr << "Could not start the server. Check the server configuration and database connection.\n";
        return 1;
    }
}
