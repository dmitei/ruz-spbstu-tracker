#include <client/app/client_controller.hpp>
#include <client/storage/file_token_storage.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace client {

  namespace {

    std::string get_current_date_iso() {
      auto now = std::chrono::system_clock::now();
      auto ymd = std::chrono::year_month_day(std::chrono::floor<std::chrono::days>(now));
      char buf[16];
      std::snprintf(buf, sizeof(buf), "%04d-%02u-%02u",
          static_cast<int>(ymd.year()),
          static_cast<unsigned>(ymd.month()),
          static_cast<unsigned>(ymd.day()));
      return buf;
    }

    std::string shift_date_by_days(std::string_view date_str, int days) {
      int y = 0, m = 0, d = 0;
      std::string s(date_str);
      if (s.size() != 10 || std::sscanf(s.c_str(), "%d-%d-%d", &y, &m, &d) != 3) {
        auto now = std::chrono::system_clock::now();
        auto ymd = std::chrono::year_month_day(std::chrono::floor<std::chrono::days>(now));
        y = static_cast<int>(ymd.year());
        m = static_cast<unsigned>(ymd.month());
        d = static_cast<unsigned>(ymd.day());
      }

      std::chrono::year_month_day ymd{
          std::chrono::year{y},
          std::chrono::month{static_cast<unsigned>(m)},
          std::chrono::day{static_cast<unsigned>(d)}};

      if (!ymd.ok()) return get_current_date_iso();

      auto sys_day = std::chrono::sys_days{ymd} + std::chrono::days{days};
      std::chrono::year_month_day shifted{sys_day};

      char buf[16];
      std::snprintf(buf, sizeof(buf), "%04d-%02u-%02u",
          static_cast<int>(shifted.year()),
          static_cast<unsigned>(shifted.month()),
          static_cast<unsigned>(shifted.day()));
      return buf;
    }

  }

  ClientController::ClientController(ClientConfig config,
      std::shared_ptr<ITokenStorage> storage,
      std::shared_ptr<AsyncApiClient> api_client) :
    config_(std::move(config)),
    storage_(std::move(storage)),
    api_(std::move(api_client)),
    alive_(std::make_shared<std::atomic<bool>>(true)) {
    state_.server_url = config_.host + ":" + std::to_string(config_.port);
    state_.username = config_.username;

    if (auto* file_storage = dynamic_cast<FileTokenStorage*>(storage_.get())) {
      state_.storage_path = file_storage->get_path().string();
    } else {
      state_.storage_path = "In-memory / Custom";
    }

    load_important_from_file();
  }

  ClientController::~ClientController() {
    if (alive_) {
      *alive_ = false;
    }
  }

  void ClientController::set_on_state_changed(StateChangedCallback cb) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    on_state_changed_ = std::move(cb);
  }

  void ClientController::notify_state_changed() {
    StateChangedCallback cb;
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      cb = on_state_changed_;
    }
    if (cb) cb();
  }

  void ClientController::start() {
    set_status(AuthStatus::CheckingLocal, "Проверка локального токена...");

    auto token = storage_->load_token();
    if (token.has_value() && !token->empty()) {
      api_->set_auth_token(*token);
      set_status(AuthStatus::TokenLoaded, "Найден сохранённый токен", *token);
    } else {
      set_status(AuthStatus::RequestingToken,
          "Токен не найден. Запрос токена у сервера...");
      request_token_from_server();
    }
  }

  void ClientController::request_token_from_server() {
    set_status(AuthStatus::RequestingToken,
        "Отправка запроса POST /api/v1/auth/token...");

    api_->request_token_async(config_.username,
        [this, alive = alive_](const ApiResult<common::AuthResponse>& res) {
          if (!*alive) return;
          if (res.is_ok()) {
            const std::string& token = res.data.token;
            if (storage_->save_token(token)) {
              api_->set_auth_token(token);
              set_status(AuthStatus::TokenObtained,
                  "Токен успешно получен и сохранён на диск", token);
            } else {
              set_status(AuthStatus::Error,
                  "Токен получен, но не удалось записать в файл");
            }
          } else {
            set_status(AuthStatus::Error, "Ошибка сервера: " + res.error);
          }
        });
  }

  void ClientController::clear_token() {
    storage_->clear_token();
    api_->set_auth_token("");
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      state_.favorites.clear();
      state_.current_schedule.reset();
      state_.active_target_id = 0;
      state_.active_target_name.clear();
      state_.active_target_type.clear();
    }
    set_status(AuthStatus::CheckingLocal, "Токен удалён из хранилища");
  }

  void ClientController::handle_unauthorized() {
    clear_token();
    set_status(AuthStatus::RequestingToken,
        "Сессия устарела (401). Повторный запрос токена у сервера...");
    request_token_from_server();
  }

  void ClientController::refresh_data() {
    load_favorites();
    load_catalog();
  }

  void ClientController::load_favorites() {
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      state_.is_loading = true;
    }
    notify_state_changed();

    api_->get_favorites_async([this, alive = alive_](const ApiResult<common::FavoritesResponse>& res) {
      if (!*alive) return;
      if (res.is_ok()) {
        std::string auto_load_type;
        int64_t auto_load_id = 0;
        std::string auto_load_name;

        {
          std::lock_guard<std::mutex> lock(state_mutex_);
          state_.favorites = res.data.favorites;
          state_.is_loading = false;

          if (!state_.favorites.empty() && state_.active_target_id == 0) {
            const auto& first = state_.favorites.front();
            auto_load_type = first.type;
            auto_load_id = first.object.id;
            auto_load_name = first.object.name;
          }
        }
        notify_state_changed();

        if (auto_load_id > 0) {
          select_target(std::move(auto_load_type), auto_load_id, std::move(auto_load_name));
        }
      } else {
        if (res.status_code == 401) {
          handle_unauthorized();
          return;
        }
	{
        std::lock_guard<std::mutex> lock(state_mutex_);
        state_.is_loading = false;
        state_.status_message = "Ошибка загрузки избранного: " + res.error;
	}
        notify_state_changed();
      }
    });
  }

  void ClientController::load_catalog() {
    api_->get_groups_async([this, alive = alive_](const ApiResult<std::vector<common::FacultyGroupEntry>>& res) {
      if (!*alive) return;
      if (res.is_ok()) {
	{
        std::lock_guard<std::mutex> lock(state_mutex_);
        state_.faculties = res.data;
	}
        notify_state_changed();
      } else if (res.status_code == 401) {
        handle_unauthorized();
      }
    });

    api_->get_teachers_async([this, alive = alive_](const ApiResult<common::TeachersResponse>& res) {
      if (!*alive) return;
      if (res.is_ok()) {
	{
        std::lock_guard<std::mutex> lock(state_mutex_);
        state_.teachers = res.data.teachers;
	}
        notify_state_changed();
      } else if (res.status_code == 401) {
        handle_unauthorized();
      }
    });
  }

  void ClientController::select_target(std::string type, int64_t id, std::string name) {
    std::string date;
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      state_.active_target_type = type;
      state_.active_target_id = id;
      state_.active_target_name = name;
      date = state_.current_date;
    }
    load_schedule(std::move(type), id, std::move(name), std::move(date));
  }

  void ClientController::load_schedule(std::string type, int64_t id, std::string name, std::string date) {
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      state_.is_loading = true;
      state_.status_message = "Загрузка расписания: " + name + "...";
    }
    notify_state_changed();

    auto on_schedule_received = [this, alive = alive_](const ApiResult<common::ScheduleResponse>& res) {
      if (!*alive) return;
      if (res.is_ok()) {
        {
          std::lock_guard<std::mutex> lock(state_mutex_);
          state_.current_schedule = res.data;
          state_.is_loading = false;
          state_.status_message = "Расписание загружено";
          if (state_.current_date.empty()) {
            std::string d = res.data.week.date_start;
            std::replace(d.begin(), d.end(), '.', '-');
            state_.current_date = d;
          }
        }
        notify_state_changed();
      } else {
        if (res.status_code == 401) {
          handle_unauthorized();
          return;
        }
	{
        std::lock_guard<std::mutex> lock(state_mutex_);
        state_.is_loading = false;
        state_.status_message = "Ошибка загрузки расписания: " + res.error;
	}
        notify_state_changed();
      }
    };

    if (type == "teacher") {
      api_->get_teacher_schedule_async(id, date, on_schedule_received);
    } else {
      api_->get_group_schedule_async(id, date, on_schedule_received);
    }
  }

  void ClientController::reload_current_schedule() {
    std::string type, name, date;
    int64_t id = 0;
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      type = state_.active_target_type;
      id = state_.active_target_id;
      name = state_.active_target_name;
      date = state_.current_date;
    }
    if (id > 0) {
      load_schedule(std::move(type), id, std::move(name), std::move(date));
    }
  }

  void ClientController::next_week() {
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      state_.current_date = shift_date_by_days(state_.current_date, 7);
    }
    reload_current_schedule();
  }

  void ClientController::prev_week() {
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      state_.current_date = shift_date_by_days(state_.current_date, -7);
    }
    reload_current_schedule();
  }

  void ClientController::reset_to_current_week() {
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      state_.current_date.clear();
    }
    reload_current_schedule();
  }

  void ClientController::add_favorite(std::string type, int64_t object_id) {
    api_->add_favorite_async(type, object_id, [this, alive = alive_](const ApiResult<common::FavoriteItem>& res) {
      if (!*alive) return;
      if (res.is_ok()) {
        load_favorites();
      } else if (res.status_code == 401) {
        handle_unauthorized();
      }
    });
  }

  void ClientController::remove_favorite(int64_t favorite_id) {
    api_->delete_favorite_async(favorite_id, [this, alive = alive_](const ApiResult<bool>& res) {
      if (!*alive) return;
      if (res.is_ok()) {
        load_favorites();
      } else if (res.status_code == 401) {
        handle_unauthorized();
      }
    });
  }

  bool ClientController::toggle_important_lesson(const common::LessonItem& lesson) {
    bool now_important = false;
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      auto it = state_.important_lessons.find(lesson.subject);
      if (it != state_.important_lessons.end()) {
        state_.important_lessons.erase(it);
        now_important = false;
      } else {
        state_.important_lessons.insert(lesson.subject);
        now_important = true;
      }
    }
    save_important_to_file();
    notify_state_changed();
    return now_important;
  }

  bool ClientController::is_lesson_important(const common::LessonItem& lesson) const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return state_.important_lessons.find(lesson.subject) != state_.important_lessons.end();
  }

  void ClientController::load_important_from_file() {
    auto* file_storage = dynamic_cast<FileTokenStorage*>(storage_.get());
    if (!file_storage) return;

    auto path = file_storage->get_path().parent_path() / "important.txt";
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return;

    std::ifstream file(path);
    if (!file.is_open()) return;

    std::string line;
    std::lock_guard<std::mutex> lock(state_mutex_);
    while (std::getline(file, line)) {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      if (!line.empty()) {
        state_.important_lessons.insert(std::move(line));
      }
    }
  }

  void ClientController::save_important_to_file() {
    auto* file_storage = dynamic_cast<FileTokenStorage*>(storage_.get());
    if (!file_storage) return;

    std::vector<std::string> subjects;
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      subjects.assign(state_.important_lessons.begin(), state_.important_lessons.end());
    }

    auto path = file_storage->get_path().parent_path() / "important.txt";
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);

    std::ofstream file(path, std::ios::trunc);
    if (!file.is_open()) return;

    for (const auto& subject : subjects) {
      file << subject << "\n";
    }
  }

  AppState ClientController::get_state() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return state_;
  }

  void ClientController::set_status(AuthStatus status, std::string message,
      std::string token) {
    StateChangedCallback cb;
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      state_.status = status;
      state_.status_message = std::move(message);
      if (!token.empty()) {
        state_.token = std::move(token);
      } else if (status == AuthStatus::CheckingLocal ||
                 status == AuthStatus::RequestingToken) {
        state_.token.clear();
      }
      cb = on_state_changed_;
    }

    if (cb) {
      cb();
    }
  }

}
