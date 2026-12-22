#include "test_server.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <string>

using nlohmann::json;
using server_test::TestServer;

namespace {

  class RoutesTest : public testing::Test {
  protected:
    [[nodiscard]] static std::string username_body(const std::string& username) {
      return json{ { "username", username } }.dump();
    }

    TestServer server;
  };

}

TEST_F(RoutesTest, TokenRequestNeedsDatabase) {
  const auto reply = server.post("/api/v1/auth/token", username_body("kate"));

  EXPECT_EQ(reply.status, 503);
  EXPECT_EQ(reply.error(), "Database is not configured");
}

TEST_F(RoutesTest, TokenRequestRejectsBlankUsername) {
  for (const char* username : { "", " ", "   ", "\t\n" }) {
    const auto reply = server.post("/api/v1/auth/token", username_body(username));

    EXPECT_EQ(reply.status, 400) << "username: '" << username << "'";
    EXPECT_EQ(
        reply.error(), "Username must contain between 1 and 200 bytes of non-blank text");
  }
}

TEST_F(RoutesTest, TokenRequestRejectsNulCharacterInUsername) {
  const auto reply = server.post("/api/v1/auth/token", username_body(std::string("a\0b", 3)));

  EXPECT_EQ(reply.status, 400);
}

TEST_F(RoutesTest, TokenRequestAcceptsUsernameOf200BytesButNotMore) {

  EXPECT_EQ(server.post("/api/v1/auth/token", username_body(std::string(200, 'a'))).status, 503);
  EXPECT_EQ(server.post("/api/v1/auth/token", username_body(std::string(201, 'a'))).status, 400);
}

TEST_F(RoutesTest, TokenRequestRejectsMalformedBodies) {
  for (const char* body : { "", "not json", "{}", "[]", R"({"username": 5})",
         R"({"username": null})", R"({"name": "kate"})" }) {
    const auto reply = server.post("/api/v1/auth/token", body);

    EXPECT_EQ(reply.status, 400) << "body: " << body;
    EXPECT_EQ(reply.error(), "Invalid JSON request") << "body: " << body;
  }
}

TEST_F(RoutesTest, ErrorsAreJsonThatMustNotBeCached) {
  const auto reply = server.post("/api/v1/auth/token", "not json");

  EXPECT_EQ(reply.header("Content-Type"), "application/json");
  EXPECT_EQ(reply.header("Cache-Control"), "no-store");
}

TEST_F(RoutesTest, UnknownRouteGetsJsonNotFound) {
  const auto reply = server.get("/api/v1/no-such-route");

  EXPECT_EQ(reply.status, 404);
  EXPECT_EQ(reply.error(), "Route not found");
  EXPECT_EQ(reply.header("Content-Type"), "application/json");
}

TEST_F(RoutesTest, ScheduleRouteDoesNotMatchOtherObjectTypes) {
  EXPECT_EQ(server.get("/api/v1/rooms/1/schedule").status, 404);
}

TEST_F(RoutesTest, ChangesAreNotImplementedYet) {
  const auto reply = server.get("/api/v1/changes");

  EXPECT_EQ(reply.status, 501);
  EXPECT_EQ(reply.error(), "Schedule change tracking is not available yet");
}

TEST_F(RoutesTest, FavoritesNeedDatabase) {
  const auto listed = server.get("/api/v1/favorites");
  const auto added = server.post("/api/v1/favorites", R"({"type": "group", "object_id": 1})");
  const auto removed = server.del("/api/v1/favorites/1");

  for (const auto* reply : { &listed, &added, &removed }) {
    EXPECT_EQ(reply->status, 503);
    EXPECT_EQ(reply->error(), "Database is not configured");
  }
}

TEST_F(RoutesTest, ScheduleRejectsIdThatIsNotAPositiveInteger) {
  for (const char* id : { "abc", "0", "-5", "1.5", "12x", "99999999999999999999" }) {
    const auto reply = server.get(std::string("/api/v1/groups/") + id + "/schedule");

    EXPECT_EQ(reply.status, 400) << "id: " << id;
    EXPECT_EQ(reply.error(), "ID must be a positive integer") << "id: " << id;
  }
}

TEST_F(RoutesTest, TeacherScheduleRejectsInvalidIdToo) {
  const auto reply = server.get("/api/v1/teachers/0/schedule");

  EXPECT_EQ(reply.status, 400);
  EXPECT_EQ(reply.error(), "ID must be a positive integer");
}

TEST_F(RoutesTest, ScheduleRejectsWrongDateFormat) {
  for (const char* date : { "2026-12-7", "07.12.2026", "tomorrow", "" }) {
    const auto reply = server.get(std::string("/api/v1/groups/1/schedule?date=") + date);

    EXPECT_EQ(reply.status, 400) << "date: '" << date << "'";
    EXPECT_EQ(reply.error(), "Date must use the YYYY-MM-DD format") << "date: " << date;
  }
}

TEST_F(RoutesTest, ScheduleRejectsImpossibleDate) {
  const auto reply = server.get("/api/v1/groups/1/schedule?date=2026-02-30");

  EXPECT_EQ(reply.status, 400);
  EXPECT_EQ(reply.error(), "Invalid date");
}

TEST_F(RoutesTest, ScheduleRejectsRepeatedDateParameter) {
  const auto reply =
      server.get("/api/v1/groups/1/schedule?date=2026-12-07&date=2026-12-14");

  EXPECT_EQ(reply.status, 400);
  EXPECT_EQ(reply.error(), "Provide the date parameter only once");
}

TEST_F(RoutesTest, DirectoriesReportBadGatewayWhenRuzIsUnavailable) {
  for (const char* path : { "/api/v1/groups", "/api/v1/teachers" }) {
    const auto reply = server.get(path);

    EXPECT_EQ(reply.status, 502) << path;
    EXPECT_EQ(reply.error(), "Could not retrieve valid data from RUZ") << path;
  }
}

TEST_F(RoutesTest, SchedulesReportBadGatewayWhenRuzIsUnavailable) {
  for (const char* path : { "/api/v1/groups/33/schedule", "/api/v1/teachers/7/schedule",
         "/api/v1/groups/33/schedule?date=2026-12-07" }) {
    const auto reply = server.get(path);

    EXPECT_EQ(reply.status, 502) << path;
    EXPECT_EQ(reply.error(), "Could not retrieve valid data from RUZ") << path;
  }
}
