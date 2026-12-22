#include <server/routes.hpp>

#include <server/database.hpp>
#include <server/demo_changes.hpp>
#include <memory>
#include <server/ruz_client.hpp>

#include <common/auth_dto.hpp>
#include <httplib.h>
#include <openssl/rand.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace server {
namespace {

void respond(httplib::Response& response, int status, const Json& body) {
    response.status = status;
    response.set_header("Cache-Control", "no-store");
    response.set_content(body.dump(), "application/json");
}

void respond_error(httplib::Response& response, int status, const char* message) {
    if (status == 401) {
        response.set_header("WWW-Authenticate", "Bearer");
    }
    respond(response, status, common::ErrorResponse{message});
}

template<typename Handler>
httplib::Server::Handler route(Handler handler) {
    return [handler](const httplib::Request& request, httplib::Response& response) {
        try {
            handler(request, response);
        } catch (const std::invalid_argument& error) {
            respond_error(response, 400, error.what());
        } catch (const Json::exception&) {
            respond_error(response, 400, "Invalid JSON request");
        } catch (const std::exception&) {
            std::cerr << "Could not process an API request\n";
            respond_error(response, 500, "Internal server error");
        }
    };
}

std::optional<std::int64_t> request_user(const Database& database, const httplib::Request& request) {
    const auto authorization = request.get_header_value("Authorization");
    constexpr std::string_view bearer = "Bearer ";
    const auto uses_bearer = std::ranges::equal(
        std::string_view(authorization).substr(0, bearer.size()), bearer, {},
        [](unsigned char ch) { return std::tolower(ch); },
        [](unsigned char ch) { return std::tolower(ch); });
    if (request.get_header_value_count("Authorization") != 1 || !uses_bearer) {
        return std::nullopt;
    }

    const auto token = authorization.substr(bearer.size());
    if (token.size() != 64 || token.find_first_not_of("0123456789abcdef") != std::string::npos) {
        return std::nullopt;
    }

    return database.find_user(token);
}

template<typename Handler>
httplib::Server::Handler authenticated(const Database* database, Handler handler) {
    return route([database, handler](const httplib::Request& request, httplib::Response& response) {
        if (!database) {
            respond_error(response, 503, "Database is not configured");
            return;
        }

        const auto user = request_user(*database, request);
        if (!user) {
            respond_error(response, 401, "A valid bearer token is required");
            return;
        }
        handler(*database, *user, request, response);
    });
}

std::string generate_token() {
    std::array<unsigned char, 32> bytes{};
    if (RAND_bytes(bytes.data(), static_cast<int>(bytes.size())) != 1) {
        throw std::runtime_error("Could not generate token");
    }

    constexpr char hex[] = "0123456789abcdef";
    std::string token;
    token.reserve(bytes.size() * 2);
    for (const auto byte : bytes) {
        token.push_back(hex[byte >> 4]);
        token.push_back(hex[byte & 0x0f]);
    }
    return token;
}

std::int64_t positive_id(std::string_view value) {
    std::int64_t id{};
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, id);
    if (parsed.ec != std::errc{} || parsed.ptr != end || id <= 0) {
        throw std::invalid_argument("ID must be a positive integer");
    }
    return id;
}

std::int64_t ruz_id(std::string_view value) {
    const auto id = positive_id(value);
    if (id > std::numeric_limits<std::int32_t>::max()) {
        throw std::invalid_argument("RUZ ID exceeds the supported integer range");
    }
    return id;
}

TargetType target_type(std::string_view type) {
    if (type == "group") {
        return TargetType::group;
    }
    if (type == "teacher") {
        return TargetType::teacher;
    }
    throw std::invalid_argument("Type must be group or teacher");
}

template<typename Handler>
void respond_from_ruz(httplib::Response& response, Handler handler) {
    try {
        handler();
    } catch (const std::exception&) {
        respond_error(response, 502, "Could not retrieve valid data from RUZ");
    }
}

}

void register_all_routes(httplib::Server& http, const RuzClient& ruz, const Database* database,
                         int demo_changes) {
    const auto demo = demo_changes ? std::make_shared<DemoChanges>(demo_changes) : nullptr;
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
        respond_error(response, response.status, message);
    });

    http.Post("/api/v1/auth/token", route([database](const auto& request, auto& response) {
        const auto auth = Json::parse(request.body).template get<common::AuthRequest>();
        if (auth.username.size() > 200 || auth.username.find('\0') != std::string::npos ||
            std::ranges::all_of(auth.username, [](unsigned char ch) { return std::isspace(ch); })) {
            throw std::invalid_argument("Username must contain between 1 and 200 bytes of non-blank text");
        }
        if (!database) {
            respond_error(response, 503, "Database is not configured");
            return;
        }
        const auto token = generate_token();
        if (!database->register_user(auth.username, token)) {
            respond_error(response, 409, "Username is already registered");
            return;
        }
        respond(response, 201, common::AuthResponse{token});
    }));

    const auto directory = [&ruz, database](TargetType type) {
        return route([&ruz, database, type](const auto&, auto& response) {
            if (database) {
                if (const auto cached = database->catalogue(type)) {
                    respond(response, 200, *cached);
                    return;
                }
            }
            Json data;
            respond_from_ruz(response, [&] {
                data = type == TargetType::group ? ruz.groups() : ruz.teachers();
            });
            if (!data.is_null()) {
                if (database) {
                    database->save_catalogue(type, data);
                }
                respond(response, 200, data);
            }
        });
    };
    http.Get("/api/v1/groups", directory(TargetType::group));
    http.Get("/api/v1/teachers", directory(TargetType::teacher));
    http.Get(R"(/api/v1/(groups|teachers)/([^/]+)/schedule)", route([&ruz, database, demo](const auto& request, auto& response) {
        if (request.get_param_value_count("date") > 1) {
            throw std::invalid_argument("Provide the date parameter only once");
        }
        const auto date = request.has_param("date")
            ? parse_date(request.get_param_value("date"))
            : current_ruz_date();
        const Target target{request.matches[1] == "groups" ? TargetType::group : TargetType::teacher,
                            ruz_id(request.matches[2].str())};
        // Public schedule requests remain available without a token.
        const auto user = database ? request_user(*database, request) : std::nullopt;
        if (user) {
            if (demo) {
                if (const auto example = demo->schedule(*user, target, date)) {
                    respond(response, 200, *example);
                    return;
                }
            }
            if (const auto cached = database->cached_schedule(*user, target, date)) {
                respond(response, 200, *cached);
                return;
            }
        }
        std::optional<Json> schedule;
        respond_from_ruz(response, [&] {
            schedule = ruz.schedule(target, date);
            if (!schedule) {
                respond_error(response, 404, "Group or teacher was not found");
            }
        });
        if (schedule) {
            if (user) {
                database->track_schedule(*user, target, *schedule);
            }
            respond(response, 200, *schedule);
        }
    }));

    http.Get("/api/v1/favorites", authenticated(database, [](const auto& db, auto user, const auto&, auto& response) {
        respond(response, 200, Json{{"favorites", db.list_favorites(user)}});
    }));
    http.Post("/api/v1/favorites", authenticated(database, [&ruz](const auto& db, auto user, const auto& request, auto& response) {
        const auto body = Json::parse(request.body);
        const auto type = target_type(body.at("type").template get<std::string>());
        const auto& id = body.at("object_id");
        if (!id.is_number_integer()) {
            throw std::invalid_argument("object_id must be a positive integer");
        }
        const Target requested_target{type, ruz_id(id.dump())};
        auto target = db.cached_target(requested_target);
        try {
            if (!target) {
                target = ruz.find_target(requested_target);
            }
        } catch (const std::exception&) {
            respond_error(response, 502, "Could not retrieve valid data from RUZ");
            return;
        }
        if (!target) {
            respond_error(response, 404, "Group or teacher was not found");
            return;
        }
        const auto favorite = db.add_favorite(user, *target);
        if (!favorite) {
            respond_error(response, 409, "Object is already in favorites");
            return;
        }
        respond(response, 201, *favorite);
    }));
    http.Delete(R"(/api/v1/favorites/([^/]+))", authenticated(database, [](const auto& db, auto user, const auto& request, auto& response) {
        if (!db.remove_favorite(user, positive_id(request.matches[1].str()))) {
            respond_error(response, 404, "Favorite was not found");
            return;
        }
        response.status = 204;
    }));
    http.Get("/api/v1/changes", authenticated(database, [demo](const auto& db, auto user, const auto&, auto& response) {
        respond(response, 200, demo ? demo->list(user) : db.list_changes(user));
    }));
    http.Post(R"(/api/v1/changes/([^/]+)/read)", authenticated(database, [demo](const auto& db, auto user,
                                                                               const auto& request, auto& response) {
        const auto id = positive_id(request.matches[1].str());
        if (!(demo ? demo->mark_read(user, id) : db.mark_change_read(user, id))) {
            respond_error(response, 404, "Notification was not found");
            return;
        }
        response.status = 204;
    }));
}

}
