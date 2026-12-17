#include <client/network/http_api_client.hpp>

#include <gtest/gtest.h>

#include <httplib.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>

namespace {

  // Local HTTP server that imitates the project server: POST /api/v1/auth/token.
  class FakeAuthServer {
  public:
    FakeAuthServer() {
      server_.Post("/api/v1/auth/token",
          [this](const httplib::Request& request, httplib::Response& response) {
            std::lock_guard<std::mutex> lock(mutex_);
            last_body_ = request.body;
            last_content_type_ = request.get_header_value("Content-Type");
            response.status = status_;
            response.set_content(body_, content_type_);
          });
      port_ = server_.bind_to_any_port("127.0.0.1");
      if (port_ < 0)
        throw std::runtime_error("failed to bind a port for the test server");
      thread_ = std::thread([this] { server_.listen_after_bind(); });
      while (!server_.is_running())
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    ~FakeAuthServer() {
      server_.stop();
      thread_.join();
    }

    void respond_with(int status, std::string body,
        std::string content_type = "application/json") {
      std::lock_guard<std::mutex> lock(mutex_);
      status_ = status;
      body_ = std::move(body);
      content_type_ = std::move(content_type);
    }

    std::string last_body() const {
      std::lock_guard<std::mutex> lock(mutex_);
      return last_body_;
    }

    std::string last_content_type() const {
      std::lock_guard<std::mutex> lock(mutex_);
      return last_content_type_;
    }

    client::HttpApiClient make_client() const {
      return client::HttpApiClient("127.0.0.1", static_cast<uint16_t>(port_),
          std::chrono::seconds(3));
    }

  private:
    httplib::Server server_;
    std::thread thread_;
    int port_ = 0;
    mutable std::mutex mutex_;
    int status_ = 200;
    std::string body_ = R"({"token": "default"})";
    std::string content_type_ = "application/json";
    std::string last_body_;
    std::string last_content_type_;
  };

  // A port nobody listens on.
  uint16_t unused_port() {
    httplib::Server server;
    return static_cast<uint16_t>(server.bind_to_any_port("127.0.0.1"));
  }

  class HttpApiClientTest : public testing::Test {
  protected:
    FakeAuthServer server;
  };

}

TEST_F(HttpApiClientTest, ReturnsTokenOnOk) {
  server.respond_with(200, R"({"token": "abc"})");

  auto result = server.make_client().request_token("kate");

  ASSERT_TRUE(result.is_ok()) << result.error;
  EXPECT_EQ(result.data.token, "abc");
  EXPECT_EQ(result.status_code, 200);
}

TEST_F(HttpApiClientTest, AcceptsCreatedResponse) {
  server.respond_with(201, R"({"token": "fresh"})");

  auto result = server.make_client().request_token("kate");

  ASSERT_TRUE(result.is_ok()) << result.error;
  EXPECT_EQ(result.data.token, "fresh");
  EXPECT_EQ(result.status_code, 201);
}

TEST_F(HttpApiClientTest, SendsUsernameAsJson) {
  server.make_client().request_token("kate");

  const auto sent = nlohmann::json::parse(server.last_body());
  EXPECT_EQ(sent.at("username").get<std::string>(), "kate");
  EXPECT_EQ(server.last_content_type().rfind("application/json", 0), 0u);
}

TEST_F(HttpApiClientTest, FailsOnEmptyToken) {
  server.respond_with(200, R"({"token": ""})");

  auto result = server.make_client().request_token("kate");

  EXPECT_FALSE(result.is_ok());
  EXPECT_NE(result.error.find("empty token"), std::string::npos);
  EXPECT_EQ(result.status_code, 200);
}

TEST_F(HttpApiClientTest, FailsOnMalformedJson) {
  server.respond_with(200, "not json", "text/plain");

  auto result = server.make_client().request_token("kate");

  EXPECT_FALSE(result.is_ok());
  EXPECT_NE(result.error.find("Failed to parse response JSON"), std::string::npos);
}

TEST_F(HttpApiClientTest, FailsWhenTokenFieldIsMissing) {
  server.respond_with(200, R"({"something": 1})");

  auto result = server.make_client().request_token("kate");

  EXPECT_FALSE(result.is_ok());
  EXPECT_NE(result.error.find("Failed to parse response JSON"), std::string::npos);
}

TEST_F(HttpApiClientTest, ReportsErrorMessageFromServer) {
  server.respond_with(400, R"({"error": "Invalid username"})");

  auto result = server.make_client().request_token("");

  EXPECT_FALSE(result.is_ok());
  EXPECT_EQ(result.error, "Invalid username");
  EXPECT_EQ(result.status_code, 400);
}

TEST_F(HttpApiClientTest, ReportsPlainTextServerError) {
  server.respond_with(500, "boom", "text/plain");

  auto result = server.make_client().request_token("kate");

  EXPECT_FALSE(result.is_ok());
  EXPECT_EQ(result.error, "Server error (500): boom");
  EXPECT_EQ(result.status_code, 500);
}

TEST_F(HttpApiClientTest, UsesGenericMessageWhenErrorJsonHasNoErrorField) {
  server.respond_with(404, R"({"message": "nope"})");

  auto result = server.make_client().request_token("kate");

  EXPECT_FALSE(result.is_ok());
  EXPECT_NE(result.error.find("Server error (404)"), std::string::npos);
  EXPECT_EQ(result.status_code, 404);
}

TEST(HttpApiClientConnection, ReportsConnectionFailure) {
  client::HttpApiClient client("127.0.0.1", unused_port(), std::chrono::seconds(1));

  auto result = client.request_token("kate");

  EXPECT_FALSE(result.is_ok());
  EXPECT_EQ(result.error.rfind("Connection failed", 0), 0u);
  EXPECT_EQ(result.status_code, 0);
}
