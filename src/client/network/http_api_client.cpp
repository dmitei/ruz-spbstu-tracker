#include "http_api_client.hpp"

#include <httplib.h>
#include <nlohmann/json.hpp>

namespace client {

HttpApiClient::HttpApiClient(std::string host, uint16_t port, std::chrono::seconds timeout)
    : host_(std::move(host)), port_(port), timeout_(timeout) {}

ApiResult<common::AuthResponse> HttpApiClient::request_token(std::string_view username) {
    httplib::Client cli(host_, port_);
    cli.set_connection_timeout(timeout_);
    cli.set_read_timeout(timeout_);

    common::AuthRequest req;
    req.username = std::string(username);
    std::string body = nlohmann::json(req).dump();

    auto res = cli.Post("/api/v1/auth/token", body, "application/json");

    if (!res) {
        const auto error = res.error();
        if (error == httplib::Error::ConnectionTimeout || error == httplib::Error::Timeout) {
            return ApiResult<common::AuthResponse>::fail("Истекло время ожидания ответа сервера");
        }
        return ApiResult<common::AuthResponse>::fail("Не удалось обменяться данными с сервером");
    }

    int status = res->status;

    // Успешный ответ (200 OK или 201 Created)
    if (status == 200 || status == 201) {
        try {
            auto j = nlohmann::json::parse(res->body);
            common::AuthResponse auth_res = j.get<common::AuthResponse>();
            if (auth_res.token.empty()) {
                return ApiResult<common::AuthResponse>::fail("Сервер вернул пустой токен", status);
            }
            return ApiResult<common::AuthResponse>::ok(std::move(auth_res), status);
        } catch (const nlohmann::json::exception&) {
            return ApiResult<common::AuthResponse>::fail(
                "Сервер вернул некорректный JSON или ответ без токена", status
            );
        }
    }

    // Обработка ошибок сервера (400, 404, 500 и т.д.)
    try {
        auto j = nlohmann::json::parse(res->body);
        if (j.contains("error")) {
            return ApiResult<common::AuthResponse>::fail(j["error"].get<std::string>(), status);
        }
    } catch (...) {
        // Если тело ответа не является JSON
    }

    return ApiResult<common::AuthResponse>::fail(
        "Ошибка сервера (HTTP " + std::to_string(status) + ")", status
    );
}

}