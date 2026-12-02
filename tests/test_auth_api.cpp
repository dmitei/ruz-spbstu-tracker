#include "auth_api.hpp"
#include "network/http_api_client.hpp"

#include <gtest/gtest.h>
#include <httplib.h>
#include <nlohmann/json.hpp>

#include <thread>

namespace {

class AuthApiTest : public testing::Test {
protected:
    void SetUp() override {
        server::register_auth_routes(http_);
        port_ = http_.bind_to_any_port("127.0.0.1");
        ASSERT_GT(port_, 0);
        listener_ = std::thread([this] { http_.listen_after_bind(); });
        http_.wait_until_ready();
    }

    void TearDown() override {
        if (listener_.joinable()) {
            http_.stop();
            listener_.join();
        }
    }

    httplib::Server http_;
    int port_{};
    std::thread listener_;
};

TEST_F(AuthApiTest, ExistingClientReceivesUniqueTokens) {
    client::HttpApiClient client("127.0.0.1", static_cast<uint16_t>(port_));
    const auto first = client.request_token("Студент");
    ASSERT_TRUE(first.is_ok()) << first.error;
    ASSERT_EQ(first.data.token.size(), 64U);
    EXPECT_EQ(first.data.token.find_first_not_of("0123456789abcdef"), std::string::npos);

    const auto second = client.request_token("Студент");
    ASSERT_TRUE(second.is_ok()) << second.error;
    EXPECT_NE(first.data.token, second.data.token);
}

TEST_F(AuthApiTest, MalformedRequestsReturnJsonErrors) {
    httplib::Client client("127.0.0.1", port_);
    for (const char* body : {"{", "{}", R"({"username":42})", R"({"username":""})",
                             R"({"username":"  "})"}) {
        SCOPED_TRACE(body);
        const auto response = client.Post("/api/v1/auth/token", body, "application/json");
        ASSERT_TRUE(response);
        EXPECT_EQ(response->status, 400);
        const auto error = nlohmann::json::parse(response->body).get<common::ErrorResponse>();
        EXPECT_FALSE(error.error.empty());
    }
}

}
