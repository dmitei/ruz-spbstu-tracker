#include <server/application.hpp>

#include <server/database.hpp>
#include <server/ruz_client.hpp>
#include <server/routes.hpp>

#include <httplib.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <iostream>
#include <mutex>
#include <optional>
#include <thread>

namespace server {

namespace {

void monitor(std::stop_token stop, const Database& db, const RuzClient& ruz, const Config& config) {
    std::mutex mutex;
    std::condition_variable_any wake;
    while (!stop.stop_requested()) {
        try {
            for (const auto& check : db.due_schedules(config.monitor_interval, config.shard_index, config.shard_count)) {
                if (stop.stop_requested()) {
                    return;
                }
                try {
                    const auto schedule = ruz.schedule(check.target, check.week);
                    if (schedule) {
                        db.refresh_schedule(check, *schedule);
                    }
                } catch (const std::exception&) {
                    std::cerr << "Could not refresh schedule " << check.id << '\n';
                }
            }
            for (const auto type : db.stale_catalogues()) {
                const int shard = (type == TargetType::group ? 0 : 1) % config.shard_count;
                if (shard != config.shard_index) {
                    continue;
                }
                if (stop.stop_requested()) {
                    return;
                }
                try {
                    db.save_catalogue(type, type == TargetType::group ? ruz.groups() : ruz.teachers());
                } catch (const std::exception&) {
                    std::cerr << "Could not refresh " << type_name(type) << " catalogue\n";
                }
            }
        } catch (const std::exception&) {
            std::cerr << "Could not query the database for schedule updates\n";
        }
        std::unique_lock lock(mutex);
        wake.wait_for(lock, stop, std::chrono::seconds(std::min(config.monitor_interval, 30)), [] { return false; });
    }
}

}

int run(const Config& config) {
    std::optional<Database> database;
    if (!config.database_url.empty()) {
        database.emplace(config.database_url);
    }

    const RuzClient ruz(config.ruz_host);
    if (config.mode == RunMode::monitor) {
        std::cout << "Starting monitor shard " << config.shard_index << '/' << config.shard_count << std::endl;
        monitor({}, database.value(), ruz, config);
        return 0;
    }

    httplib::Server http;
    http.set_payload_max_length(16 * 1024);
    register_all_routes(http, ruz, database ? &*database : nullptr, config.demo_changes);

    if (!http.bind_to_port(config.host, config.port)) {
        std::cerr << "Could not bind server to " << config.host << ':' << config.port << '\n';
        return 1;
    }
    std::jthread worker;
    if (database && config.mode == RunMode::combined) {
        worker = std::jthread(monitor, std::cref(*database), std::cref(ruz), std::cref(config));
    }
    std::cout << "Server listening on " << config.host << ':' << config.port << std::endl;
    if (!http.listen_after_bind()) {
        std::cerr << "Server listener stopped unexpectedly\n";
        return 1;
    }
    return 0;
}

}
