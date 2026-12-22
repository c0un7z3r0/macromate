#include "ui_views.hpp"

namespace macromate::tui {

/// A modal confirmation page with an explicit, initially focused Cancel action.
View confirmation_view(UiController& controller) {
    using namespace ftxui;
    const auto enabled = [&] {
        return !controller.busy() && controller.state.confirmation.has_value() &&
            controller.state.navigation.page() == Page::Confirmation;
    };
    auto cancel = action_button("Cancel", [&] { controller.cancel_confirmation(); }, enabled);
    auto confirm = action_button([&] {
        const auto& pending = controller.state.confirmation;
        return pending ? pending->action : std::string("Confirm");
    }, [&] { controller.confirm(); }, enabled);
    auto actions = Container::Horizontal({cancel, confirm});
    auto component = Renderer(actions, [&, cancel, confirm] {
        const auto& state = controller.state;
        if (!state.confirmation) return text("");
        const auto& info = *state.confirmation;
        const int width = state.layout.body_width();
        Elements rows{
            text(fit_end(info.title, width)) | bold | color(Color::Yellow) | hcenter,
            separator(),
            text("Device: " + fit_end(info.device, width - 8)),
            text("HID: " + fit_path(info.hid_path, width - 5)),
        };
        if (!info.path.empty()) {
            rows.push_back(text("File: " + fit_path(info.path, width - 6)));
        }
        rows.push_back(paragraph(single_line(info.detail)));
        rows.push_back(filler());
        rows.push_back(hbox({cancel->Render(), text("  "), confirm->Render()}) | hcenter);
        rows.push_back(text("Esc: cancel") | dim | hcenter);
        return vbox(std::move(rows));
    });
    return {component, {cancel, confirm}, {}, cancel};
}

} // namespace macromate::tui
