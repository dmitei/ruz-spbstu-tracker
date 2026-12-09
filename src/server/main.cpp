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
        throw std::invalid_argument(std::string("Invalid value for setting ") + name);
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
                    std::cerr << "Schedule monitor error: " << error.what() << '\n';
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

int main(int argc, char* argv[]) {
    try {
        using std::chrono::seconds;
        auto host = setting("SERVER_HOST", "0.0.0.0");
        auto port = int_setting("SERVER_PORT", "8080", 1, 65535);
        for (int i = 1; i < argc; ++i) {
            const std::string argument = argv[i];
            if (argument == "--help") {
                std::cout << "Usage: server [--host ADDRESS] [--port PORT]\n"
                          << "Defaults: --host 0.0.0.0 --port 8080\n";
                return 0;
            }
            if ((argument == "--host" || argument == "--port") && i + 1 >= argc) {
                throw std::invalid_argument(argument + " requires a value");
            }
            if (argument == "--host") {
                host = argv[++i];
                if (host.empty()) {
                    throw std::invalid_argument("--host must not be empty");
                }
            } else if (argument == "--port") {
                const std::string value = argv[++i];
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), port);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() ||
                    port < 1 || port > 65535) {
                    throw std::invalid_argument("--port must be an integer between 1 and 65535");
                }
            } else if (argument != "--host" && argument != "--port") {
                throw std::invalid_argument("Unknown argument: " + argument);
            }
        }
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
            const char* message = "Could not process the request";
            switch (response.status) {
            case 400: message = "Malformed HTTP request"; break;
            case 404: message = "Route not found"; break;
            case 413: message = "Request payload is too large"; break;
            case 500: message = "Internal server error"; break;
            }
            response.set_content(server::Json(common::ErrorResponse{message}).dump(), "application/json");
        });
        server::register_auth_routes(http);
        server::register_tracker_routes(http, tracker.get());
        if (!http.bind_to_port(host, port)) {
            std::cerr << "Could not bind server to " << host << ':' << port << '\n';
            return 1;
        }

        std::unique_ptr<ChangeMonitor> monitor;
        if (tracker && interval > seconds(0)) {
            monitor = std::make_unique<ChangeMonitor>(*tracker, interval);
        }

        std::cout << "Server listening on http://" << host << ':' << port << std::endl;
        return http.listen_after_bind() ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
