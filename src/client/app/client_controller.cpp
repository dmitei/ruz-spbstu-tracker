#include "client_controller.hpp"
#include "storage/file_token_storage.hpp"

namespace client {

ClientController::ClientController(ClientConfig config,
                                   std::shared_ptr<ITokenStorage> storage,
                                   std::shared_ptr<AsyncApiClient> api_client)
    : config_(std::move(config)), storage_(std::move(storage)), api_(std::move(api_client)) {
    state_.server_url = config_.host + ":" + std::to_string(config_.port);
    state_.username = config_.username;

    // Если хранилище файловое, сохраняем путь для отображения в UI
    if (auto* file_storage = dynamic_cast<FileTokenStorage*>(storage_.get())) {
        state_.storage_path = file_storage->get_path().string();
    } else {
        state_.storage_path = "Память или пользовательское хранилище";
    }
}

void ClientController::set_on_state_changed(StateChangedCallback cb) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    on_state_changed_ = std::move(cb);
}

void ClientController::start() {
    set_status(AuthStatus::CheckingLocal, "Проверка локального токена...");

    auto token = storage_->load_token();
    if (token.has_value() && !token->empty()) {
        set_status(AuthStatus::TokenLoaded, "Найден сохранённый токен", *token);
    } else {
        set_status(AuthStatus::RequestingToken, "Токен не найден. Запрос токена у сервера...");
        request_token_from_server();
    }
}

void ClientController::request_token_from_server() {
    set_status(AuthStatus::RequestingToken, "Отправка запроса POST /api/v1/auth/token...");

    api_->request_token_async(config_.username, [this](const ApiResult<common::AuthResponse>& res) {
        if (res.is_ok()) {
            const std::string& token = res.data.token;
            if (storage_->save_token(token)) {
                set_status(AuthStatus::TokenObtained, "Токен успешно получен и сохранён на диск", token);
            } else {
                set_status(AuthStatus::Error, "Токен получен, но не удалось записать в файл");
            }
        } else {
            set_status(AuthStatus::Error, "Ошибка сервера: " + res.error);
        }
    });
}

void ClientController::clear_token() {
    storage_->clear_token();
    set_status(AuthStatus::CheckingLocal, "Токен удалён из хранилища");
}

AppState ClientController::get_state() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return state_;
}

void ClientController::set_status(AuthStatus status, std::string message, std::string token) {
    StateChangedCallback cb;
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        state_.status = status;
        state_.status_message = std::move(message);
        if (!token.empty()) {
            state_.token = std::move(token);
        } else if (status == AuthStatus::CheckingLocal || status == AuthStatus::RequestingToken) {
            state_.token.clear();
        }
        cb = on_state_changed_;
    }

    if (cb) {
        cb();
    }
}

}