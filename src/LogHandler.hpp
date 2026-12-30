#pragma once

#include <Geode/Geode.hpp>
#include <asp/fs/Path.hpp>
#include <asp/time/SystemTime.hpp>

#include <chrono>
#include <deque>
#include <vector>
#include <cstdint>
#include <string>
#include <string_view>

#include "Console.hpp"
#include "LogFilter.hpp"

using namespace geode::prelude;

struct LogData {
    asp::SystemTime m_time;
    Severity m_severity = Severity::Info;
    int32_t m_nestCount = 0;
    std::string m_content;
    std::string m_thread;
    std::string m_source;
    bool m_modLoggingEnabled = true;
    Severity m_modLogLevel = Severity::Trace;

    static LogData fromBorrowedLog(const log::BorrowedLog& log);
};

class LogHandler {
public:
    static LogHandler* get();

    void pushLog(const log::BorrowedLog& log);
    Result<> readLogFile();

    void createConsole();
    void refreshVisiblePage(bool followBottom = false);
    void refreshAppearance();
    void initBlur();
    void destroyConsole();
    void hideConsole();
    void showConsole();
    void toggleConsole();
    bool isConsoleOpen() const;

    void setTouchControls(bool enabled);
    void setScrollControls(bool enabled);
    void setBlurPasses(unsigned int passes);
    void showBlur(bool show);
    void applyHistoryLimit();

    LogFilter getFilter() const;
    void setFilter(LogFilter filter);
    std::vector<std::string> getAvailableSources() const;
    std::vector<LogData*> getFilteredLogs() const;
    std::vector<LogData*> getVisibleRecords() const;
    std::vector<LogData> getVisibleSnapshot() const;
    std::vector<LogData> getAllSnapshot() const;
    size_t getFilteredCount() const;
    bool hasOlderPage() const;
    void loadOlderPage();
    void showNewestPage();

    Result<> copyVisibleLogs() const;
    Result<> copyAllLogs() const;
    Result<asp::fs::Path> exportVisibleLogs() const;
    Result<asp::fs::Path> exportAllLogs() const;

    Console* getConsole() const { return m_console; }

private:
    LogHandler() = default;
    void appendLog(LogData log);
    bool trimHistory();
    bool matchesCurrentFilters(const LogData& log) const;
    void rebuildFilteredCount();
    size_t getVisiblePageStart(const std::vector<LogData*>& filtered, size_t& end) const;

    std::deque<LogData> m_logs;
    Ref<Console> m_console;
    LogFilter m_filter;
    LogData* m_pageAnchor = nullptr;
    size_t m_filteredCount = 0;
    bool m_hasOlderPage = false;
    std::chrono::steady_clock::time_point m_lastErrorNotification {};
};