#include <client/network/async_api_client.hpp>

#include "client_test_doubles.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <mutex>
#include <string>
#include <vector>

using client_test::make_fake_api;
using client_test::token_error;
using client_test::token_ok;
using client_test::TokenResult;
using client_test::wait_until;

namespace {

  // Collects the results that arrive from the background thread.
  class Collector {
  public:
    client::AsyncApiClient::TokenCallback callback() {
      return [this](const TokenResult& result) {
        std::lock_guard<std::mutex> lock(mutex_);
        results_.push_back(result);
      };
    }

    std::vector<TokenResult> results() const {
      std::lock_guard<std::mutex> lock(mutex_);
      return results_;
    }

    std::size_t size() const { return results().size(); }

  private:
    mutable std::mutex mutex_;
    std::vector<TokenResult> results_;
  };

  // Members are destroyed in reverse order: the async client (and its worker thread)
  // is stopped first, so no callback can outlive the collector or the fake.
  class AsyncApiClientTest : public testing::Test {
  protected:
    std::shared_ptr<client_test::FakeApiClient> fake = make_fake_api();
    Collector collector;
    client::AsyncApiClient async{ fake };
  };

}

TEST_F(AsyncApiClientTest, DeliversSuccessfulResultToCallback) {
  fake->set_result(token_ok("token-42", 201));

  async.request_token_async("kate", collector.callback());
  ASSERT_TRUE(wait_until([&] { return collector.size() == 1; }));

  const auto result = collector.results().at(0);
  EXPECT_TRUE(result.is_ok());
  EXPECT_EQ(result.data.token, "token-42");
  EXPECT_EQ(result.status_code, 201);
  EXPECT_EQ(fake->usernames(), (std::vector<std::string>{ "kate" }));
}

TEST_F(AsyncApiClientTest, DeliversFailureToCallback) {
  fake->set_result(token_error("Invalid username", 400));

  async.request_token_async("", collector.callback());
  ASSERT_TRUE(wait_until([&] { return collector.size() == 1; }));

  const auto result = collector.results().at(0);
  EXPECT_FALSE(result.is_ok());
  EXPECT_EQ(result.error, "Invalid username");
  EXPECT_EQ(result.status_code, 400);
}

TEST_F(AsyncApiClientTest, ProcessesRequestsInOrder) {
  async.request_token_async("a", collector.callback());
  async.request_token_async("b", collector.callback());
  async.request_token_async("c", collector.callback());
  ASSERT_TRUE(wait_until([&] { return collector.size() == 3; }));

  EXPECT_EQ(fake->usernames(), (std::vector<std::string>{ "a", "b", "c" }));
}

TEST_F(AsyncApiClientTest, DoesNotBlockTheCaller) {
  fake->set_delay(std::chrono::milliseconds(300));

  const auto start = std::chrono::steady_clock::now();
  async.request_token_async("kate", collector.callback());
  const auto elapsed = std::chrono::steady_clock::now() - start;

  EXPECT_LT(elapsed, std::chrono::milliseconds(150)); // the request itself takes 300 ms
  EXPECT_TRUE(wait_until([&] { return collector.size() == 1; }));
}

TEST_F(AsyncApiClientTest, AcceptsEmptyCallback) {
  async.request_token_async("kate", nullptr);
  EXPECT_TRUE(wait_until([&] { return fake->calls() == 1; }));
}

TEST_F(AsyncApiClientTest, DestructorStopsIdleWorker) {
  {
    client::AsyncApiClient another(fake);
  } // must not hang
  SUCCEED();
}
