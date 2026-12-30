#pragma once

#include <Geode/Geode.hpp>
#include <asp/fs/Path.hpp>

#include <string>
#include <vector>

struct LogData;

namespace relog::exporter {
    geode::Result<std::string> formatLogs(const std::vector<LogData>& logs);
    geode::Result<> copyLogs(const std::vector<LogData>& logs);
    geode::Result<asp::fs::Path> exportLogs(const std::vector<LogData>& logs);
}