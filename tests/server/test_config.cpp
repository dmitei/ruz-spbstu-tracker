#include <server/config.hpp>

#include <gtest/gtest.h>

#include <initializer_list>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

  server::Config parse(std::initializer_list<const char*> args) {
    std::vector<std::string> storage{ "server" };
    for (const char* arg : args)
      storage.emplace_back(arg);

    std::vector<char*> argv;
    for (auto& arg : storage)
      argv.push_back(arg.data());
    return server::parse_arguments(static_cast<int>(argv.size()), argv.data());
  }

}

TEST(ServerConfig, HasDefaultsWithoutArguments) {
  const auto config = parse({});

  EXPECT_EQ(config.host, "0.0.0.0");
  EXPECT_EQ(config.port, 8080);
  EXPECT_TRUE(config.database_url.empty());
  EXPECT_EQ(config.ruz_host, "ruz.spbstu.ru");
  EXPECT_FALSE(config.help);
}

TEST(ServerConfig, ParsesAllOptions) {
  const auto config = parse({ "--host", "127.0.0.1", "--port", "9090", "--database-url",
    "postgresql://postgres:secret@db:5432/mydb", "--ruz-host", "example.org" });

  EXPECT_EQ(config.host, "127.0.0.1");
  EXPECT_EQ(config.port, 9090);
  EXPECT_EQ(config.database_url, "postgresql://postgres:secret@db:5432/mydb");
  EXPECT_EQ(config.ruz_host, "example.org");
}

TEST(ServerConfig, HelpFlagSetsHelp) {
  EXPECT_TRUE(parse({ "--help" }).help);
}

TEST(ServerConfig, KeepsDatabaseUrlExactlyAsGiven) {
  const std::string url = "postgresql://user:p%40ss@db:5432/mydb?sslmode=disable";

  EXPECT_EQ(parse({ "--database-url", url.c_str() }).database_url, url);
}

TEST(ServerConfig, LastValueOfRepeatedOptionWins) {
  const auto config = parse({ "--port", "1000", "--port", "2000" });

  EXPECT_EQ(config.port, 2000);
}

TEST(ServerConfig, AcceptsPortBoundaries) {
  EXPECT_EQ(parse({ "--port", "1" }).port, 1);
  EXPECT_EQ(parse({ "--port", "65535" }).port, 65535);
}

TEST(ServerConfig, RejectsInvalidPorts) {
  for (const char* port : { "0", "65536", "-1", "abc", "80x", "", " 80", "1e3", "8 0" }) {
    EXPECT_THROW(parse({ "--port", port }), std::invalid_argument) << "port: " << port;
  }
}

TEST(ServerConfig, RejectsOptionWithoutValue) {
  EXPECT_THROW(parse({ "--host" }), std::invalid_argument);
  EXPECT_THROW(parse({ "--port" }), std::invalid_argument);
  EXPECT_THROW(parse({ "--database-url" }), std::invalid_argument);
  EXPECT_THROW(parse({ "--ruz-host" }), std::invalid_argument);
}

TEST(ServerConfig, RejectsEmptyValue) {
  EXPECT_THROW(parse({ "--host", "" }), std::invalid_argument);
  EXPECT_THROW(parse({ "--database-url", "" }), std::invalid_argument);
}

TEST(ServerConfig, RejectsOptionFollowedByAnotherOption) {

  EXPECT_THROW(parse({ "--host", "--port", "80" }), std::invalid_argument);
}

TEST(ServerConfig, RejectsUnknownArguments) {
  EXPECT_THROW(parse({ "--bogus" }), std::invalid_argument);
  EXPECT_THROW(parse({ "-p", "80" }), std::invalid_argument);
  EXPECT_THROW(parse({ "positional" }), std::invalid_argument);
}

TEST(ServerConfig, AcceptsPlainHostNamesAndAddressesForRuz) {
  EXPECT_EQ(parse({ "--ruz-host", "ruz.spbstu.ru" }).ruz_host, "ruz.spbstu.ru");
  EXPECT_EQ(parse({ "--ruz-host", "127.0.0.1" }).ruz_host, "127.0.0.1");
}

TEST(ServerConfig, RejectsRuzHostWithSchemePathPortOrCredentials) {
  for (const char* host : { "https://ruz.spbstu.ru", "ruz.spbstu.ru/api", "ruz.spbstu.ru:443",
         "user@ruz.spbstu.ru", "ruz spbstu.ru", "ruz.spbstu.ru?x=1", "ruz.spbstu.ru#top" }) {
    EXPECT_THROW(parse({ "--ruz-host", host }), std::invalid_argument) << "host: " << host;
  }
}

TEST(ServerConfig, UsageMentionsEveryOption) {
  std::ostringstream out;

  server::print_usage(out);

  const std::string text = out.str();
  EXPECT_NE(text.find("Usage: server"), std::string::npos);
  for (const char* option : { "--host", "--port", "--database-url", "--ruz-host", "--help" })
    EXPECT_NE(text.find(option), std::string::npos) << option;
}

TEST(ServerConfig, MonitorCanRunIndependentlyAndPartitionWork) {
  EXPECT_EQ(parse({}).mode, server::RunMode::combined);
  EXPECT_EQ(parse({ "--mode", "api" }).mode, server::RunMode::api);
  const auto config = parse({ "--mode", "monitor", "--database-url", "dbname=tracker",
                              "--monitor-shard", "1/2", "--monitor-interval", "10" });
  EXPECT_EQ(config.mode, server::RunMode::monitor);
  EXPECT_EQ(config.shard_index, 1);
  EXPECT_EQ(config.shard_count, 2);
  EXPECT_EQ(config.monitor_interval, 10);
  EXPECT_THROW(parse({ "--mode", "monitor" }), std::invalid_argument);
  for (const char* shard : { "0", "1/", "/1", "-1/2", "0/0", "2/2", "0/1x" }) {
    EXPECT_THROW(parse({ "--monitor-shard", shard }), std::invalid_argument);
  }
}
