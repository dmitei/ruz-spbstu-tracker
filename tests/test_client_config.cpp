#include <client/config/client_config.hpp>

#include <gtest/gtest.h>

#include <initializer_list>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {

  // Parses the arguments as if the program was started as `client <args...>`.
  client::ClientConfig parse(std::initializer_list<const char*> args) {
    std::vector<const char*> argv{ "client" };
    argv.insert(argv.end(), args.begin(), args.end());
    return client::ClientConfig::parse(static_cast<int>(argv.size()), argv.data());
  }

}

TEST(ClientConfig, HasDefaultsWithoutArguments) {
  auto config = parse({});
  EXPECT_EQ(config.host, "127.0.0.1");
  EXPECT_EQ(config.port, 8080);
  EXPECT_EQ(config.username, "student");
  EXPECT_FALSE(config.show_help);
}

TEST(ClientConfig, ParsesLongOptions) {
  auto config =
      parse({ "--host", "example.org", "--port", "9090", "--username", "kate" });
  EXPECT_EQ(config.host, "example.org");
  EXPECT_EQ(config.port, 9090);
  EXPECT_EQ(config.username, "kate");
}

TEST(ClientConfig, ParsesShortOptions) {
  auto config = parse({ "-h", "10.0.0.5", "-p", "1234", "-u", "ivan" });
  EXPECT_EQ(config.host, "10.0.0.5");
  EXPECT_EQ(config.port, 1234);
  EXPECT_EQ(config.username, "ivan");
}

TEST(ClientConfig, KeepsDefaultsForOptionsThatAreNotGiven) {
  auto config = parse({ "--port", "9000" });
  EXPECT_EQ(config.host, "127.0.0.1");
  EXPECT_EQ(config.port, 9000);
  EXPECT_EQ(config.username, "student");
}

TEST(ClientConfig, HelpFlagSetsShowHelp) {
  EXPECT_TRUE(parse({ "--help" }).show_help);
}

TEST(ClientConfig, HelpFlagStopsParsingEarly) {
  // Arguments after --help are not parsed, so errors in them do not matter.
  EXPECT_TRUE(parse({ "--help", "--unknown" }).show_help);
}

TEST(ClientConfig, ShortHIsHostNotHelp) {
  auto config = parse({ "-h", "localhost" });
  EXPECT_FALSE(config.show_help);
  EXPECT_EQ(config.host, "localhost");
}

TEST(ClientConfig, AcceptsPortBoundaries) {
  EXPECT_EQ(parse({ "--port", "1" }).port, 1);
  EXPECT_EQ(parse({ "--port", "65535" }).port, 65535);
}

TEST(ClientConfig, RejectsInvalidPorts) {
  for (const char* port : { "0", "65536", "-1", "abc", "80x", "", "8 0" }) {
    EXPECT_THROW(parse({ "--port", port }), std::invalid_argument) << "port: " << port;
  }
}

TEST(ClientConfig, RejectsOptionWithoutValue) {
  EXPECT_THROW(parse({ "--host" }), std::invalid_argument);
  EXPECT_THROW(parse({ "--port" }), std::invalid_argument);
  EXPECT_THROW(parse({ "--username" }), std::invalid_argument);
  EXPECT_THROW(parse({ "-u" }), std::invalid_argument);
}

TEST(ClientConfig, RejectsEmptyUsername) {
  EXPECT_THROW(parse({ "--username", "" }), std::invalid_argument);
}

TEST(ClientConfig, RejectsUnknownArgument) {
  EXPECT_THROW(parse({ "--bogus" }), std::invalid_argument);
  EXPECT_THROW(parse({ "positional" }), std::invalid_argument);
}

TEST(ClientConfig, HelpTextMentionsAllOptions) {
  std::ostringstream out;
  client::ClientConfig::print_help(out);
  const std::string text = out.str();

  EXPECT_NE(text.find("Usage"), std::string::npos);
  EXPECT_NE(text.find("--host"), std::string::npos);
  EXPECT_NE(text.find("--port"), std::string::npos);
  EXPECT_NE(text.find("--username"), std::string::npos);
  EXPECT_NE(text.find("--help"), std::string::npos);
}
