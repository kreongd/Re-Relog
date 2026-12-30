#include "LogHandler.hpp"
#include "LogExport.hpp"
#include "BlurAPI.hpp"
#include "Utils.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cctype>
#include <ctime>
#include <optional>
#include <sstream>

using namespace geode::prelude;

namespace {
    constexpr size_t HARD_HISTORY_LIMIT = 100000;
    constexpr auto ERROR_NOTIFICATION_INTERVAL = std::chrono::seconds(15);

    std::string stripBrackets(std::string token) {
        if (token.size() >= 2 && token.front() == '[' && token.back() == ']')
            return token.substr(1, token.size() - 2);
        return {};
    }

    void snapshotModSettings(LogData& entry) {
        auto* loader = Loader::get();
        if (!loader) return;

        Mod* prefixMatch = nullptr;
        size_t bestLen = 0;
        for (auto* mod : loader->getAllMods()) {
            if (!mod) continue;
            const std::string name(mod->getName());
            if (name.empty()) continue;
            if (entry.m_source == name) {
                entry.m_modLoggingEnabled = mod->isLoggingEnabled();
                entry.m_modLogLevel = mod->getLogLevel();
                return;
            }
            if (entry.m_source.starts_with(name) && name.size() > bestLen) {
                prefixMatch = mod;
                bestLen = name.size();
            }
        }
        if (prefixMatch) {
            entry.m_modLoggingEnabled = prefixMatch->isLoggingEnabled();
            entry.m_modLogLevel = prefixMatch->getLogLevel();
        }
    }

    std::optional<asp::SystemTime> parseLogTimestamp(std::string_view timestamp) {
        int hour = 0, minute = 0, second = 0, millis = 0;
        std::string value(timestamp);
        int parsed = std::sscanf(value.c_str(), "%d:%d:%d.%d", &hour, &minute, &second, &millis);
        if (parsed < 3 || hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59)
            return std::nullopt;
        
        const auto now = asp::SystemTime::now();
        const auto nowSeconds = now.to_time_t();
        std::tm local = asp::localtime(nowSeconds);

        local.tm_hour = hour;
        local.tm_min = minute;
        local.tm_sec = second;
        auto secondsValue = std::mktime(&local);
        if (secondsValue == static_cast<std::time_t>(-1)) return std::nullopt;

        if (secondsValue > nowSeconds) {
            --local.tm_mday;
            secondsValue = std::mktime(&local);
            if (secondsValue == static_cast<std::time_t>(-1)) return std::nullopt;
        }
        const auto totalMillis = static_cast<uint64_t>(secondsValue) * 1000ull + static_cast<uint64_t>(std::clamp(millis, 0, 999));
        return asp::SystemTime::fromUnixMillis(totalMillis);
    }

    std::optional<LogData> parseLogHeaderLine(const std::string& line, std::string& message) {
        const auto marker = line.find("]: ");
        if (marker == std::string::npos) return std::nullopt;
        const std::string header = line.substr(0, marker + 1);
        std::istringstream stream(header);
        std::string timestamp, severityText, firstBracket, secondBracket;
        if (!(stream >> timestamp >> severityText >> firstBracket)) return std::nullopt;

        auto time = parseLogTimestamp(timestamp);
        if (!time) return std::nullopt;

        Severity severity = Severity::Info;
        if (severityText == "TRACE") severity = Severity::Trace;
        else if (severityText == "DEBUG") severity = Severity::Debug;
        else if (severityText == "INFO") severity = Severity::Info;
        else if (severityText == "WARN" || severityText == "WARNING") severity = Severity::Warning;
        else if (severityText == "ERROR") severity = Severity::Error;
        else return std::nullopt;

        stream >> secondBracket;
        std::string thread = stripBrackets(firstBracket);
        std::string source = stripBrackets(secondBracket);
        if (source.empty()) {
            source = thread;
            thread.clear();
        }
        if (source.empty()) source = "Unknown";

        message = line.substr(marker + 3);
        int nesting = 0;
        while (nesting < static_cast<int>(message.size()) && message[static_cast<size_t>(nesting)] == ' ') nesting++;
        if (nesting > 0) message.erase(0, static_cast<size_t>(nesting));

        LogData entry {
            .m_time = *time,
            .m_severity = severity,
            .m_nestCount = nesting,
            .m_content = message,
            .m_thread = std::move(thread),
            .m_source = std::move(source)
        };
        snapshotModSettings(entry);
        return entry;
    }
}

LogData LogData::fromBorrowedLog(const log::BorrowedLog& borrowed) {
    return LogData {
        .m_time = borrowed.m_time,
        .m_severity = borrowed.m_severity,
        .m_nestCount = borrowed.m_nestCount,
        .m_content = std::string(borrowed.m_content),
        .m_thread = std::string(borrowed.m_thread),
        .m_source = std::string(borrowed.m_source)
    };
}

LogHandler* LogHandler::get() {
    static LogHandler handler;
    return &handler;
}

void LogHandler::pushLog(const log::BorrowedLog& borrowed) {
    auto owned = LogData::fromBorrowedLog(borrowed);
    queueInMainThread([this, logData = std::move(owned)]() mutable {
        snapshotModSettings(logData);
        const bool follow = m_console && isConsoleOpen() && m_pageAnchor == nullptr &&
            relog::utils::shouldAutoScroll() && m_console->isAtBottom();
        const bool isError = logData.m_severity == Severity::Error;
        const bool wasBrowsingOlderPage = m_pageAnchor != nullptr;
        const bool matches = matchesCurrentFilters(logData);
        appendLog(std::move(logData));
        const bool pageNeedsRefresh = trimHistory();

        if (m_console && isConsoleOpen()) {
            if (pageNeedsRefresh) refreshVisiblePage(false);
            else if (m_pageAnchor == nullptr && !wasBrowsingOlderPage) {
                m_hasOlderPage = m_filteredCount > static_cast<size_t>(relog::utils::getVisibleLogLimit());
                if (matches) m_console->appendVisibleRecord(&m_logs.back(), m_filteredCount, follow);
                else m_console->updateLogCounts(m_filteredCount, m_hasOlderPage);
            } else {
                m_console->updateLogCounts(m_filteredCount, m_hasOlderPage);
            }
        }
        if (isError && relog::utils::shouldNotifyOnError() && !isConsoleOpen()) {
            const auto now = std::chrono::steady_clock::now();
            if (m_lastErrorNotification.time_since_epoch().count() == 0 ||
                now - m_lastErrorNotification >= ERROR_NOTIFICATION_INTERVAL) {
                    m_lastErrorNotification = now;
                    Notification::create("ReRelog Captured An Error. Open Console To See It", NotificationIcon::Warning)->show();
            }
        }
    });
}

bool LogHandler::matchesCurrentFilters(const LogData& entry) const {
    return relog::utils::shouldOutputLog(entry.m_severity, entry.m_modLoggingEnabled, entry.m_modLogLevel) && m_filter.matches(entry);
}

void LogHandler::appendLog(LogData logData) {
    if (matchesCurrentFilters(logData)) m_filteredCount++;
    m_logs.push_back(std::move(logData));
}

void LogHandler::rebuildFilteredCount() {
    m_filteredCount = 0;
    for (const auto& entry : m_logs) {
        if (matchesCurrentFilters(entry)) m_filteredCount++;
    }
}

bool LogHandler::trimHistory() {
    const size_t limit = std::min<size_t>(HARD_HISTORY_LIMIT, static_cast<size_t>(relog::utils::getHistoryLimit()));
    if (m_logs.size() <= limit) return false;

    bool pageNeedsRefresh = false;
    if (m_pageAnchor) {
        auto anchor = std::find_if(m_logs.begin(), m_logs.end(), [this](const LogData& entry) {
            return &entry == m_pageAnchor;
        });
        if (anchor == m_logs.end() || static_cast<size_t>(std::distance(m_logs.begin(), anchor)) <= static_cast<size_t>(relog::utils::getVisibleLogLimit())) pageNeedsRefresh = true;
    }

    while (m_logs.size() > limit) {
        auto* oldest = &m_logs.front();
        if (m_pageAnchor == oldest) {
            m_pageAnchor = nullptr;
            pageNeedsRefresh = true;
        }
        if (matchesCurrentFilters(m_logs.front())) {
            if (m_filteredCount > 0) m_filteredCount--;
            if (m_pageAnchor) pageNeedsRefresh = true;
        }
        m_logs.pop_front();
    }
    return pageNeedsRefresh;
}

void LogHandler::createConsole() {
    if (m_console) return;
    m_console = Console::create();
    if (!m_console) {
        Notification::create("ReRelog Could Not Create Console...", NotificationIcon::Warning)->show();
        log::error("ReRelog Failed To Create Console");
        return;
    }

    const bool compact = Mod::get()->getSavedValue<bool>("console-compact", Mod::get()->getSettingValue<bool>("starting-compact"));
    const bool minimized = Mod::get()->getSavedValue<bool>("console-minimized", Mod::get()->getSettingValue<bool>("starting-minimized"));
    if (compact) m_console->setCompactMode(true, false);
    if (minimized) m_console->setMinimized(true, false);

    m_console->setPosition(relog::utils::getConsolePosition());
    m_console->setTouchControls(Mod::get()->getSettingValue<bool>("console-touch-controls"));
#ifdef GEODE_IS_DESKTOP
    m_console->setScrollControls(Mod::get()->getSettingValue<bool>("console-scroll-controls"));
#endif
    m_console->refreshFilterControls();
    m_console->applyAppearance();
    initBlur();
}

void LogHandler::refreshVisiblePage(bool followBottom) {
    if (!m_console || !isConsoleOpen()) return;
    auto filtered = getFilteredLogs();
    size_t end = filtered.size();
    const size_t start = getVisiblePageStart(filtered, end);
    m_filteredCount = filtered.size();
    m_hasOlderPage = start > 0;
    std::vector<LogData*> visible(filtered.begin() + static_cast<std::ptrdiff_t>(start),
        filtered.begin() + static_cast<std::ptrdiff_t>(end));
    m_console->setVisibleRecords(visible, visible.size(), m_filteredCount, m_hasOlderPage, followBottom);
}

void LogHandler::refreshAppearance() {
    if (!m_console || !isConsoleOpen()) return;
    m_console->applyAppearance();
    refreshVisiblePage(false);
}

void LogHandler::initBlur() {
    if (!m_console) return;
    const bool enable = Mod::get()->getSettingValue<bool>("enable-blur");
    const bool loaded = Loader::get() && Loader::get()->isModLoaded("thesillydoggo.blur-api");
    if (enable && loaded && BlurAPI::isBlurAPIEnabled()) {
        m_console->showBlur(true);
        m_console->setBlurPasses(static_cast<unsigned int>(Mod::get()->getSettingValue<int64_t>("blur-passes")));
    } else m_console->showBlur(false);
}

void LogHandler::destroyConsole() {
    if (!m_console) return;
    m_console->setVisibleRecords({}, 0, m_logs.size(), false, false);
    m_console->removeFromParentAndCleanup(false);
    m_console = nullptr;
}

void LogHandler::hideConsole() {
    Mod::get()->setSavedValue("console-open", false);
    if (m_console) m_console->removeFromParentAndCleanup(false);
}

void LogHandler::showConsole() {
    if (!m_console) createConsole();
    if (!m_console) return;
    auto* overlay = OverlayManager::get();
    if (!overlay) {
        log::error("ReRelog Could Not Access OverlayManager");
        Notification::create("ReRelog Could Not Attach Console To The Game Overlay", NotificationIcon::Warning)->show();
        return;
    }
    if (!m_console->getParent()) overlay->addChild(m_console);
    Mod::get()->setSavedValue("console-open", true);
    refreshVisiblePage(false);
}

void LogHandler::toggleConsole() {
    if (isConsoleOpen()) hideConsole();
    else showConsole();
}

bool LogHandler::isConsoleOpen() const {
    return m_console && m_console->getParent() != nullptr;
}

void LogHandler::setTouchControls(bool enabled) {
    if (m_console) m_console->setTouchControls(enabled);
}

void LogHandler::setScrollControls(bool enabled) {
    if (m_console) m_console->setScrollControls(enabled);
}

void LogHandler::setBlurPasses(unsigned int passes) {
    if (m_console) m_console->setBlurPasses(passes);
}

void LogHandler::showBlur(bool show) {
    if (m_console) {
        m_console->showBlur(show && BlurAPI::isBlurAPIEnabled());
    }
}

void LogHandler::applyHistoryLimit() {
    (void) trimHistory();
    rebuildFilteredCount();
    if (m_console && isConsoleOpen()) refreshVisiblePage(false);
}

LogFilter LogHandler::getFilter() const {return m_filter; }

void LogHandler::setFilter(LogFilter filter) {
    filter.normalize();
    m_filter = std::move(filter);
    m_pageAnchor = nullptr;
    rebuildFilteredCount();
    if (m_console) {
        m_console->refreshFilterControls();
        refreshVisiblePage(false);
    }
}

std::vector<std::string> LogHandler::getAvailableSources() const {
    return getAvailableLogSources(m_logs);
}

std::vector<LogData*> LogHandler::getFilteredLogs() const {
    std::vector<LogData*> out;
    out.reserve(m_logs.size());
    for (const auto& entry : m_logs) {
        if (!relog::utils::shouldOutputLog(entry.m_severity, entry.m_modLoggingEnabled, entry.m_modLogLevel)) continue;
        if (!m_filter.matches(entry)) continue;
        out.push_back(const_cast<LogData*>(&entry));
    }
    return out;
}

size_t LogHandler::getVisiblePageStart(const std::vector<LogData*>& filtered, size_t& end) const {
    end = filtered.size();
    if (m_pageAnchor) {
        auto it = std::find(filtered.begin(), filtered.end(), m_pageAnchor);
        if (it != filtered.end()) end = static_cast<size_t>(it - filtered.begin()) + 1;
    }
    const size_t limit = static_cast<size_t>(relog::utils::getVisibleLogLimit());
    return end > limit ? end - limit : 0;
}

std::vector<LogData*> LogHandler::getVisibleRecords() const {
    auto filtered = getFilteredLogs();
    size_t end = filtered.size();
    const size_t start = getVisiblePageStart(filtered, end);
    return {filtered.begin() + static_cast<std::ptrdiff_t>(start), filtered.begin() + static_cast<std::ptrdiff_t>(end)};
}

std::vector<LogData> LogHandler::getVisibleSnapshot() const {
    std::vector<LogData> out;
    for (auto* record : getVisibleRecords()) if (record) out.push_back(*record);
    return out;
}

std::vector<LogData> LogHandler::getAllSnapshot() const {
    return {m_logs.begin(), m_logs.end()};
}

size_t LogHandler::getFilteredCount() const {return m_filteredCount; }
bool LogHandler::hasOlderPage() const {return m_hasOlderPage; }

void LogHandler::loadOlderPage() {
    auto filtered = getFilteredLogs();
    size_t end = filtered.size();
    const size_t start = getVisiblePageStart(filtered, end);
    if (start == 0) return;
    m_pageAnchor = filtered[start - 1];
    refreshVisiblePage(false);
}

void LogHandler::showNewestPage() {
    m_pageAnchor = nullptr;
    refreshVisiblePage(true);
}

Result<> LogHandler::copyVisibleLogs() const {return relog::exporter::copyLogs(getVisibleSnapshot()); }
Result<> LogHandler::copyAllLogs() const {return relog::exporter::copyLogs(getAllSnapshot()); }
Result<asp::fs::Path> LogHandler::exportVisibleLogs() const {return relog::exporter::exportLogs(getVisibleSnapshot()); }
Result<asp::fs::Path> LogHandler::exportAllLogs() const {return relog::exporter::exportLogs(getAllSnapshot()); }

Result<> LogHandler::readLogFile() {
    log::flush();
    const auto path = log::getCurrentLogPath();
    auto readResult = geode::utils::file::readString(path);
    if (readResult.isErr())
        return Err("Could Not Read The Current Geode Log File: {}", readResult.unwrapErr().toString());

    const auto contents = readResult.unwrap();
    if (contents.empty()) return Ok();

    std::deque<LogData> parsed;
    const size_t parseLimit = static_cast<size_t>(relog::utils::getHistoryLimit());
    auto keepParsed = [&parsed, parseLimit](LogData entry) {
        if (parsed.size() >= parseLimit) parsed.pop_front();
        parsed.push_back(std::move(entry));
    };

    std::istringstream input(contents);
    std::string line;
    std::optional<LogData> current;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string message;
        auto next = (!line.empty() && std::isdigit(static_cast<unsigned char>(line.front())))
            ? parseLogHeaderLine(line, message) : std::nullopt;
        if (next) {
            if (current) keepParsed(std::move(*current));
            current = std::move(*next);
            current->m_content = std::move(message);
        } else if (current) {
            current->m_content += "\n";
            current->m_content += line;
        }
    }
    if (current) keepParsed(std::move(*current));
    if (parsed.empty()) return Err("The Geode Log File Was Readable, But No Valid Log Records Could Be Parsed");

    const size_t loadedCount = parsed.size();
    for (auto& entry : parsed) appendLog(std::move(entry));
    appendLog(LogData {
        .m_time = asp::SystemTime::now(),
        .m_severity = Severity::Info,
        .m_nestCount = 0,
        .m_content = fmt::format("Loaded {} Previous Log Entries", loadedCount),
        .m_thread = std::string(utils::thread::getName()),
        .m_source = std::string(Mod::get()->getName()),
        .m_modLoggingEnabled = true,
        .m_modLogLevel = Severity::Trace
    });
    (void) trimHistory();
    rebuildFilteredCount();
    if (m_console) refreshVisiblePage(false);
    return Ok();
}

void relog::utils::refreshConsoleGlobal() {
    queueInMainThread([] {
        LogHandler::get()->refreshAppearance();
    });
}