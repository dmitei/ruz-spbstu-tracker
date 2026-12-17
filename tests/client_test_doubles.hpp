#pragma once

// Test doubles for the client: a fake API server without network and in-memory token
// storage.

#include <client/network/api_client.hpp>
#include <client/network/async_api_client.hpp>
#include <client/storage/token_storage.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace client_test {

  using TokenResult = client::ApiResult<common::AuthResponse>;

  inline TokenResult token_ok(std::string token, int status = 200) {
    return TokenResult::ok(common::AuthResponse{ std::move(token) }, status);
  }

  inline TokenResult token_error(std::string message, int status = 0) {
    return TokenResult::fail(std::move(message), status);
  }

  template <typename Predicate>
  bool wait_until(Predicate predicate,
      std::chrono::milliseconds timeout = std::chrono::seconds(3)) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
      if (predicate())
        return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return predicate();
  }

  class FakeApiClient : public client::IApiClient {
  public:
    void set_auth_token(std::string token) override {
      std::lock_guard<std::mutex> lock(mutex_);
      auth_token_ = std::move(token);
    }

    std::string get_auth_token() const override {
      std::lock_guard<std::mutex> lock(mutex_);
      return auth_token_;
    }

    TokenResult request_token(std::string_view username) override {
      TokenResult answer;
      std::chrono::milliseconds pause;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        usernames_.emplace_back(username);
        answer = result_;
        pause = delay_;
      }
      if (pause.count() > 0)
        std::this_thread::sleep_for(pause);
      return answer;
    }

    client::ApiResult<common::FavoritesResponse> get_favorites() override {
      return client::ApiResult<common::FavoritesResponse>::ok(
          common::FavoritesResponse{});
    }

    client::ApiResult<common::FavoriteItem>
    add_favorite(std::string_view, int64_t) override {
      return client::ApiResult<common::FavoriteItem>::ok(common::FavoriteItem{});
    }

    client::ApiResult<bool> delete_favorite(int64_t) override {
      return client::ApiResult<bool>::ok(true);
    }

    client::ApiResult<common::ScheduleResponse>
    get_group_schedule(int64_t, std::string_view) override {
      return client::ApiResult<common::ScheduleResponse>::ok(common::ScheduleResponse{});
    }

    client::ApiResult<common::ScheduleResponse>
    get_teacher_schedule(int64_t, std::string_view) override {
      return client::ApiResult<common::ScheduleResponse>::ok(common::ScheduleResponse{});
    }

    client::ApiResult<std::vector<common::FacultyGroupEntry>> get_groups() override {
      return client::ApiResult<std::vector<common::FacultyGroupEntry>>::ok({});
    }

    client::ApiResult<common::TeachersResponse> get_teachers() override {
      return client::ApiResult<common::TeachersResponse>::ok(common::TeachersResponse{});
    }

    void set_result(TokenResult result) {
      std::lock_guard<std::mutex> lock(mutex_);
      result_ = std::move(result);
    }

    void set_delay(std::chrono::milliseconds delay) {
      std::lock_guard<std::mutex> lock(mutex_);
      delay_ = delay;
    }

    std::vector<std::string> usernames() const {
      std::lock_guard<std::mutex> lock(mutex_);
      return usernames_;
    }

    std::size_t calls() const { return usernames().size(); }

  private:
    mutable std::mutex mutex_;
    std::string auth_token_;
    TokenResult result_ = token_ok("fake-token");
    std::chrono::milliseconds delay_{ 0 };
    std::vector<std::string> usernames_;
  };

  class MemoryTokenStorage : public client::ITokenStorage {
  public:
    std::optional<std::string> load_token() override {
      std::lock_guard<std::mutex> lock(mutex_);
      return token_;
    }

    bool save_token(std::string_view token) override {
      std::lock_guard<std::mutex> lock(mutex_);
      if (fail_save_)
        return false;
      token_ = std::string(token);
      return true;
    }

    bool clear_token() override {
      std::lock_guard<std::mutex> lock(mutex_);
      ++clear_calls_;
      const bool had_token = token_.has_value();
      token_.reset();
      return had_token;
    }

    bool has_token() const override {
      std::lock_guard<std::mutex> lock(mutex_);
      return token_.has_value();
    }

    void set_token(std::string token) {
      std::lock_guard<std::mutex> lock(mutex_);
      token_ = std::move(token);
    }

    void set_fail_save(bool fail) {
      std::lock_guard<std::mutex> lock(mutex_);
      fail_save_ = fail;
    }

    int clear_calls() const {
      std::lock_guard<std::mutex> lock(mutex_);
      return clear_calls_;
    }

  private:
    mutable std::mutex mutex_;
    std::optional<std::string> token_;
    bool fail_save_ = false;
    int clear_calls_ = 0;
  };

  inline auto make_fake_api() {
    return std::make_shared<FakeApiClient>();
  }

  inline auto make_memory_storage() {
    return std::make_shared<MemoryTokenStorage>();
  }

  inline auto make_async_client(std::shared_ptr<client::IApiClient> api) {
    return std::make_shared<client::AsyncApiClient>(std::move(api));
  }

}