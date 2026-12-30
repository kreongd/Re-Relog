#include <Geode/Geode.hpp>
#include <algorithm>
#include <string>

#include "LogHandler.hpp"
#include "Utils.hpp"

using namespace geode::prelude;

namespace {
    comm::ListenerHandle* g_logListener = nullptr;
    bool g_settingsListenersReady = false;

    void registerLogListener() {
        if (g_logListener) return;
        g_logListener = log::LogEvent().listen([](log::BorrowedLog const& entry) {
            LogHandler::get()->pushLog(entry);
        }).leak();
    }

    void unregisterLogListener() {
        auto* listener = g_logListener;
        g_logListener = nullptr;
        if (listener) listener->destroy();
    }

    void refreshConsole() {
        relog::utils::refreshConsoleGlobal();
    }

    void setupKeybindListener() {
        listenForKeybindSettingPresses("toggle-console-keybind",
            [](Keybind const&, bool down, bool repeat, double) {
                if (down && !repeat) LogHandler::get()->toggleConsole();
            });
    }
    
    void setupSettingsListeners() {
        if (g_settingsListenersReady) return;
        g_settingsListenersReady = true;

        listenForSettingChanges<double>("font-size", [](double) {refreshConsole();});
        listenForSettingChanges<double>("line-spacing", [](double) {refreshConsole();});
        listenForSettingChanges<int64_t>("log-limit", [](int64_t) {
            LogHandler::get()->refreshVisiblePage(false);
        });
        listenForSettingChanges<int64_t>("history-limit", [](int64_t) {
            LogHandler::get()->applyHistoryLimit();
        });

        listenForSettingChanges<bool>("show-timestamps", [](bool) {refreshConsole();});
        listenForSettingChanges<bool>("show-severity", [](bool) {refreshConsole();});
        listenForSettingChanges<bool>("show-thread", [](bool) {refreshConsole();});
        listenForSettingChanges<bool>("show-source", [](bool) {refreshConsole();});
        listenForSettingChanges<ccColor3B>("background-color", [](ccColor3B) {refreshConsole();});
        listenForSettingChanges<ccColor3B>("border-color", [](ccColor3B) {refreshConsole();});
        listenForSettingChanges<int64_t>("background-opacity", [](int64_t) {refreshConsole();});
        listenForSettingChanges<int64_t>("border-opacity", [](int64_t) {refreshConsole();});
        listenForSettingChanges<ccColor3B>("color-trace", [](ccColor3B) {refreshConsole();});
        listenForSettingChanges<ccColor3B>("color-debug", [](ccColor3B) {refreshConsole();});
        listenForSettingChanges<ccColor3B>("color-info", [](ccColor3B) {refreshConsole();});
        listenForSettingChanges<ccColor3B>("color-warning", [](ccColor3B) {refreshConsole();});
        listenForSettingChanges<ccColor3B>("color-error", [](ccColor3B) {refreshConsole();});

        listenForSettingChanges<bool>("console-touch-controls", [](bool enabled) {
            LogHandler::get()->setTouchControls(enabled);
        });

#ifdef GEODE_IS_DESKTOP
        listenForSettingChanges<bool>("console-scroll-controls", [](bool enabled) {
            LogHandler::get()->setScrollControls(enabled);
        });
#endif

        listenForSettingChanges<int64_t>("blur-passes", [](int64_t value) {
            LogHandler::get()->setBlurPasses(static_cast<unsigned int>(std::max<int64_t>(1, value)));
        });
        listenForSettingChanges<bool>("enable-blur", [](bool value) {
            LogHandler::get()->showBlur(value);
            if (value) {
                LogHandler::get()->setBlurPasses(static_cast<unsigned int>(
                    std::max<int64_t>(1, Mod::get()->getSettingValue<int64_t>("blur-passes"))));
            }
        });

        ButtonSettingPressedEvent(Mod::get(), "toggle-console").listen([](auto) {
            LogHandler::get()->toggleConsole();
        }).leak();
    }

    void loadPreviousLogFile() {
        if (!Mod::get()->getSettingValue<bool>("read-log-file")) return;
        auto result = LogHandler::get()->readLogFile();
        if (result.isErr()) {
            const auto message = result.unwrapErr();
            queueInMainThread([message] {
                log::warn("Could Not Load The Previous Log File: {}", message);
                Notification::create(fmt::format("Could Not Load Previous Logs: {}", message),
                NotificationIcon::Warning)->show();
            });
        }
    }
}

$on_mod(Loaded) {
    setupKeybindListener();
    setupSettingsListeners();
    loadPreviousLogFile();
    registerLogListener();
    log::debug("Re:Relog Loaded");
}

$on_game(TexturesLoaded) {
    registerLogListener();
    if (Mod::get()->getSavedValue<bool>("console-open", false)) LogHandler::get()->showConsole();
}

$on_game(TexturesUnloaded) {
    unregisterLogListener();
    LogHandler::get()->destroyConsole();
}