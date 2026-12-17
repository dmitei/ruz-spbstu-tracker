#include <common/auth_dto.hpp>

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include <string>

using nlohmann::json;

TEST(AuthDto, SerializesRequest) {
  common::AuthRequest request{ "kate" };
  EXPECT_EQ(json(request).dump(), R"({"username":"kate"})");
}

TEST(AuthDto, DeserializesRequest) {
  auto request = json::parse(R"({"username": "kate"})").get<common::AuthRequest>();
  EXPECT_EQ(request.username, "kate");
}

TEST(AuthDto, SerializesAndDeserializesResponse) {
  common::AuthResponse response{ "abc" };
  EXPECT_EQ(json(response).dump(), R"({"token":"abc"})");
  EXPECT_EQ(json::parse(R"({"token": "abc"})").get<common::AuthResponse>().token, "abc");
}

TEST(AuthDto, SerializesAndDeserializesError) {
  common::ErrorResponse error{ "Invalid username" };
  EXPECT_EQ(json(error).dump(), R"({"error":"Invalid username"})");
  EXPECT_EQ(json::parse(R"({"error": "x"})").get<common::ErrorResponse>().error, "x");
}

TEST(AuthDto, RoundTripKeepsNonAsciiText) {
  const std::string name = "J\u00fcrgen \u4e2d"; // non-ASCII text, written with escapes
  common::AuthRequest request{ name };
  auto restored = json::parse(json(request).dump()).get<common::AuthRequest>();
  EXPECT_EQ(restored.username, name);
}

TEST(AuthDto, MissingFieldThrows) {
  EXPECT_THROW(json::parse("{}").get<common::AuthRequest>(), json::exception);
  EXPECT_THROW(json::parse("{}").get<common::AuthResponse>(), json::exception);
  EXPECT_THROW(json::parse("{}").get<common::ErrorResponse>(), json::exception);
}

TEST(AuthDto, WrongFieldTypeThrows) {
  EXPECT_THROW(json::parse(R"({"token": 5})").get<common::AuthResponse>(),
      json::exception);
}
