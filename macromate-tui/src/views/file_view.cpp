#include "ui_views.hpp"
#include "file_browser.hpp"

#include <filesystem>
#include <memory>
#include <system_error>

namespace macromate::tui {

View file_view(UiController& controller) {
    using namespace ftxui;
    namespace fs = std::filesystem;

    // Shared local data keeps callback captures valid after factory return.
    struct Local {
        explicit Local(fs::path path) : browser(std::move(path)) {}
        FileBrowser browser;
        std::string new_name;
        std::vector<std::string> display_labels;
    };
    std::error_code ec;
    auto directory = fs::current_path(ec);
    auto local = std::make_shared<Local>(ec ? fs::path(".") : directory);
    auto& state = controller.state;
    auto activate = [local, &controller] {
        if (auto file = local->browser.activate()) controller.select_file(file->string());
    };
    MenuOption menu_options;
    menu_options.on_enter = activate;
    auto menu = Menu(&local->display_labels, &local->browser.index, menu_options);

    auto select_new = [local, &controller] {
        if (auto path = local->browser.new_path(local->new_name)) controller.select_file(path->string());
    };
    InputOption input_options;
    input_options.on_enter = select_new;
    auto input = Input(&local->new_name, "File name", input_options);
    auto select = action_button("Select", [local, activate, select_new] {
        if (!local->new_name.empty()) select_new();
        else activate();
    }, [local] {
        return !local->new_name.empty() || (local->browser.index >= 0 &&
            static_cast<std::size_t>(local->browser.index) < local->browser.entries.size());
    });
    auto back = action_button("Back", [&] { controller.cancel_picker(); });

    auto controls = Container::Horizontal({input, select, back});
    auto container = Container::Vertical({menu, controls});
    auto refresh_labels = [&, local] {
        local->display_labels.clear();
        for (const auto& label : local->browser.labels) {
            local->display_labels.push_back(fit_path(label, state.layout.body_width() - 3));
        }
    };
    auto component = Renderer(container, [&, local, menu, input, select, back, refresh_labels] {
        refresh_labels();
        const auto& browser = local->browser;
        const bool error = !browser.error.empty();
        const int list_height = std::max(1, state.layout.body_height() - (error ? 5 : 4));
        auto list = browser.labels.empty() ? text("Directory is empty.") | dim
            : menu->Render() | vscroll_indicator | yframe;
        Elements rows{
            text("Select configuration file") | bold | color(Color::Cyan),
            text("Path: " + fit_path(browser.directory.string(), state.layout.body_width() - 6)) | dim,
            separator(),
        };
        if (error) rows.push_back(text(fit_end(browser.error, state.layout.body_width())) | color(Color::Red));
        rows.push_back(list | size(HEIGHT, EQUAL, list_height));
        rows.push_back(hbox({
            text("File: "),
            input->Render() | flex,
            text(" "),
            select->Render(),
            text(" "),
            back->Render(),
        }));
        return vbox(std::move(rows));
    });
    return {component, {menu, input, select, back}, [local, refresh_labels] {
        local->browser.refresh();
        local->new_name.clear();
        refresh_labels();
    }};
}

} // namespace macromate::tui
