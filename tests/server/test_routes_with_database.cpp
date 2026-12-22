#include "database_fixture.hpp"
#include "test_server.hpp"

#include <gtest/gtest.h>
#include <httplib.h>
#include <nlohmann/json.hpp>

#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using nlohmann::json;
using server_test::random_token;
using server_test::unique_name;

namespace {

  struct User {
    std::string name;
    std::string token;
  };

  class RoutesWithDatabaseTest : public server_test::DatabaseFixture {
  protected:
    void SetUp() override {
      DatabaseFixture::SetUp();
      if (!IsSkipped())
        server.emplace(&*database);
    }

    [[nodiscard]] User register_user() const {
      User user;
      user.name = unique_name("kate");
      const auto reply =
          server->post("/api/v1/auth/token", json{ { "username", user.name } }.dump());
      EXPECT_EQ(reply.status, 201);
      user.token = reply.json().at("token").get<std::string>();
      return user;
    }

    [[nodiscard]] static httplib::Headers bearer(const std::string& token) {
      return { { "Authorization", "Bearer " + token } };
    }

    std::int64_t add_favorite(const User& user, const char* type, std::int64_t id,
        const std::string& name) const {
      const auto user_id = database->find_user(user.token).value();
      const server::Target target{
        std::string(type) == "group" ? server::TargetType::group : server::TargetType::teacher,
        id
      };
      return database->add_favorite(user_id, server::NamedTarget{ target, name })
          ->at("id")
          .get<std::int64_t>();
    }

    std::optional<server_test::TestServer> server;
  };

}

TEST_F(RoutesWithDatabaseTest, TokenRouteIssuesA64CharacterLowercaseHexToken) {
  const auto user = register_user();

  EXPECT_EQ(user.token.size(), 64u);
  EXPECT_EQ(user.token.find_first_not_of("0123456789abcdef"), std::string::npos);
}

TEST_F(RoutesWithDatabaseTest, IssuedTokenOpensProtectedRoutes) {
  const auto user = register_user();

  const auto reply = server->get("/api/v1/favorites", bearer(user.token));

  EXPECT_EQ(reply.status, 200);
  EXPECT_EQ(reply.json(), json::parse(R"({"favorites": []})"));
}

TEST_F(RoutesWithDatabaseTest, SecondRegistrationOfTheSameNameIsRejected) {
  const auto user = register_user();

  const auto reply = server->post("/api/v1/auth/token", json{ { "username", user.name } }.dump());

  EXPECT_EQ(reply.status, 409);
  EXPECT_EQ(reply.error(), "Username is already registered");
}

TEST_F(RoutesWithDatabaseTest, DifferentUsersGetDifferentTokens) {
  EXPECT_NE(register_user().token, register_user().token);
}

TEST_F(RoutesWithDatabaseTest, RequestWithoutAuthorizationIsRejected) {
  const auto reply = server->get("/api/v1/favorites");

  EXPECT_EQ(reply.status, 401);
  EXPECT_EQ(reply.error(), "A valid bearer token is required");
  EXPECT_EQ(reply.header("WWW-Authenticate"), "Bearer");
}

TEST_F(RoutesWithDatabaseTest, MalformedAuthorizationHeadersAreRejected) {
  const auto user = register_user();

  const std::vector<std::string> values{ "Basic dXNlcjpwYXNz", "Bearer", "Bearer short",
    "Bearer " + user.token + "0", user.token, "Bearer " + std::string(64, 'A'),
    "Bearer " + std::string(64, 'g') };

  for (const auto& value : values) {
    const auto reply =
        server->get("/api/v1/favorites", httplib::Headers{ { "Authorization", value } });

    EXPECT_EQ(reply.status, 401) << "Authorization: " << value;
  }
}

TEST_F(RoutesWithDatabaseTest, UppercaseHexTokenIsRejectedEvenIfItMatchesAUser) {
  const auto user = register_user();
  std::string upper = user.token;
  for (auto& ch : upper)
    ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
  ASSERT_NE(upper, user.token);

  EXPECT_EQ(server->get("/api/v1/favorites", bearer(upper)).status, 401);
}

TEST_F(RoutesWithDatabaseTest, UnknownWellFormedTokenIsRejected) {
  EXPECT_EQ(server->get("/api/v1/favorites", bearer(random_token())).status, 401);
}

TEST_F(RoutesWithDatabaseTest, SchemeNameIsCaseInsensitive) {
  const auto user = register_user();

  const auto reply = server->get("/api/v1/favorites",
      httplib::Headers{ { "Authorization", "bEaReR " + user.token } });

  EXPECT_EQ(reply.status, 200);
}

TEST_F(RoutesWithDatabaseTest, TwoAuthorizationHeadersAreRejected) {
  const auto user = register_user();

  const auto reply = server->get("/api/v1/favorites",
      httplib::Headers{ { "Authorization", "Bearer " + user.token },
        { "Authorization", "Bearer " + user.token } });

  EXPECT_EQ(reply.status, 401);
}

TEST_F(RoutesWithDatabaseTest, EveryFavoritesRouteRequiresAToken) {
  EXPECT_EQ(server->post("/api/v1/favorites", R"({"type": "group", "object_id": 1})").status, 401);
  EXPECT_EQ(server->del("/api/v1/favorites/1").status, 401);
}

TEST_F(RoutesWithDatabaseTest, FavoritesShowStoredObjects) {
  const auto user = register_user();
  const auto group_id = add_favorite(user, "group", 33, "5130904/40105");
  const auto teacher_id = add_favorite(user, "teacher", 7, "Ivanov I.I.");

  const auto reply = server->get("/api/v1/favorites", bearer(user.token));

  ASSERT_EQ(reply.status, 200);
  const auto favorites = reply.json().at("favorites");
  ASSERT_EQ(favorites.size(), 2u);
  EXPECT_EQ(favorites[0],
      json::parse(R"({"id": )" + std::to_string(group_id) +
                  R"(, "type": "group", "object": {"id": 33, "name": "5130904/40105"}})"));
  EXPECT_EQ(favorites[1].at("id").get<std::int64_t>(), teacher_id);
  EXPECT_EQ(favorites[1].at("object").at("name").get<std::string>(), "Ivanov I.I.");
}

TEST_F(RoutesWithDatabaseTest, FavoritesOfOtherUsersAreInvisible) {
  const auto owner = register_user();
  const auto stranger = register_user();
  add_favorite(owner, "group", 33, "A");

  const auto reply = server->get("/api/v1/favorites", bearer(stranger.token));

  EXPECT_EQ(reply.json(), json::parse(R"({"favorites": []})"));
}

TEST_F(RoutesWithDatabaseTest, AddFavoriteRejectsInvalidRequests) {
  struct Case {
    const char* body;
    const char* error;
  };
  const Case cases[] = {
    { R"({"type": "faculty", "object_id": 5})", "Type must be group or teacher" },
    { R"({"type": "group", "object_id": "5"})", "object_id must be a positive integer" },
    { R"({"type": "group", "object_id": 1.5})", "object_id must be a positive integer" },
    { R"({"type": "group", "object_id": 0})", "ID must be a positive integer" },
    { R"({"type": "group", "object_id": -3})", "ID must be a positive integer" },
    { R"({"type": "group", "object_id": 18446744073709551615})",
      "ID must be a positive integer" },
    { R"({"type": "group"})", "Invalid JSON request" },
    { R"({"object_id": 5})", "Invalid JSON request" },
    { R"({"type": 5, "object_id": 5})", "Invalid JSON request" },
    { "not json", "Invalid JSON request" },
  };
  const auto user = register_user();

  for (const auto& test : cases) {
    const auto reply = server->post("/api/v1/favorites", test.body, bearer(user.token));

    EXPECT_EQ(reply.status, 400) << "body: " << test.body;
    EXPECT_EQ(reply.error(), test.error) << "body: " << test.body;
  }
}

TEST_F(RoutesWithDatabaseTest, AddFavoriteReportsBadGatewayWhenRuzIsUnavailable) {
  const auto user = register_user();

  const auto reply = server->post(
      "/api/v1/favorites", R"({"type": "group", "object_id": 33})", bearer(user.token));

  EXPECT_EQ(reply.status, 502);
  EXPECT_EQ(reply.error(), "Could not retrieve valid data from RUZ");
  EXPECT_EQ(server->get("/api/v1/favorites", bearer(user.token)).json(),
      json::parse(R"({"favorites": []})"));
}

TEST_F(RoutesWithDatabaseTest, OwnFavoriteIsDeletedOnce) {
  const auto user = register_user();
  const auto id = add_favorite(user, "group", 33, "A");
  const auto path = "/api/v1/favorites/" + std::to_string(id);

  const auto first = server->del(path, bearer(user.token));
  const auto second = server->del(path, bearer(user.token));

  EXPECT_EQ(first.status, 204);
  EXPECT_TRUE(first.body.empty());
  EXPECT_EQ(second.status, 404);
  EXPECT_EQ(second.error(), "Favorite was not found");
  EXPECT_EQ(server->get("/api/v1/favorites", bearer(user.token)).json(),
      json::parse(R"({"favorites": []})"));
}

TEST_F(RoutesWithDatabaseTest, FavoriteOfAnotherUserIsNotDeleted) {
  const auto owner = register_user();
  const auto stranger = register_user();
  const auto id = add_favorite(owner, "group", 33, "A");

  const auto reply =
      server->del("/api/v1/favorites/" + std::to_string(id), bearer(stranger.token));

  EXPECT_EQ(reply.status, 404);
  EXPECT_EQ(server->get("/api/v1/favorites", bearer(owner.token)).json().at("favorites").size(),
      1u);
}

TEST_F(RoutesWithDatabaseTest, DeleteRejectsIdThatIsNotAPositiveInteger) {
  const auto user = register_user();

  for (const char* id : { "abc", "0", "-1", "1.5" }) {
    const auto reply = server->del(std::string("/api/v1/favorites/") + id, bearer(user.token));

    EXPECT_EQ(reply.status, 400) << "id: " << id;
    EXPECT_EQ(reply.error(), "ID must be a positive integer") << "id: " << id;
  }
}
