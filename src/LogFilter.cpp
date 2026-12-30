#include "LogFilter.hpp"
#include "LogHandler.hpp"
#include "Utils.hpp"

#include <algorithm>
#include <cctype>
#include <set>

namespace {
    std::string lowerCopy(std::string_view value) {
        std::string out(value);
        std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return out;
    }

    bool containsInsensitive(std::string_view haystack, std::string_view needleLower) {
        if (needleLower.empty()) return true;
        return lowerCopy(haystack).find(needleLower) != std::string::npos;
    }
}

int getLogSeverityIndex(geode::Severity severity) {
    switch (severity) {
        case geode::Severity::Trace: return 0;
        case geode::Severity::Debug: return 1;
        case geode::Severity::Info: return 2;
        case geode::Severity::Warning: return 3;
        case geode::Severity::Error: return 4;
    }
    return 2;
}

std::string getLogSourceName(const LogData& log) {
    return log.m_source.empty() ? std::string("Unknown") : log.m_source;
}

void LogFilter::normalize() {
    normalizedSearch = lowerCopy(search);
}

bool LogFilter::matches(const LogData& log) const {
    const int severityIndex = getLogSeverityIndex(log.m_severity);
    if (severityIndex < 0 || severityIndex >= static_cast<int>(severityEnabled.size())) return false;
    if (!severityEnabled[severityIndex]) return false;
    
    const std::string source = getLogSourceName(log);
    if (!selectedSource.empty() && source != selectedSource) return false;

    if (normalizedSearch.empty()) return true;
    const std::string severity = relog::utils::severityToLogString(log.m_severity);
    return containsInsensitive(log.m_content, normalizedSearch) ||
        containsInsensitive(source, normalizedSearch) ||
        containsInsensitive(log.m_thread, normalizedSearch) ||
        containsInsensitive(severity, normalizedSearch);
}

bool LogFilter::isDefault() const {
    if (!search.empty() || !selectedSource.empty()) return false;
    return std::all_of(severityEnabled.begin(), severityEnabled.end(), [](bool enabled) {
        return enabled;
    });
}

std::vector<std::string> getAvailableLogSources(const std::deque<LogData>& logs) {
    std::set<std::string> unique;
    for (const auto& log : logs) {
        auto source = getLogSourceName(log);
        if (!source.empty()) unique.insert(std::move(source));
    }
    return {unique.begin(), unique.end()};
}