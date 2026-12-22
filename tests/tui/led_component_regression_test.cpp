#include <gtest/gtest.h>
#include <ftxui/component/component.hpp>
#include <ftxui/screen/screen.hpp>

#include "led_settings_component.hpp"

TEST(LedComponentRegression, DisabledEntryStaysVisibleButCannotBeActivated) {
    using namespace ftxui;
    bool enabled = false;
    bool selected = false;
    auto entry = std::make_shared<LedRadioEntry>(
        "Purple", [&] { return enabled; }, [&] { return selected; },
        [&] { selected = true; });
    EXPECT_FALSE(entry->Focusable());
    EXPECT_FALSE(entry->OnEvent(Event::Return));
    EXPECT_FALSE(entry->OnEvent(Event::Character(' ')));
    EXPECT_FALSE(selected);

    auto screen = Screen::Create(Dimension::Fixed(20), Dimension::Fixed(1));
    Render(screen, entry->Render());
    EXPECT_NE(screen.ToString().find("Purple"), std::string::npos);

    enabled = true;
    EXPECT_TRUE(entry->Focusable());
    EXPECT_TRUE(entry->OnEvent(Event::Return));
    EXPECT_TRUE(selected);
}

TEST(LedComponentRegression, KeyboardNavigationSkipsDisabledEntries) {
    using namespace ftxui;
    int selected = -1;
    auto first = std::make_shared<LedRadioEntry>("First", [] { return true; },
        [&] { return selected == 0; }, [&] { selected = 0; });
    auto disabled = std::make_shared<LedRadioEntry>("Disabled", [] { return false; },
        [&] { return selected == 1; }, [&] { selected = 1; });
    auto last = std::make_shared<LedRadioEntry>("Last", [] { return true; },
        [&] { return selected == 2; }, [&] { selected = 2; });
    auto container = Container::Vertical({first, disabled, last});
    first->TakeFocus();
    EXPECT_TRUE(container->OnEvent(Event::ArrowDown));
    EXPECT_TRUE(last->Focused());
    EXPECT_FALSE(disabled->Focused());
    EXPECT_TRUE(container->OnEvent(Event::Return));
    EXPECT_EQ(selected, 2);
}

TEST(LedComponentRegression, TabTraversesColumnsAndActionButtonsWithoutSelecting) {
    using namespace ftxui;
    int selected = -1;
    bool colors_enabled = true;
    auto mode = std::make_shared<LedRadioEntry>("Mode", [] { return true; },
        [] { return false; }, [&] { selected = 0; });
    auto white = std::make_shared<LedRadioEntry>("White", [] { return false; },
        [] { return false; }, [&] { selected = 1; });
    auto purple = std::make_shared<LedRadioEntry>("Purple", [&] { return colors_enabled; },
        [] { return false; }, [&] { selected = 2; });
    auto program = Button("Program LEDs", [&] { selected = 3; });
    auto columns = Container::Horizontal({
        Container::Vertical({mode}),
        Container::Vertical({white, purple}),
    });
    auto container = Container::Vertical({columns, program});
    Components order{mode, white, purple, program};
    mode->TakeFocus();
    EXPECT_TRUE(navigate_led_tab(order, Event::Tab));
    EXPECT_TRUE(purple->Focused());
    EXPECT_TRUE(navigate_led_tab(order, Event::Tab));
    EXPECT_TRUE(program->Focused());
    EXPECT_TRUE(navigate_led_tab(order, Event::TabReverse));
    EXPECT_TRUE(purple->Focused());
    EXPECT_EQ(selected, -1);

    colors_enabled = false;
    mode->TakeFocus();
    EXPECT_TRUE(navigate_led_tab(order, Event::Tab));
    EXPECT_TRUE(program->Focused());
    EXPECT_EQ(selected, -1);
}

TEST(LedComponentRegression, AllLabelsFitInSevenRowsEvenWhenColorsAreDisabled) {
    using namespace ftxui;
    auto entry = [](std::string label, bool enabled) -> Component {
        return std::make_shared<LedRadioEntry>(std::move(label), [enabled] { return enabled; },
            [] { return false; }, [] {});
    };
    auto modes = Container::Vertical({
        entry("Off", true), entry("Backlight", true), entry("Shock 1", true),
        entry("Shock 2", false), entry("Press", false),
    });
    auto left = Container::Vertical({
        entry("White", false), entry("Red", false), entry("Orange", false), entry("Yellow", false),
    });
    auto right = Container::Vertical({
        entry("Green", false), entry("Cyan", false), entry("Blue", false), entry("Purple", false),
    });
    auto screen = Screen::Create(Dimension::Fixed(40), Dimension::Fixed(7));
    Render(screen, render_led_option_columns(modes, left, right));
    const auto rendered = screen.ToString();
    for (const auto* label : {"Mode", "Color", "Off", "Backlight", "Shock 1", "Shock 2",
                              "Press", "White", "Red", "Orange", "Yellow", "Green", "Cyan",
                              "Blue", "Purple"}) {
        EXPECT_NE(rendered.find(label), std::string::npos);
    }
}
