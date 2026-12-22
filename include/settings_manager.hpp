#pragma once

#include <atomic>
#include <memory>

/// Application settings shared by CLI and TUI.
struct Settings {
    bool interactive;

    Settings() {
        interactive = false;
    }
};

/// Thread-safe publication of immutable settings snapshots.
class SettingsManager {
public:
    /// Return the application-wide settings manager.
    static SettingsManager& instance() {
        static SettingsManager instance;
        return instance;
    }

    /// Get the current immutable settings snapshot.
    std::shared_ptr<const Settings> get() const {
        return settings_.load();
    }

    /// Atomically publish a new settings snapshot.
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
