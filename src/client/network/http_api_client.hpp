#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <client/network/api_client.hpp>
#include <httplib.h>

namespace client {

  class HttpApiClient : public IApiClient {
  public:
    HttpApiClient(std::string host, uint16_t port,
        std::chrono::seconds timeout = std::chrono::seconds(5));

    void set_auth_token(std::string token) override;
    std::string get_auth_token() const override;

    ApiResult<common::AuthResponse> request_token(std::string_view username) override;

    ApiResult<common::FavoritesResponse> get_favorites() override;
    ApiResult<common::FavoriteItem> add_favorite(std::string_view type, int64_t object_id) override;
    ApiResult<bool> delete_favorite(int64_t id) override;

    ApiResult<common::ScheduleResponse> get_group_schedule(int64_t group_id, std::string_view date = "") override;
    ApiResult<common::ScheduleResponse> get_teacher_schedule(int64_t teacher_id, std::string_view date = "") override;

    ApiResult<std::vector<common::FacultyGroupEntry>> get_groups() override;
    ApiResult<common::TeachersResponse> get_teachers() override;

  protected:
    httplib::Headers make_headers() const;

    template <typename T>
    ApiResult<T> parse_json_response(const httplib::Result& res, int expected_status = 200);

  private:
    std::string host_;
    uint16_t port_;
    std::chrono::seconds timeout_;

    mutable std::mutex token_mutex_;
    std::string auth_token_;
  };

}