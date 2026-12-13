#include <server/application.hpp>

#include <server/database/database.hpp>
#include <server/ruz/ruz_client.hpp>
#include <server/routes.hpp>

#include <httplib.h>

#include <iostream>
#include <optional>

namespace server {

int run(const Config& config) {
    std::optional<Database> database;
    if (!config.database_url.empty()) {
        database.emplace(config.database_url);
    }

    const RuzClient ruz(config.ruz_host);
    httplib::Server http;
    http.set_payload_max_length(16 * 1024);
    register_all_routes(http, ruz, database ? &*database : nullptr);

    if (!http.bind_to_port(config.host, config.port)) {
        std::cerr << "Could not bind server to " << config.host << ':' << config.port << '\n';
        return 1;
    }
    std::cout << "Server listening on " << config.host << ':' << config.port << std::endl;
    if (!http.listen_after_bind()) {
        std::cerr << "Server listener stopped unexpectedly\n";
        return 1;
    }
    return 0;
}

}
