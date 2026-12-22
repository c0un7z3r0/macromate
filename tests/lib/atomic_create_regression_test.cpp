#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "atomic_config_file.hpp"

namespace {
namespace fs = std::filesystem;

struct TempDirectory {
    fs::path path = fs::temp_directory_path() /
        ("macromate-create-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    TempDirectory() { fs::create_directory(path); }
    ~TempDirectory() { std::error_code ec; fs::remove_all(path, ec); }
};

std::string read_text(const fs::path& path) {
    std::ifstream stream(path);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}
}

TEST(AtomicCreate, CreatesNewFileAndRemovesTemporary) {
    TempDirectory dir;
    const auto file = dir.path / "new.toml";
    atomic_config_write(file, [](const std::string& path) {
        std::ofstream(path) << "new";
    }, ConfigWritePolicy::CreateNew);
    EXPECT_EQ(read_text(file), "new");
    EXPECT_EQ(std::distance(fs::directory_iterator(dir.path), fs::directory_iterator()), 1);
}

TEST(AtomicCreate, RejectsExistingFileWithoutCallingWriter) {
    TempDirectory dir;
    const auto file = dir.path / "existing.toml";
    std::ofstream(file) << "old";
    bool called = false;
    EXPECT_THROW(atomic_config_write(file, [&](const std::string&) {
        called = true;
    }, ConfigWritePolicy::CreateNew), std::runtime_error);
    EXPECT_FALSE(called);
    EXPECT_EQ(read_text(file), "old");
}

TEST(AtomicCreate, NeverReplacesFileCreatedDuringSerialization) {
    TempDirectory dir;
    const auto file = dir.path / "race.toml";
    EXPECT_THROW(atomic_config_write(file, [&](const std::string& path) {
        std::ofstream(path) << "new";
        std::ofstream(file) << "external";
    }, ConfigWritePolicy::CreateNew), std::system_error);
    EXPECT_EQ(read_text(file), "external");
    EXPECT_EQ(std::distance(fs::directory_iterator(dir.path), fs::directory_iterator()), 1);
}
