#pragma once

#include <algorithm>
#include <cstdio>
#include <cctype>
#include <string>
#include <string_view>

#include <Geode/Geode.hpp>
#include <asp/time/SystemTime.hpp>

using namespace geode::prelude;

namespace relog::utils {
    inline Mod* getGeode() {
        return Loader::get() ? Loader::get()->getLoadedMod("geode.loader") : nullptr;
    }

    inline Severity severityFromString(std::string_view severity) {
        std::string lower(severity);
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        if (lower == "trace") return Severity::Trace;
        if (lower == "debug") return Severity::Debug;
        if (lower == "warn" || lower == "warning") return Severity::Warning;
        if (lower == "error") return Severity::Error;
        return Severity::Info;
    }

    inline std::string severityToLogString(Severity severity) {
        switch (severity) {
            case Severity::Trace: return "TRACE";
            case Severity::Debug: return "DEBUG";
            case Severity::Info: return "INFO";
            case Severity::Warning: return "WARNING";
            case Severity::Error: return "ERROR";
        }
        return "?????";
    }

    inline ccColor3B getColorSetting(std::string_view key, ccColor3B fallback) {
        auto* mod = Mod::get();
        if (!mod || !mod->hasSetting(key)) return fallback;
        return mod->getSettingValue<ccColor3B>(key);
    }

    inline ccColor3B severityToColor(Severity severity) {
        switch (severity) {
            case Severity::Trace: return getColorSetting("color-trace", {153, 83, 152});
            case Severity::Debug: return getColorSetting("color-debug", {148, 148, 148});
            case Severity::Info: return getColorSetting("color-info", {69, 159, 255});
            case Severity::Warning: return getColorSetting("color-warning", {237, 230, 102});
            case Severity::Error: return getColorSetting("color-error", {250, 50, 50});
        }
        return {255, 255, 255};
    }

    inline int getHistoryLimit() {
        const auto configured = Mod::get()->getSettingValue<int64_t>("history-limit");
        return static_cast<int>(std::clamp<int64_t>(configured, 100, 100000));
    }

    inline int getVisibleLogLimit() {
        const auto configured = Mod::get()->getSettingValue<int64_t>("log-limit");
        return static_cast<int>(std::clamp<int64_t>(configured, 100, 5000));
    }

    inline float getLineSpacing() {
        return static_cast<float>(std::clamp(Mod::get()->getSettingValue<double>("line-spacing"), 0.0, 12.0));
    }

    inline float getFontSize() {
        return static_cast<float>(std::clamp(Mod::get()->getSettingValue<double>("font-size"), 0.5, 3.0));
    }

    inline bool shouldShowTimestamp() { return Mod::get()->getSettingValue<bool>("show-timestamps"); }
    inline bool shouldShowSeverity() { return Mod::get()->getSettingValue<bool>("show-severity"); }
    inline bool shouldShowThread() { return Mod::get()->getSettingValue<bool>("show-thread"); }
    inline bool shouldShowSource() { return Mod::get()->getSettingValue<bool>("show-source"); }
    inline bool shouldAutoScroll() { return Mod::get()->getSettingValue<bool>("auto-scroll"); }
    inline bool shouldNotifyOnError() { return Mod::get()->getSettingValue<bool>("notify-on-error"); }
    inline bool shouldLogMilliseconds() {
        auto* geode = getGeode();
        return geode && geode->hasSetting("log-milliseconds")
            ? geode->getSettingValue<bool>("log-milliseconds") : true;
    }

    inline Severity getConsoleLogLevel() {
        auto* geode = getGeode();
        if (!geode || !geode->hasSetting("console-log-level")) return Severity::Trace;
        return severityFromString(geode->getSettingValue<std::string>("console-log-level"));
    }

    inline CCPoint getConsolePosition() {
        auto* director = CCDirector::get();
        if (!director) return {20.f, 300.f};
        auto winSize = director->getWinSize();
        auto x = Mod::get()->getSavedValue<float>("console-x", 20.f);
        auto y = Mod::get()->getSavedValue<float>("console-y", winSize.height - 20.f);
        return {x, y};
    }

    inline CCSize getConsoleSize() {
        auto width = Mod::get()->getSavedValue<float>("console-width", 420.f);
        auto height = Mod::get()->getSavedValue<float>("console-height", 260.f);
        if (width < 120.f) width = 420.f;
        if (height < 80.f) height = 260.f;
        return {width, height};
    }

    inline bool shouldOutputLog(Severity severity, bool modLoggingEnabled, Severity modLogLevel) {
        return severity >= getConsoleLogLevel() && modLoggingEnabled && severity >= modLogLevel;
    }

    void refreshConsoleGlobal();
}