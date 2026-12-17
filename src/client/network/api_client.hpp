#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <client/network/api_result.hpp>
#include <common/auth_dto.hpp>
#include <common/directory_dto.hpp>
#include <common/favorites_dto.hpp>
#include <common/schedule_dto.hpp>

namespace client {

  class IApiClient {
  public:
    virtual ~IApiClient() = default;

    virtual void set_auth_token(std::string token) = 0;
    virtual std::string get_auth_token() const = 0;

    // POST /api/v1/auth/token
    virtual ApiResult<common::AuthResponse> request_token(std::string_view username) = 0;

    // Избранное
    virtual ApiResult<common::FavoritesResponse> get_favorites() = 0;
    virtual ApiResult<common::FavoriteItem> add_favorite(std::string_view type, int64_t object_id) = 0;
    virtual ApiResult<bool> delete_favorite(int64_t id) = 0;

    // Расписание
    virtual ApiResult<common::ScheduleResponse> get_group_schedule(int64_t group_id, std::string_view date = "") = 0;
    virtual ApiResult<common::ScheduleResponse> get_teacher_schedule(int64_t teacher_id, std::string_view date = "") = 0;

    // Каталог
    virtual ApiResult<std::vector<common::FacultyGroupEntry>> get_groups() = 0;
    virtual ApiResult<common::TeachersResponse> get_teachers() = 0;
  };

}