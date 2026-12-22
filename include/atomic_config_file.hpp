#pragma once

#include <cerrno>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include <fcntl.h>
#include <unistd.h>
#include <cstdlib>

// Same-directory temporary file, exclusive creation and atomic rename on
// POSIX (the current hidapi-hidraw build target). The old file is untouched
// if serialization, flushing or rename fails.
template<class Writer>
void atomic_config_write(const std::filesystem::path& destination, Writer&& writer) {
    namespace fs = std::filesystem;
    if (destination.empty() || destination.filename().empty()) {
        throw std::runtime_error("Не указан файл конфигурации.");
    }

    std::error_code ec;
    const auto previous = fs::symlink_status(destination, ec);
    if (ec && ec != std::errc::no_such_file_or_directory) {
        throw fs::filesystem_error("Не удалось проверить файл конфигурации", destination, ec);
    }
    const bool replacing = fs::exists(previous);
    if (replacing && !fs::is_regular_file(previous)) {
        throw std::runtime_error("Файл конфигурации должен быть обычным файлом: " + destination.string());
    }

    const auto parent = destination.has_parent_path() ? destination.parent_path() : fs::path(".");
    const auto pattern = (parent / ".macromate-XXXXXX").string();
    std::vector<char> name(pattern.begin(), pattern.end());
    name.push_back('\0');
    const int fd = ::mkstemp(name.data());
    if (fd < 0) throw std::system_error(errno, std::generic_category(), "Создание временного файла");
    // All following exceptions remove the temporary file. The secure mode
    // of mkstemp (0600) is retained for new configurations.
    struct Temporary {
        const char* name;
        int fd;
        bool committed = false;
        ~Temporary() {
            if (fd >= 0) ::close(fd);
            if (!committed) ::unlink(name);
        }
    } temporary{name.data(), fd};

    const fs::path temp_path(name.data());
    writer(temp_path.string());  // writer must close its stream before returning

    if (replacing) {
        // Preserve only normal access bits, not setuid/setgid/sticky bits.
        fs::permissions(temp_path, previous.permissions() & fs::perms::all);
    }
    int sync_result;
    do { sync_result = ::fsync(fd); } while (sync_result < 0 && errno == EINTR);
    if (sync_result < 0) throw std::system_error(errno, std::generic_category(), "Синхронизация файла конфигурации");
    temporary.fd = -1;
    if (::close(fd) < 0) throw std::system_error(errno, std::generic_category(), "Закрытие файла конфигурации");
    fs::rename(temp_path, destination); // atomic replacement on the same filesystem
    temporary.committed = true;
}
