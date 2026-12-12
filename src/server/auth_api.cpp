#include "auth_api.hpp"

#include <common/auth_dto.hpp>
#include <httplib.h>
#include <openssl/rand.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <string>

namespace server {

namespace {

void write_json(httplib::Response& response, int status, const nlohmann::json& body) {
    response.status = status;
    response.set_header("Cache-Control", "no-store");
    response.set_content(body.dump(), "application/json");
}

void issue_token(const httplib::Request& request, httplib::Response& response) {
    common::AuthRequest auth;
    try {
        auth = nlohmann::json::parse(request.body).get<common::AuthRequest>();
    } catch (const nlohmann::json::exception&) {
        write_json(response, 400, common::ErrorResponse{"JSON request must include a string field named username"});
        return;
    }

    if (std::ranges::all_of(auth.username, [](unsigned char ch) { return std::isspace(ch); })) {
        write_json(response, 400, common::ErrorResponse{"Username must not be empty"});
        return;
    }

    std::array<unsigned char, 32> bytes{};
    if (RAND_bytes(bytes.data(), static_cast<int>(bytes.size())) != 1) {
        write_json(response, 500, common::ErrorResponse{"Could not generate token"});
        return;
    }

    constexpr char hex[] = "0123456789abcdef";
    std::string token;
    token.reserve(bytes.size() * 2);
    for (auto byte : bytes) {
        token.push_back(hex[byte >> 4]);
        token.push_back(hex[byte & 0x0f]);
    }
    write_json(response, 201, common::AuthResponse{std::move(token)});
}

}

void register_auth_routes(httplib::Server& http) {
    http.Post("/api/v1/auth/token", issue_token);
}

}
