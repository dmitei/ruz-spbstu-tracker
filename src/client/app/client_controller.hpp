#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <client/config/client_config.hpp>
#include <client/network/async_api_client.hpp>
#include <client/storage/token_storage.hpp>
#include <common/directory_dto.hpp>
#include <common/favorites_dto.hpp>
#include <common/schedule_dto.hpp>

namespace client {

  enum class AuthStatus {
    CheckingLocal,
    TokenLoaded,
    RequestingToken,
    TokenObtained,
    Error
  };

  struct AppState {
    AuthStatus status = AuthStatus::CheckingLocal;
    std::string token;
    std::string status_message;
    std::string storage_path;
    std::string server_url;
    std::string username;

    bool is_loading = false;

    std::vector<common::FavoriteItem> favorites;

    std::string active_target_type;
    int64_t active_target_id = 0;
    std::string active_target_name;

    std::string current_date;
    std::optional<common::ScheduleResponse> current_schedule;

    std::vector<common::FacultyGroupEntry> faculties;
    std::vector<common::TeacherItem> teachers;

    std::unordered_set<std::string> important_lessons;
  };

  class ClientController {
  public:
    using StateChangedCallback = std::function<void()>;

    ClientController(ClientConfig config,
        std::shared_ptr<ITokenStorage> storage,
        std::shared_ptr<AsyncApiClient> api_client);

    ~ClientController();

    void set_on_state_changed(StateChangedCallback cb);

    void start();
    void request_token_from_server();
    void clear_token();
    void handle_unauthorized();

    void refresh_data();
    void load_favorites();
    void load_catalog();

    void select_target(std::string type, int64_t id, std::string name);
    void load_schedule(std::string type, int64_t id, std::string name, std::string date);
    void reload_current_schedule();

    void next_week();
    void prev_week();
    void reset_to_current_week();

    void add_favorite(std::string type, int64_t object_id);
    void remove_favorite(int64_t favorite_id);

    bool toggle_important_lesson(const common::LessonItem& lesson);
    bool is_lesson_important(const common::LessonItem& lesson) const;

    AppState get_state() const;

  private:
    void set_status(AuthStatus status, std::string message, std::string token = "");
    void notify_state_changed();

    void load_important_from_file();
    void save_important_to_file();

    ClientConfig config_;
    std::shared_ptr<ITokenStorage> storage_;
    std::shared_ptr<AsyncApiClient> api_;

    std::shared_ptr<std::atomic<bool>> alive_;
    mutable std::mutex state_mutex_;
    AppState state_;
    StateChangedCallback on_state_changed_;
  };

}