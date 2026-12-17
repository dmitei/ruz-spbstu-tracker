#include <client/network/async_api_client.hpp>

namespace client {

  AsyncApiClient::AsyncApiClient(std::shared_ptr<IApiClient> sync_client) :
    client_(std::move(sync_client)) {
    worker_thread_ = std::thread([this]() { worker_loop(); });
  }

  AsyncApiClient::~AsyncApiClient() {
    {
      std::lock_guard<std::mutex> lock(queue_mutex_); 
      stop_flag_.store(true);
    }
    cv_.notify_all();
    if (worker_thread_.joinable()) {
      worker_thread_.join();
    }
  }

  void AsyncApiClient::set_auth_token(std::string token) {
    client_->set_auth_token(std::move(token));
  }

  std::string AsyncApiClient::get_auth_token() const {
    return client_->get_auth_token();
  }

  void AsyncApiClient::enqueue_task(std::function<void()> task) {
    {
      std::lock_guard<std::mutex> lock(queue_mutex_);
      task_queue_.push(std::move(task));
    }
    cv_.notify_one();
  }

  void AsyncApiClient::request_token_async(std::string username, TokenCallback callback) {
    enqueue_task([this, u = std::move(username), cb = std::move(callback)]() {
      auto res = client_->request_token(u);
      if (cb) cb(res);
    });
  }

  void AsyncApiClient::get_favorites_async(FavoritesCallback callback) {
    enqueue_task([this, cb = std::move(callback)]() {
      auto res = client_->get_favorites();
      if (cb) cb(res);
    });
  }

  void AsyncApiClient::add_favorite_async(std::string type, int64_t object_id, FavoriteItemCallback callback) {
    enqueue_task([this, t = std::move(type), id = object_id, cb = std::move(callback)]() {
      auto res = client_->add_favorite(t, id);
      if (cb) cb(res);
    });
  }

  void AsyncApiClient::delete_favorite_async(int64_t id, DeleteFavoriteCallback callback) {
    enqueue_task([this, fid = id, cb = std::move(callback)]() {
      auto res = client_->delete_favorite(fid);
      if (cb) cb(res);
    });
  }

  void AsyncApiClient::get_group_schedule_async(int64_t group_id, std::string date, ScheduleCallback callback) {
    enqueue_task([this, gid = group_id, d = std::move(date), cb = std::move(callback)]() {
      auto res = client_->get_group_schedule(gid, d);
      if (cb) cb(res);
    });
  }

  void AsyncApiClient::get_teacher_schedule_async(int64_t teacher_id, std::string date, ScheduleCallback callback) {
    enqueue_task([this, tid = teacher_id, d = std::move(date), cb = std::move(callback)]() {
      auto res = client_->get_teacher_schedule(tid, d);
      if (cb) cb(res);
    });
  }

  void AsyncApiClient::get_groups_async(GroupsCallback callback) {
    enqueue_task([this, cb = std::move(callback)]() {
      auto res = client_->get_groups();
      if (cb) cb(res);
    });
  }

  void AsyncApiClient::get_teachers_async(TeachersCallback callback) {
    enqueue_task([this, cb = std::move(callback)]() {
      auto res = client_->get_teachers();
      if (cb) cb(res);
    });
  }

  void AsyncApiClient::worker_loop() {
    using namespace std::chrono_literals; 
    
    while (!stop_flag_.load()) {
      std::function<void()> task;
      {
        std::unique_lock<std::mutex> lock(queue_mutex_);
        cv_.wait_for(lock, 50ms, [this]() {
          return stop_flag_.load() || !task_queue_.empty();
        });

        if (stop_flag_.load() && task_queue_.empty()) {
          break;
        }

        if (!task_queue_.empty()) {
          task = std::move(task_queue_.front());
          task_queue_.pop();
        }
      }

      if (task) {
        try {
          task();
        } catch (...) {
        }
      }
    }
  }

}