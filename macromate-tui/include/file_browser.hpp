#pragma once

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "ui_layout.hpp"

namespace macromate::tui {

struct FileEntry {
    std::filesystem::path path;
    std::string label;
    bool directory;
    bool parent = false;
};

/// A file picker keeps real paths separate from their display labels.
/// In particular, a file named "[name]" is not treated as a directory.
class FileBrowser {
public:
    explicit FileBrowser(std::filesystem::path start) : directory(std::move(start)) {
        refresh();
    }

    std::filesystem::path directory;
    std::vector<FileEntry> entries;
    std::vector<std::string> labels;
    std::string error;
    int index = 0;

    void refresh() {
        namespace fs = std::filesystem;
        entries.clear();
        labels.clear();
        error.clear();
        index = 0;
        if (directory.has_parent_path() && directory != directory.root_path()) {
            entries.push_back({directory.parent_path(), ".. [Up]", true, true});
        }
        try {
            for (const auto& entry : fs::directory_iterator(directory)) {
                const auto name = single_line(entry.path().filename().string());
                std::error_code ec;
                const bool is_dir = entry.is_directory(ec);
                if (ec) continue;
                entries.push_back({entry.path(), is_dir ? "[" + name + "]" : name, is_dir});
            }
        } catch (const std::exception& e) {
            error = std::string("Access error: ") + e.what();
        }
        std::sort(entries.begin(), entries.end(), [](const FileEntry& a, const FileEntry& b) {
            if (a.parent != b.parent) return a.parent;
            if (a.directory != b.directory) return a.directory;
            return a.label < b.label;
        });
        for (const auto& entry : entries) labels.push_back(entry.label);
    }

    /// Enter a directory or return the exact path of an existing file.
    std::optional<std::filesystem::path> activate() {
        if (index < 0 || static_cast<std::size_t>(index) >= entries.size()) return std::nullopt;
        const auto entry = entries[index];
        if (entry.directory) {
            directory = entry.path;
            refresh();
            return std::nullopt;
        }
        return entry.path;
    }

    [[nodiscard]] std::optional<std::filesystem::path> new_path(const std::string& name) const {
        if (name.empty()) return std::nullopt;
        return directory / name;
    }
};

} // namespace macromate::tui
