#include "ui_views.hpp"
#include "logger.hpp"
#include "log_view_state.hpp"
#include "colors.hpp"

#include <algorithm>
#include <memory>

namespace macromate::tui {
namespace {

/// The scroll target owns its mouse rectangle; scrolling over the header or
/// footer never changes the log cursor.
class LogList final : public ftxui::ComponentBase {
public:
    LogList(UiState& state, const LogHistory& history, std::shared_ptr<LogViewState> view)
        : state_(state), history_(history), view_(std::move(view)) {}

    bool Focusable() const override { return true; }

    ftxui::Element OnRender() override {
        using namespace ftxui;
        view_->refresh(history_);
        Elements lines;
        const auto& entries = view_->entries();
        for (std::size_t i = 0; i < entries.size(); ++i) {
            // Wrap messages instead of clipping the useful part after the
            // timestamp/source prefix. The complete raw dump remains in the log file.
            auto line = paragraph(single_line(entries[i].text)) | get_ftxui_log_color(entries[i].level);
            if (static_cast<int>(i) == view_->cursor()) {
                line = line | focus;
                if (Focused() && !view_->following()) line = line | inverted;
            }
            lines.push_back(std::move(line));
        }
        if (lines.empty()) lines.push_back(text("No log entries match the filter.") | dim);
        const int viewport_height = std::max(1, state_.layout.body_height() - 2);
        return vbox(std::move(lines)) | vscroll_indicator | yframe
            | size(HEIGHT, EQUAL, viewport_height) | reflect(box_);
    }

    bool OnEvent(ftxui::Event event) override {
        using namespace ftxui;
        view_->refresh(history_);
        if (event.is_mouse()) {
            const auto mouse = event.mouse();
            if (!box_.Contain(mouse.x, mouse.y)) return false;
            if (mouse.button == Mouse::WheelUp || mouse.button == Mouse::WheelDown) {
                TakeFocus();
                view_->move(mouse.button == Mouse::WheelUp ? -1 : 1);
                return true;
            }
            if (mouse.button == Mouse::Left && mouse.motion == Mouse::Pressed) {
                auto capture = CaptureMouse(event);
                if (!capture) return false;
                TakeFocus();
                return true;
            }
            return false;
        }
        if (!Focused()) return false;
        if (event == Event::ArrowUp) view_->move(-1);
        else if (event == Event::ArrowDown) view_->move(1);
        else if (event == Event::PageUp) view_->move(-std::max(1, state_.layout.body_height() - 2));
        else if (event == Event::PageDown) view_->move(std::max(1, state_.layout.body_height() - 2));
        else if (event == Event::Home) view_->home();
        else if (event == Event::End) view_->end();
        else return false;
        return true;
    }

private:
    UiState& state_;
    const LogHistory& history_;
    std::shared_ptr<LogViewState> view_;
    ftxui::Box box_{};
};

} // namespace

View log_view(UiController& controller, const LogHistory& history) {
    using namespace ftxui;
    auto model = std::make_shared<LogViewState>();
    auto filter_button = [model](std::string label, LogFilter filter) {
        return action_button(label, [model, filter, label] {
            if (model->set_filter(filter)) LOG_D("Log filter changed to: {}", label);
        }, [] { return true; }, [model, filter] { return model->filter() == filter; });
    };
    Components filters;
    if (const auto detailed = detailed_log_filter(controller.state.log_verbosity)) {
        filters.push_back(filter_button(std::string(log_filter_label(*detailed)), *detailed));
    }
    filters.push_back(filter_button("Info+", LogFilter::Info));
    auto warning = action_button([&controller] {
        return controller.state.layout.compact ? std::string("Warn+") : std::string("Warning+");
    }, [model] {
        if (model->set_filter(LogFilter::Warning)) LOG_D("Log filter changed to: Warning+");
    }, [] { return true; }, [model] { return model->filter() == LogFilter::Warning; });
    filters.push_back(warning);
    auto follow = action_button([model, &controller] {
        // At the minimum terminal width the longer Debug+/Trace+ filters
        // still fit beside Follow by omitting the space after the colon.
        if (controller.state.layout.compact) {
            return model->following() ? std::string("Follow:On") : std::string("Follow:Off");
        }
        return model->following() ? std::string("Follow: On") : std::string("Follow: Off");
    }, [model] { model->toggle_follow(); });
    auto list = std::make_shared<LogList>(controller.state, history, model);
    Components focus_order = filters;
    focus_order.push_back(follow);
    auto controls = Container::Horizontal(focus_order);
    auto container = Container::Vertical({controls, list});
    auto component = Renderer(container, [&, filters, follow, list] {
        Elements header;
        if (!controller.state.layout.compact) header.push_back(text("Filter: ") | bold);
        for (const auto& filter : filters) header.push_back(filter->Render());
        header.push_back(filler());
        header.push_back(follow->Render());
        return vbox({hbox(std::move(header)), separator(), list->Render()});
    });
    focus_order.push_back(list);
    return {component, std::move(focus_order), {}, list};
}

} // namespace macromate::tui
