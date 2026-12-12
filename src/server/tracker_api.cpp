#include "tracker_api.hpp"

#include "tracker.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <iostream>
#include <regex>

#include <common/auth_dto.hpp>
#include <httplib.h>

namespace server {

namespace {

std::int64_t positive_id(std::string_view value) {
    std::int64_t id{};
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, id);
    if (parsed.ec != std::errc{} || parsed.ptr != end || id <= 0) {
        throw ApiError(400, "ID must be a positive integer");
    }
    return id;
}

std::string username_from(const httplib::Request& request) {
    auto username = request.get_header_value("X-Username");
    if (username.size() > 200 ||
        std::ranges::all_of(username, [](unsigned char ch) { return std::isspace(ch); })) {
        throw ApiError(400, "X-Username header is required and must be at most 200 bytes");
    }
    return username;
}

std::string since_from(const httplib::Request& request) {
    if (!request.has_param("since")) {
        return {};
    }
    auto since = request.get_param_value("since");
    if (since.size() == 10) {
        parse_date(since);
        return since + "T00:00:00Z";
    }
    static const std::regex timestamp(
        R"([0-9]{4}-[0-9]{2}-[0-9]{2}T([01][0-9]|2[0-3]):[0-5][0-9]:[0-5][0-9](\.[0-9]{1,6})?(Z|[+-](0[0-9]|1[0-4]):[0-5][0-9]))");
    if (since.size() > 32 || !std::regex_match(since, timestamp)) {
        throw ApiError(400, "since must be a date in YYYY-MM-DD format or an RFC 3339 timestamp");
    }
    parse_date(since.substr(0, 10));
    return since;
}

void respond(httplib::Response& response, int status, const Json& json) {
    response.status = status;
    response.set_header("Cache-Control", "no-store");
    response.set_content(json.dump(-1, ' ', false, Json::error_handler_t::replace), "application/json");
}

template<class Handler>
httplib::Server::Handler route(Tracker* tracker, int status, Handler handler) {
    return [=](const httplib::Request& request, httplib::Response& response) {
        try {
            if (!tracker) {
                throw ApiError(503, "DATABASE_URL must be set to use this endpoint");
            }
            respond(response, status, handler(*tracker, request));
        } catch (const ApiError& error) {
            respond(response, error.status, common::ErrorResponse{error.what()});
        } catch (const Json::exception&) {
            respond(response, 400, common::ErrorResponse{"Invalid JSON request"});
        } catch (const std::exception& error) {
            std::cerr << request.method << ' ' << request.path << ": " << error.what() << '\n';
            respond(response, 500, common::ErrorResponse{"Internal server error"});
        }
    };
}

}

void register_tracker_routes(httplib::Server& http, Tracker* tracker) {
    http.Get("/api/v1/search", route(tracker, 200,
        [](Tracker& service, const httplib::Request& request) {
            if (!request.has_param("q")) {
                throw ApiError(400, "Search query parameter q is required");
            }
            return service.search(request.get_param_value("q"));
        }));

    http.Get(R"(/api/v1/(groups|teachers)/([^/]+)/schedule)", route(tracker, 200,
        [](Tracker& service, const httplib::Request& request) {
            const Target target{request.matches[1] == "groups" ? "group" : "teacher",
                                positive_id(request.matches[2].str())};
            const auto from = request.has_param("from")
                ? parse_date(request.get_param_value("from"))
                : monday_of(today_in_petersburg());
            const auto to = request.has_param("to")
                ? parse_date(request.get_param_value("to"))
                : monday_of(from) + std::chrono::days(6);
            return service.get_schedule(target, from, to);
        }));

    http.Get("/api/v1/favorites", route(tracker, 200,
        [](Tracker& service, const httplib::Request& request) {
            return service.list_favorites(username_from(request));
        }));

    http.Post("/api/v1/favorites", route(tracker, 201,
        [](Tracker& service, const httplib::Request& request) {
            const auto username = username_from(request);
            const auto json = Json::parse(request.body);
            const auto type = json.at("type").get<std::string>();
            const auto& id = json.at("object_id");
            if ((type != "group" && type != "teacher") || !id.is_number_integer()) {
                throw ApiError(400, "type must be group or teacher and object_id must be an integer");
            }
            return service.add_favorite(username, {type, positive_id(id.dump())});
        }));

    http.Delete(R"(/api/v1/favorites/([^/]+))", route(tracker, 200,
        [](Tracker& service, const httplib::Request& request) {
            service.remove_favorite(username_from(request), positive_id(request.matches[1].str()));
            return Json{{"deleted", true}};
        }));

    http.Get("/api/v1/changes", route(tracker, 200,
        [](Tracker& service, const httplib::Request& request) {
            return service.list_changes(username_from(request), since_from(request));
        }));

    http.Get("/api/v1/notifications", route(tracker, 200,
        [](Tracker& service, const httplib::Request& request) {
            return service.list_notifications(username_from(request));
        }));

    http.Post(R"(/api/v1/notifications/([^/]+)/read)", route(tracker, 200,
        [](Tracker& service, const httplib::Request& request) {
            service.mark_notification_read(username_from(request),
                                           positive_id(request.matches[1].str()));
            return Json{{"is_read", true}};
        }));
}

}
