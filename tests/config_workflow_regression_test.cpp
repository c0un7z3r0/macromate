#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>

#include "atomic_config_file.hpp"
#include "background_operation.hpp"
#include "device_config_values_parser.hpp"
#include "device_proto_884x.hpp"
#include "device_proto_8890.hpp"
#include "devices.hpp"
#include "shared_functions.hpp"

namespace {
DeviceConfig two_buttons() {
    DeviceConfig config{};
    config.device_type = {2, 0};
    config.num_layers = 1;
    config.layers.resize(1);
    config.layers[0].buttons.values = {"A", ""};
    return config;
}

struct TempDirectory {
    std::filesystem::path path;
    TempDirectory() {
        auto pattern = (std::filesystem::temp_directory_path() / "macromate-test-XXXXXX").string();
        if (!::mkdtemp(pattern.data())) throw std::runtime_error("mkdtemp failed");
        path = pattern;
    }
    ~TempDirectory() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};
std::string read_text(const std::filesystem::path& path) {
    std::ifstream input(path);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
void write_text(const std::filesystem::path& path, const std::string& value) {
    std::ofstream output(path);
    output.exceptions(std::ios::badbit | std::ios::failbit);
    output << value;
    output.close();
}
} // namespace

TEST(ConfigValidation, RejectsInvalidDeclaredShape) {
    auto& parser = DeviceConfigValuesParser::instance();
    auto config = two_buttons();
    config.device_type.num_keys = -1;
    EXPECT_THROW(parser.parse_config(config), std::runtime_error);
    config = two_buttons();
    config.device_type.num_keys = 3;
    EXPECT_THROW(parser.parse_config(config), std::runtime_error);
    config = two_buttons();
    config.device_type.num_encoders = 1;
    EXPECT_THROW(parser.parse_config(config), std::runtime_error);
    config = two_buttons();
    config.num_layers = 2;
    EXPECT_THROW(parser.parse_config(config), std::runtime_error);
    config = two_buttons();
    config.num_layers = 4;
    config.layers.resize(4, config.layers.front());
    EXPECT_THROW(parser.parse_config(config), std::runtime_error);
    config = two_buttons();
    config.num_layers = 2;
    config.layers.emplace_back();
    EXPECT_THROW(parser.parse_config(config), std::runtime_error);
    EXPECT_THROW(parser.parse_config(DeviceConfig{}), std::runtime_error);
}

TEST(ConfigValidation, SupportsEncoderOnlyAndExplicitEmptySlots) {
    DeviceConfig config{};
    config.device_type = {0, 1};
    config.num_layers = 1;
    config.layers.resize(1);
    config.layers[0].knobs.push_back({"", "A", ""});
    const auto parsed = DeviceConfigValuesParser::instance().parse_config(config);
    ASSERT_EQ(parsed.size(), 1);
    ASSERT_EQ(parsed[0].size(), 1);
    EXPECT_EQ(parsed[0][0].key_id, 2);
}

TEST(ClearBinding, ExplicitClearProducesPacketsWhileEmptyIsSkipped) {
    auto config = two_buttons();
    config.layers[0].buttons.values = {"", std::string(clear_binding_token)};
    auto result = DeviceConfigValuesParser::instance().parse_config(config);
    ASSERT_EQ(result.size(), 1);
    ASSERT_EQ(result[0].size(), 1);
    auto& binding = result[0][0];
    EXPECT_EQ(binding.key_id, 2);
    ASSERT_EQ(binding.keys.size(), 1);
    EXPECT_EQ(binding.keys.front().modifier, 0);
    EXPECT_EQ(binding.keys.front().keyboard, 0);

    const auto packets8840 = Protocol_8840::make_key_bind_packet(binding, 1);
    ASSERT_EQ(packets8840.size(), 1);
    const auto& packet = packets8840.front();
    EXPECT_EQ(packet[2], 2);
    EXPECT_EQ(packet[4], 1);
    EXPECT_EQ(packet[10], 1);
    EXPECT_EQ(packet[11], 0);
    EXPECT_EQ(packet[12], 0);
    const auto packets8842 = Protocol_8842::make_key_bind_packet(binding, 1);
    EXPECT_EQ(packets8842, packets8840);

    const auto packets8890 = Protocol_8890::make_key_bind_packet(binding, 1);
    ASSERT_EQ(packets8890.size(), 2);
    for (size_t i = 0; i < packets8890.size(); ++i) {
        EXPECT_EQ(packets8890[i][1], 2);
        EXPECT_EQ(packets8890[i][2], 0x11);
        EXPECT_EQ(packets8890[i][3], 1);
        EXPECT_EQ(packets8890[i][4], i);
        EXPECT_EQ(packets8890[i][5], 0);
        EXPECT_EQ(packets8890[i][6], 0);
    }
}

TEST(ConfigGrammar, RejectsMalformedAndAmbiguousActions) {
    auto config = two_buttons();
    auto& parser = DeviceConfigValuesParser::instance();
    for (const auto* bad : {"click(Left++Right)", "click(+Left)", "click(Left+)",
                           "click(Left+Left)", "Ctrl-Ctrl-A", "move(0,0)", "wheel(0)",
                           "drag(Left,0,0)", "move((1),2)", "move(1,2))",
                           "A--B", "{delay(1)}{clear}", "{clear},A"}) {
        config.layers[0].buttons.values[0] = bad;
        EXPECT_THROW(parser.parse_config(config), std::runtime_error);
    }
    config.layers[0].buttons.values[0] = std::string(4097, 'A');
    EXPECT_THROW(parser.parse_config(config), std::runtime_error);
}

TEST(ConfigGrammar, PreservesValidChordsAndNegativeCoordinates) {
    auto config = two_buttons();
    config.layers[0].buttons.values[0] = "Ctrl-drag(Left+Right,-128,127)";
    auto result = DeviceConfigValuesParser::instance().parse_config(config);
    ASSERT_EQ(result[0].size(), 1);
    const auto key = result[0][0].keys.front();
    EXPECT_EQ(key.type, KeyConfigSubObjectType::DRAG);
    EXPECT_EQ(key.modifier, 1);
    EXPECT_EQ(key.click_codes, 3);
    EXPECT_EQ(key.num1, -128);
    EXPECT_EQ(key.num2, 127);
}

TEST(ConfigDiagnostics, IncludesLayerAndKeyInParseError) {
    auto config = two_buttons();
    config.layers[0].buttons.values[1] = "bad-not-a-key";
    const auto result = run_device_operation("Ошибка записи", "OK", [&] {
        DeviceConfigValuesParser::instance().parse_config(config);
    });
    EXPECT_FALSE(result.ok);
    EXPECT_NE(result.exit_code(), 0);
    EXPECT_NE(result.message.find("Слой 1"), std::string::npos);
    EXPECT_NE(result.message.find("Клавиша 2"), std::string::npos);
    EXPECT_EQ(run_device_operation("Ошибка", "OK", [] {}).exit_code(), 0);
}

TEST(ConfigDiagnostics, RejectsMalformedLayerNumbers) {
    EXPECT_EQ(parse_layer_number("1"), 1);
    EXPECT_EQ(parse_layer_number("3"), 3);
    for (const auto* bad : {"", "0", "4", "-1", "1x", " 1", "1 ", "9999999999999"}) {
        EXPECT_THROW(parse_layer_number(bad), std::runtime_error);
    }
}

TEST(AtomicConfig, WriterFailurePreservesOldFileAndRemovesTemporary) {
    TempDirectory dir;
    const auto file = dir.path / "config.json";
    write_text(file, "previous");
    EXPECT_THROW(atomic_config_write(file, [&](const std::string& temp) {
        EXPECT_EQ(std::filesystem::path(temp).parent_path(), dir.path);
        EXPECT_EQ(read_text(file), "previous");
        write_text(temp, "partial");
        throw std::runtime_error("simulated codec failure");
    }), std::runtime_error);
    EXPECT_EQ(read_text(file), "previous");
    EXPECT_EQ(std::distance(std::filesystem::directory_iterator(dir.path),
                            std::filesystem::directory_iterator()), 1);
}

TEST(AtomicConfig, ReplacesOldFileAndPreservesOrdinaryPermissions) {
    TempDirectory dir;
    const auto file = dir.path / "config.json";
    write_text(file, "old");
    std::filesystem::permissions(file, std::filesystem::perms::owner_read |
                                      std::filesystem::perms::owner_write);
    atomic_config_write(file, [&](const std::string& temp) { write_text(temp, "new"); });
    EXPECT_EQ(read_text(file), "new");
    EXPECT_EQ(std::filesystem::status(file).permissions(),
        std::filesystem::perms::owner_read | std::filesystem::perms::owner_write);
    EXPECT_EQ(std::distance(std::filesystem::directory_iterator(dir.path),
                            std::filesystem::directory_iterator()), 1);
}

TEST(AtomicConfig, RejectsSymlinkAndDirectory) {
    TempDirectory dir;
    const auto file = dir.path / "config.json";
    write_text(file, "old");
    const auto link = dir.path / "linked.json";
    std::filesystem::create_symlink(file, link);
    auto writer = [](const std::string&) { throw std::logic_error("must not write"); };
    EXPECT_THROW(atomic_config_write(link, writer), std::runtime_error);
    EXPECT_THROW(atomic_config_write(dir.path, writer), std::runtime_error);
    EXPECT_TRUE(std::filesystem::is_symlink(link));
    EXPECT_EQ(read_text(file), "old");
}

TEST(BackgroundOperation, ReportsProgressAndRejectsConcurrentJob) {
    BackgroundOperation<int> job;
    std::promise<void> release;
    auto gate = release.get_future().share();
    std::promise<void> started;
    auto began = started.get_future();
    auto notify = [] {};
    const auto accepted = job.start([&](const ProgressCallback& report) {
        report_progress(report, "test", 2, 5);
        started.set_value();
        gate.wait();
        return 42;
    }, notify);
    began.wait();
    const auto progress = job.progress();
    const auto duplicate = job.start([](const ProgressCallback&) { return 0; }, notify);
    const auto premature = job.take_ready();
    release.set_value();
    EXPECT_TRUE(accepted);
    EXPECT_TRUE(job.running());
    EXPECT_FALSE(duplicate);
    EXPECT_FALSE(premature);
    EXPECT_EQ(progress.completed, 2);
    EXPECT_EQ(progress.total, 5);
    std::optional<int> result;
    for (int i = 0; i < 1000 && !result; ++i) {
        result = job.take_ready();
        if (!result) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(*result, 42);
    EXPECT_FALSE(job.running());
}
