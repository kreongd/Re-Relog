#pragma once

#include <Geode/Geode.hpp>

#include <array>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

struct LogData;

struct LogFilter {
    std::string search;
    std::string normalizedSearch;
    std::array<bool, 5> severityEnabled {true, true, true, true, true};
    std::string selectedSource;

    void normalize();
    bool matches(const LogData& log) const;
    bool isDefault() const;
};

std::vector<std::string> getAvailableLogSources(const std::deque<LogData>& logs);
std::string getLogSourceName(const LogData& log);
int getLogSeverityIndex(geode::Severity severity);