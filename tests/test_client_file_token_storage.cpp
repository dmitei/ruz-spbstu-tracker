#include <client/storage/file_token_storage.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace {

  namespace fs = std::filesystem;

  std::string read_file(const fs::path& path) {
    std::ifstream file(path);
    return std::string(std::istreambuf_iterator<char>(file),
        std::istreambuf_iterator<char>());
  }

  void write_file(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::trunc);
    file << content;
  }

  // Every test works in its own temporary directory, which is removed after the test.
  class FileTokenStorageTest : public testing::Test {
  protected:
    void SetUp() override {
      static std::atomic<int> counter{ 0 };
      const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
      dir_ = fs::temp_directory_path() / ("ruz-token-test-" + std::to_string(stamp) +
                                             "-" + std::to_string(counter++));
      path_ = dir_ / "nested" / "token"; // the "nested" directory does not exist yet
    }

    void TearDown() override {
      std::error_code ec;
      fs::remove_all(dir_, ec);
    }

    fs::path dir_;
    fs::path path_;
  };

}

TEST_F(FileTokenStorageTest, UsesGivenPath) {
  client::FileTokenStorage storage(path_);
  EXPECT_EQ(storage.get_path().string(), path_.string());
}

TEST_F(FileTokenStorageTest, EmptyPathFallsBackToDefault) {
  client::FileTokenStorage storage;
  EXPECT_EQ(storage.get_path().string(),
      client::FileTokenStorage::get_default_token_path().string());
}

TEST(FileTokenStorageDefaults, DefaultPathEndsWithAppFolderAndTokenFile) {
  const auto path = client::FileTokenStorage::get_default_token_path();
  EXPECT_EQ(path.filename().string(), "token");
  EXPECT_EQ(path.parent_path().filename().string(), "ruz-spbstu-tracker");
}

TEST_F(FileTokenStorageTest, LoadReturnsNulloptWhenFileDoesNotExist) {
  client::FileTokenStorage storage(path_);
  EXPECT_FALSE(storage.load_token().has_value());
  EXPECT_FALSE(storage.has_token());
}

TEST_F(FileTokenStorageTest, SaveThenLoadRoundTrips) {
  client::FileTokenStorage storage(path_);
  ASSERT_TRUE(storage.save_token("abc123"));

  auto token = storage.load_token();
  ASSERT_TRUE(token.has_value());
  EXPECT_EQ(*token, "abc123");
  EXPECT_TRUE(storage.has_token());
}

TEST_F(FileTokenStorageTest, SaveCreatesMissingDirectories) {
  ASSERT_FALSE(fs::exists(path_.parent_path()));
  client::FileTokenStorage storage(path_);
  ASSERT_TRUE(storage.save_token("abc123"));
  EXPECT_TRUE(fs::is_regular_file(path_));
}

TEST_F(FileTokenStorageTest, SaveTrimsWhitespaceAndEndsFileWithNewline) {
  client::FileTokenStorage storage(path_);
  ASSERT_TRUE(storage.save_token("  tok \n"));
  EXPECT_EQ(read_file(path_), "tok\n");
  EXPECT_EQ(storage.load_token().value_or(""), "tok");
}

TEST_F(FileTokenStorageTest, SaveRejectsEmptyAndBlankTokens) {
  client::FileTokenStorage storage(path_);
  EXPECT_FALSE(storage.save_token(""));
  EXPECT_FALSE(storage.save_token("   \n\t"));
  EXPECT_FALSE(fs::exists(path_));
}

TEST_F(FileTokenStorageTest, SaveOverwritesPreviousToken) {
  client::FileTokenStorage storage(path_);
  ASSERT_TRUE(storage.save_token("first-long-token"));
  ASSERT_TRUE(storage.save_token("second"));
  EXPECT_EQ(storage.load_token().value_or(""), "second");
  EXPECT_EQ(read_file(path_), "second\n");
}

TEST_F(FileTokenStorageTest, LoadTreatsEmptyFileAsNoToken) {
  write_file(path_, "");
  client::FileTokenStorage storage(path_);
  EXPECT_FALSE(storage.load_token().has_value());
  EXPECT_FALSE(storage.has_token());
}

TEST_F(FileTokenStorageTest, LoadTreatsWhitespaceOnlyFileAsNoToken) {
  write_file(path_, "  \n");
  client::FileTokenStorage storage(path_);
  EXPECT_FALSE(storage.load_token().has_value());
}

TEST_F(FileTokenStorageTest, LoadReadsOnlyFirstLineAndTrimsIt) {
  write_file(path_, "  first  \nsecond\n");
  client::FileTokenStorage storage(path_);
  EXPECT_EQ(storage.load_token().value_or(""), "first");
}

TEST_F(FileTokenStorageTest, ClearRemovesToken) {
  client::FileTokenStorage storage(path_);
  ASSERT_TRUE(storage.save_token("abc123"));

  EXPECT_TRUE(storage.clear_token());
  EXPECT_FALSE(storage.load_token().has_value());
  EXPECT_FALSE(storage.has_token());
}

TEST_F(FileTokenStorageTest, ClearReturnsFalseWhenThereIsNothingToRemove) {
  client::FileTokenStorage storage(path_);
  EXPECT_FALSE(storage.clear_token());
}

TEST_F(FileTokenStorageTest, DirectoryAtTokenPathIsNotAToken) {
  fs::create_directories(path_);
  client::FileTokenStorage storage(path_);
  EXPECT_FALSE(storage.load_token().has_value());
  EXPECT_FALSE(storage.has_token());
}
