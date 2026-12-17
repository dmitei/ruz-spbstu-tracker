#include <client/network/http_api_client.hpp>

#include <httplib.h>
#include <nlohmann/json.hpp>

namespace client {

  HttpApiClient::HttpApiClient(std::string host, uint16_t port,
      std::chrono::seconds timeout) :
    host_(std::move(host)),
    port_(port),
    timeout_(timeout) {}

  void HttpApiClient::set_auth_token(std::string token) {
    std::lock_guard<std::mutex> lock(token_mutex_);
    auth_token_ = std::move(token);
  }

  std::string HttpApiClient::get_auth_token() const {
    std::lock_guard<std::mutex> lock(token_mutex_);
    return auth_token_;
  }

  httplib::Headers HttpApiClient::make_headers() const {
    httplib::Headers headers;
    std::lock_guard<std::mutex> lock(token_mutex_);
    if (!auth_token_.empty()) {
      headers.emplace("Authorization", "Bearer " + auth_token_);
    }
    return headers;
  }

  template <typename T>
  ApiResult<T> HttpApiClient::parse_json_response(const httplib::Result& res, int expected_status) {
    if (!res) {
      return ApiResult<T>::fail("Connection failed: " + httplib::to_string(res.error()));
    }

    int status = res->status;
    if (status == expected_status || (expected_status == 200 && status == 201) || (expected_status == 201 && status == 200)) {
      try {
        auto j = nlohmann::json::parse(res->body);
        return ApiResult<T>::ok(j.get<T>(), status);
      } catch (const std::exception& e) {
        return ApiResult<T>::fail(std::string("Failed to parse response JSON: ") + e.what(), status);
      }
    }

    try {
      auto j = nlohmann::json::parse(res->body);
      if (j.contains("error")) {
        return ApiResult<T>::fail(j["error"].get<std::string>(), status);
      }
    } catch (...) {}

    return ApiResult<T>::fail("Server error (" + std::to_string(status) + "): " + res->body, status);
  }

  ApiResult<common::AuthResponse> HttpApiClient::request_token(std::string_view username) {
    httplib::Client cli(host_, port_);
    cli.set_connection_timeout(timeout_);
    cli.set_read_timeout(timeout_);

    common::AuthRequest req;
    req.username = std::string(username);
    std::string body = nlohmann::json(req).dump();

    auto res = cli.Post("/api/v1/auth/token", body, "application/json");

    if (!res) {
      auto err_str = httplib::to_string(res.error());
      return ApiResult<common::AuthResponse>::fail("Connection failed: " + err_str);
    }

    int status = res->status;

    // Успешный ответ (200 OK или 201 Created)
    if (status == 200 || status == 201) {
      try {
        auto j = nlohmann::json::parse(res->body);
        common::AuthResponse auth_res = j.get<common::AuthResponse>();
        if (auth_res.token.empty()) {
          return ApiResult<common::AuthResponse>::fail("Server returned empty token", status);
        }
        return ApiResult<common::AuthResponse>::ok(std::move(auth_res), status);
      } catch (const std::exception& e) {
        return ApiResult<common::AuthResponse>::fail(
            std::string("Failed to parse response JSON: ") + e.what(), status);
      }
    }

    // Обработка ошибок сервера (400, 404, 500 и т.д.)
    try {
      auto j = nlohmann::json::parse(res->body);
      if (j.contains("error")) {
        return ApiResult<common::AuthResponse>::fail(j["error"].get<std::string>(), status);
      }
    } catch (...) {}

    return ApiResult<common::AuthResponse>::fail(
        "Server error (" + std::to_string(status) + "): " + res->body, status);
  }

  ApiResult<common::FavoritesResponse> HttpApiClient::get_favorites() {
    httplib::Client cli(host_, port_);
    cli.set_connection_timeout(timeout_);
    cli.set_read_timeout(timeout_);

    auto res = cli.Get("/api/v1/favorites", make_headers());
    return parse_json_response<common::FavoritesResponse>(res, 200);
  }

  ApiResult<common::FavoriteItem> HttpApiClient::add_favorite(std::string_view type, int64_t object_id) {
    httplib::Client cli(host_, port_);
    cli.set_connection_timeout(timeout_);
    cli.set_read_timeout(timeout_);

    common::AddFavoriteRequest req;
    req.type = std::string(type);
    req.object_id = object_id;
    std::string body = nlohmann::json(req).dump();

    auto res = cli.Post("/api/v1/favorites", make_headers(), body, "application/json");
    return parse_json_response<common::FavoriteItem>(res, 201);
  }

  ApiResult<bool> HttpApiClient::delete_favorite(int64_t id) {
    httplib::Client cli(host_, port_);
    cli.set_connection_timeout(timeout_);
    cli.set_read_timeout(timeout_);

    auto res = cli.Delete("/api/v1/favorites/" + std::to_string(id), make_headers());
    if (!res) {
      return ApiResult<bool>::fail("Connection failed: " + httplib::to_string(res.error()));
    }
    if (res->status == 204 || res->status == 200) {
      return ApiResult<bool>::ok(true, res->status);
    }
    return ApiResult<bool>::fail("Failed to delete favorite: " + res->body, res->status);
  }

  ApiResult<common::ScheduleResponse> HttpApiClient::get_group_schedule(int64_t group_id, std::string_view date) {
    httplib::Client cli(host_, port_);
    cli.set_connection_timeout(timeout_);
    cli.set_read_timeout(timeout_);

    std::string path = "/api/v1/groups/" + std::to_string(group_id) + "/schedule";
    if (!date.empty()) {
      path += "?date=" + std::string(date);
    }

    auto res = cli.Get(path, make_headers());
    return parse_json_response<common::ScheduleResponse>(res, 200);
  }

  ApiResult<common::ScheduleResponse> HttpApiClient::get_teacher_schedule(int64_t teacher_id, std::string_view date) {
    httplib::Client cli(host_, port_);
    cli.set_connection_timeout(timeout_);
    cli.set_read_timeout(timeout_);

    std::string path = "/api/v1/teachers/" + std::to_string(teacher_id) + "/schedule";
    if (!date.empty()) {
      path += "?date=" + std::string(date);
    }

    auto res = cli.Get(path, make_headers());
    return parse_json_response<common::ScheduleResponse>(res, 200);
  }

  ApiResult<std::vector<common::FacultyGroupEntry>> HttpApiClient::get_groups() {
    httplib::Client cli(host_, port_);
    cli.set_connection_timeout(timeout_);
    cli.set_read_timeout(timeout_);

    auto res = cli.Get("/api/v1/groups", make_headers());
    return parse_json_response<std::vector<common::FacultyGroupEntry>>(res, 200);
  }

  ApiResult<common::TeachersResponse> HttpApiClient::get_teachers() {
    httplib::Client cli(host_, port_);
    cli.set_connection_timeout(timeout_);
    cli.set_read_timeout(timeout_);

    auto res = cli.Get("/api/v1/teachers", make_headers());
    return parse_json_response<common::TeachersResponse>(res, 200);
  }

}