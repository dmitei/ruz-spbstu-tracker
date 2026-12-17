#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <client/network/api_client.hpp>

namespace client {

  class AsyncApiClient {
  public:
    using TokenCallback = std::function<void(const ApiResult<common::AuthResponse>&)>;
    using FavoritesCallback = std::function<void(const ApiResult<common::FavoritesResponse>&)>;
    using FavoriteItemCallback = std::function<void(const ApiResult<common::FavoriteItem>&)>;
    using DeleteFavoriteCallback = std::function<void(const ApiResult<bool>&)>;
    using ScheduleCallback = std::function<void(const ApiResult<common::ScheduleResponse>&)>;
    using GroupsCallback = std::function<void(const ApiResult<std::vector<common::FacultyGroupEntry>>&)>;
    using TeachersCallback = std::function<void(const ApiResult<common::TeachersResponse>&)>;

    explicit AsyncApiClient(std::shared_ptr<IApiClient> sync_client);
    ~AsyncApiClient();

    void set_auth_token(std::string token);
    std::string get_auth_token() const;

    void request_token_async(std::string username, TokenCallback callback);
    void get_favorites_async(FavoritesCallback callback);
    void add_favorite_async(std::string type, int64_t object_id, FavoriteItemCallback callback);
    void delete_favorite_async(int64_t id, DeleteFavoriteCallback callback);
    void get_group_schedule_async(int64_t group_id, std::string date, ScheduleCallback callback);
    void get_teacher_schedule_async(int64_t teacher_id, std::string date, ScheduleCallback callback);
    void get_groups_async(GroupsCallback callback);
    void get_teachers_async(TeachersCallback callback);

  private:
    void enqueue_task(std::function<void()> task);
    void worker_loop();

    std::shared_ptr<IApiClient> client_;
    std::queue<std::function<void()>> task_queue_;
    std::mutex queue_mutex_;
    std::condition_variable cv_;
    std::atomic<bool> stop_flag_{ false };
    std::thread worker_thread_;
  };

}