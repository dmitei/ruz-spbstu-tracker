#include "auth_api.hpp"
#include "tracker.hpp"
#include "tracker_api.hpp"

#include <common/auth_dto.hpp>

#include <charconv>
#include <condition_variable>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <mutex>
#include <thread>

#include <httplib.h>

namespace {

std::string setting(const char* name, const char* fallback) {
    const auto* value = std::getenv(name);
    return value && *value ? value : fallback;
}

int int_setting(const char* name, const char* fallback, int minimum, int maximum) {
    const auto value = setting(name, fallback);
    int number{};
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, number);
    if (parsed.ec != std::errc{} || parsed.ptr != end || number < minimum || number > maximum) {
        throw std::invalid_argument(std::string("Некорректное значение настройки ") + name);
    }
    return number;
}


class ChangeMonitor {
public:
    ChangeMonitor(server::Tracker& tracker, std::chrono::seconds interval)
        : worker_([this, &tracker, interval] {
            while (!stop_.load()) {
                try {
                    tracker.poll_changes(stop_);
                } catch (const std::exception& error) {
                    std::cerr << "Ошибка проверки расписания: " << error.what() << '\n';
                }
                std::unique_lock lock(mutex_);
                wake_.wait_for(lock, interval, [this] { return stop_.load(); });
            }
        }) {}

    ~ChangeMonitor() {
        {
            std::lock_guard lock(mutex_);
            stop_ = true;
        }
        wake_.notify_one();
        worker_.join();
    }

private:
    std::atomic_bool stop_{false};
    std::mutex mutex_;
    std::condition_variable wake_;
    std::thread worker_;
};

}

int main() {
    try {
        using std::chrono::seconds;
        const auto host = setting("SERVER_HOST", "127.0.0.1");
        const auto port = int_setting("SERVER_PORT", "8080", 1, 65535);
        const auto interval = seconds(int_setting("MONITOR_INTERVAL_SECONDS", "300", 0, 86400));
        const auto ttl = seconds(int_setting("SCHEDULE_TTL_SECONDS", "300", 0, 86400));
        const auto database_url = setting("DATABASE_URL", "");
        server::RuzClient ruz(setting("RUZ_ORIGIN", "https://ruz.spbstu.ru"));
        std::unique_ptr<server::Tracker> tracker;
        if (!database_url.empty()) {
            tracker = std::make_unique<server::Tracker>(database_url, ruz, ttl);
        }

        httplib::Server http;
        http.set_payload_max_length(16 * 1024);
        http.set_error_handler([](const httplib::Request&, httplib::Response& response) {
            if (!response.body.empty() && response.get_header_value("Content-Type") == "application/json") {
                return;
            }
            const char* message = "Не удалось обработать запрос";
            switch (response.status) {
            case 400: message = "Некорректный HTTP-запрос"; break;
            case 404: message = "Маршрут не найден"; break;
            case 413: message = "Размер запроса превышает допустимый"; break;
            case 500: message = "Внутренняя ошибка сервера"; break;
            }
            response.set_content(server::Json(common::ErrorResponse{message}).dump(), "application/json");
        });
        server::register_auth_routes(http);
        server::register_tracker_routes(http, tracker.get());
        if (!http.bind_to_port(host, port)) {
            std::cerr << "Не удалось запустить сервер по адресу " << host << ':' << port << '\n';
            return 1;
        }

        std::unique_ptr<ChangeMonitor> monitor;
        if (tracker && interval > seconds(0)) {
            monitor = std::make_unique<ChangeMonitor>(*tracker, interval);
        }

        std::cout << "Сервер запущен на http://" << host << ':' << port << std::endl;
        return http.listen_after_bind() ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
