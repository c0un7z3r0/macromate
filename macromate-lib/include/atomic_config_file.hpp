#pragma once

#include "config_write_policy.hpp"

#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include <fcntl.h>
#include <unistd.h>
#include <cstdlib>

/// Same-directory temporary file, exclusive creation and atomic rename on
/// POSIX (the current hidapi-hidraw build target). The old file is untouched
/// if serialization, flushing or rename fails.
template<class Writer>
void atomic_config_write(const std::filesystem::path& destination, Writer&& writer,
                         ConfigWritePolicy policy = ConfigWritePolicy::ReplaceExisting) {
    namespace fs = std::filesystem;
    if (destination.empty() || destination.filename().empty()) {
        throw std::runtime_error("No configuration file specified.");
    }

    std::error_code ec;
    const auto previous = fs::symlink_status(destination, ec);
    if (ec && ec != std::errc::no_such_file_or_directory) {
        throw fs::filesystem_error("Failed to inspect configuration file", destination, ec);
    }
    const bool replacing = fs::exists(previous);
    if (replacing && !fs::is_regular_file(previous)) {
        throw std::runtime_error("Configuration destination must be a regular file: " + destination.string());
    }

    if (replacing && policy == ConfigWritePolicy::CreateNew) {
        throw std::runtime_error("Configuration file already exists: " + destination.string());
    }

    const auto parent = destination.has_parent_path() ? destination.parent_path() : fs::path(".");
    const auto pattern = (parent / ".macromate-XXXXXX").string();
    std::vector<char> name(pattern.begin(), pattern.end());
    name.push_back('\0');
    const int fd = ::mkstemp(name.data());
    if (fd < 0) throw std::system_error(errno, std::generic_category(), "Creating temporary file");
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
    if (sync_result < 0) throw std::system_error(errno, std::generic_category(), "Synchronizing configuration file");
    temporary.fd = -1;
    if (::close(fd) < 0) throw std::system_error(errno, std::generic_category(), "Closing configuration file");
    if (policy == ConfigWritePolicy::CreateNew) {
        // On Linux, commit atomically without overwriting even a destination
        // created while the device was being read or the file serialized.
        if (::renameat2(AT_FDCWD, temp_path.c_str(), AT_FDCWD, destination.c_str(),
                        RENAME_NOREPLACE) < 0) {
            throw std::system_error(errno, std::generic_category(),
                "Committing new configuration file without replacement");
        }
    } else {
        fs::rename(temp_path, destination);
    }
    temporary.committed = true;
}
