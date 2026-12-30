#include "LogExport.hpp"
#include "LogHandler.hpp"
#include "Utils.hpp"

#include <atomic>
#include <chrono>
#include <ctime>
//#include <fmt/chrono.h> Add???

using namespace geode::prelude;

namespace relog::exporter {
    namespace {
        std::string formatTimestamp(const asp::SystemTime& time) {
            auto local = asp::localtime(time.to_time_t());
            auto millis = time.timeSinceEpoch().millis() % 1000;
            return fmt::format("{:%Y-%m-%d %H:%M:%S}.{:03}", local, millis);
        }
    }

    Result<std::string> formatLogs(const std::vector<LogData>& logs) {
        if (logs.empty()) return Err("There Are No Logs To Format");

        std::string output;
        output.reserve(logs.size() * 160);
        for (size_t i = 0; i < logs.size(); i++) {
            const auto& entry = logs[i];
            if (i) output += "\n------------------------------------------------------------\n";
            output += fmt::format("[{}] [{}] [{}] [{}]\n",
                formatTimestamp(entry.m_time),
                relog::utils::severityToLogString(entry.m_severity),
                getLogSourceName(entry),
                entry.m_thread.empty() ? "Unknown Thread" : entry.m_thread);
            output += entry.m_content;
            if (output.empty() || output.back() != '\n') output += '\n';
        }
        return Ok(std::move(output));
    }

    Result<> copyLogs(const std::vector<LogData>& logs) {
        GEODE_UNWRAP_INTO(auto text, formatLogs(logs));
        constexpr size_t MAX_CLIPBOARD_BYTES = 2 * 1024 * 1024;
        if (text.size() > MAX_CLIPBOARD_BYTES)
            return Err("The Selected Logs Exceed The 2MB Clipboard Limit. Export Them To A File Instead");
        if (!geode::utils::clipboard::write(text))
            return Err("Geode Could Not Copy The Selected Logs To Clipboard");
        return Ok();
    }

    Result<asp::fs::Path> exportLogs(const std::vector<LogData>& logs) {
        GEODE_UNWRAP_INTO(auto text, formatLogs(logs));

        auto exportDirectory = Mod::get()->getSaveDir() / "exports";
        auto createResult = geode::utils::file::createDirectoryAll(exportDirectory);
        if (createResult.isErr())
            return Err("Could Not Create ReRelog's Export Directory: {}", createResult.unwrapErr().toString());

        static std::atomic_uint32_t sequence { 0 };
        const auto now = std::chrono::system_clock::now();
        const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()).count() % 1000;
        const auto seconds = std::chrono::system_clock::to_time_t(now);
        const auto local = asp::localtime(seconds);
        const auto suffix = sequence.fetch_add(1, std::memory_order_relaxed);
        const auto filename = fmt::format("rerelog-{}-{:03}-{}.txt",
            fmt::format("{:%Y%m%d-%H%M%S}", local), millis, suffix);
        auto path = exportDirectory / filename;

        auto writeResult = geode::utils::file::writeStringSafe(path, text);
        if (writeResult.isErr())
            return Err("Could Not Write The ReRelog Export: {}", writeResult.unwrapErr().toString());
        return Ok(std::move(path));
    }
}