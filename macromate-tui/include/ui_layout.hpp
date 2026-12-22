#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

namespace macromate::tui {

enum class Page { Configuration, Led, Logs, Devices, File, Confirmation };

constexpr bool is_picker(Page page) noexcept {
    return page == Page::Devices || page == Page::File;
}

constexpr bool is_modal(Page page) noexcept {
    return is_picker(page) || page == Page::Confirmation;
}

/// Navigation retains the active workspace tab while a picker or confirmation is open.
struct Navigation {
    int index = static_cast<int>(Page::Configuration); // FTXUI Container::Tab selector.
    Page workspace = Page::Configuration;

    [[nodiscard]] Page page() const noexcept { return static_cast<Page>(index); }

    void select_tab(Page tab) noexcept {
        if (is_modal(tab) || is_modal(page())) return;
        workspace = tab;
        index = static_cast<int>(tab);
    }

    void open_picker(Page picker) noexcept {
        if (is_picker(picker) && !is_modal(page())) index = static_cast<int>(picker);
    }

    void close_picker() noexcept {
        if (is_picker(page())) index = static_cast<int>(workspace);
    }

    void open_confirmation() noexcept {
        if (!is_modal(page())) index = static_cast<int>(Page::Confirmation);
    }

    void close_confirmation() noexcept {
        if (page() == Page::Confirmation) index = static_cast<int>(workspace);
    }
};

struct TerminalSize {
    int columns;
    int rows;
};

/// The frame consumes ten lines: border, title, two context rows, navigation,
/// three separators and the status row. Content may use every remaining line.
struct Layout {
    static constexpr int min_width = 44;
    static constexpr int min_height = 21;
    static constexpr int frame_rows = 10;

    int width;
    int height;
    bool compact;
    bool roomy;
    bool too_small;

    [[nodiscard]] int body_width() const noexcept { return std::max(0, width - 2); }
    [[nodiscard]] int body_height() const noexcept { return std::max(0, height - frame_rows); }
};

/// In ordinary terminal-output mode, short pages stay compact. Scrollable
/// pages use available rows, while fullscreen uses the entire terminal.
constexpr Layout layout_for(TerminalSize terminal, bool fullscreen, Page page) noexcept {
    const auto columns = std::max(1, terminal.columns);
    const auto rows = std::max(1, terminal.rows);
    const bool tall_page = is_picker(page) || page == Page::Logs;
    const auto width = fullscreen ? columns : std::min(columns, 112);
    const auto height = fullscreen || tall_page ? rows : std::min(rows, 24);
    return {width, height, width < 65, width > 100,
            width < Layout::min_width || height < Layout::min_height};
}

/// Replace control characters in single-line terminal labels. Keep UTF-8 bytes
/// intact; visible paths and log statements must not inject new lines.
inline std::string single_line(std::string_view value) {
    std::string result(value);
    for (auto& ch : result) {
        const auto byte = static_cast<unsigned char>(ch);
        if (byte < 0x20 || byte == 0x7f) ch = ' ';
    }
    return result;
}

inline bool utf8_continuation(char ch) noexcept {
    return (static_cast<unsigned char>(ch) & 0xc0) == 0x80;
}

/// Conservatively fit a UTF-8 label without cutting a multibyte character.
/// Using a byte budget may leave extra space for non-ASCII text, but cannot
/// overrun the terminal width for ordinary Unicode path labels.
inline std::string fit_end(std::string_view value, int width) {
    if (width <= 0) return {};
    auto clean = single_line(value);
    const auto budget = static_cast<std::size_t>(width);
    if (clean.size() <= budget) return clean;
    if (budget <= 3) return std::string(budget, '.');
    auto end = budget - 3;
    while (end > 0 && utf8_continuation(clean[end])) --end;
    return clean.substr(0, end) + "...";
}

/// Retain the filename (the end of a path), even in a narrow terminal.
inline std::string fit_path(std::string_view value, int width) {
    if (width <= 0) return {};
    auto clean = single_line(value);
    const auto budget = static_cast<std::size_t>(width);
    if (clean.size() <= budget) return clean;
    if (budget <= 3) return std::string(budget, '.');
    auto begin = clean.size() - (budget - 3);
    while (begin < clean.size() && utf8_continuation(clean[begin])) ++begin;
    return "..." + clean.substr(begin);
}

} // namespace macromate::tui
