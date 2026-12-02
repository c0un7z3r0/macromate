#pragma once

#include <atomic>
#include <memory>

struct Settings {
    bool interactive;

    Settings() {
        interactive = false;
    }
};

class SettingsManager {
public:
    static SettingsManager& instance() {
        static SettingsManager instance;
        return instance;
    }

    std::shared_ptr<const Settings> get() const {
        return settings_.load();
    }

    void update(Settings new_settings) {
        auto new_snapshot =
            std::make_shared<const Settings>(
                std::move(new_settings)
            );

        settings_.store(std::move(new_snapshot));
    }

private:
    SettingsManager()
        : settings_(std::make_shared<const Settings>()) {
    }

    SettingsManager(const SettingsManager&) = delete;
    SettingsManager& operator=(const SettingsManager&) = delete;

private:
    std::atomic<std::shared_ptr<const Settings>> settings_;
};
