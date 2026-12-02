#include "auth_api.hpp"

#include <httplib.h>
#include <iostream>

int main() {
    httplib::Server http;
    http.set_payload_max_length(16 * 1024);
    server::register_auth_routes(http);

    constexpr char host[] = "127.0.0.1";
    constexpr int port = 8080;
    if (!http.bind_to_port(host, port)) {
        std::cerr << "Could not bind to " << host << ':' << port << '\n';
        return 1;
    }

    std::cout << "Listening on http://" << host << ':' << port << std::endl;
    return http.listen_after_bind() ? 0 : 1;
}
