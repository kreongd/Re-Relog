#include "LogCell.hpp"
#include "LogHandler.hpp"
#include "Utils.hpp"

#include <algorithm>
#include <cmath>
#include <new>
#include <sstream>
//#include <fmt/chrono.h> Add?

CCSize LogCell::s_charSize;
bool LogCell::s_initFont = false;

LogCell* LogCell::create(LogData* logData) {
    if (!logData) return nullptr;
    auto ret = new LogCell();
    if (ret->init(logData)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool LogCell::init(LogData* logData) {
    if (!CCNode::init() || !logData) return false;
    try {
        m_data = std::make_shared<LogData>(*logData);
    } catch (const std::bad_alloc&) {
        log::error("Re:Relog Could Not Allocate A Log Cell Snapshot");
        return false;
    }
    setAnchorPoint({0, 1});
    if (!s_initFont) {
        auto sample = CCLabelBMFont::create("A", "Consolas.fnt"_spr);
        if (sample) s_charSize = sample->getContentSize();
        if (s_charSize.width <= 0.f || s_charSize.height <= 0.f) s_charSize = CCSize{8.f, 12.f};
        s_initFont = true;
    }
    rebuildLabels();
    return true;
}

void LogCell::rebuildLabels() {
    removeAllChildrenWithCleanup(true);
    m_labels.clear();
    m_rowIndents.clear();
    if (!m_data) return;

    std::vector<WordToken> metadata;
    if (relog::utils::shouldShowTimestamp()) {
        const auto timeMs = m_data->m_time.timeSinceEpoch().millis() % 1000;
        const auto local = asp::localtime(m_data->m_time.to_time_t());

        std::string timestamp = relog::utils::shouldLogMilliseconds()
            ? fmt::format("{:%H:%M:%S}.{:03}", local, timeMs)
            : fmt::format("{:%H:%M:%S}", local);
        if (auto label = CCLabelBMFont::create(timestamp.c_str(), "Consolas.fnt"_spr)) {
            label->setAnchorPoint({0, 1});
            label->setColor({180, 180, 180});
            addChild(label);
            metadata.push_back({label, metadata.empty() ? size_t{0} : size_t{1}});
        }
    }
    const auto severityColor = relog::utils::severityToColor(m_data->m_severity);
    if (relog::utils::shouldShowSeverity()) {
        auto text = relog::utils::severityToLogString(m_data->m_severity);
        if (auto label = CCLabelBMFont::create(text.c_str(), "Consolas.fnt"_spr)) {
            label->setAnchorPoint({0, 1});
            label->setColor(severityColor);
            addChild(label);
            metadata.push_back({label, metadata.empty() ? size_t{0} : size_t{1}});
        }
    }
    if (relog::utils::shouldShowThread() && !m_data->m_thread.empty()) {
        auto text = fmt::format("[{}]", m_data->m_thread);
        if (auto label = CCLabelBMFont::create(text.c_str(), "Consolas.fnt"_spr)) {
            label->setAnchorPoint({0, 1});
            label->setColor({175, 175, 175});
            addChild(label);
            metadata.push_back({label, metadata.empty() ? size_t{0} : size_t{1}});
        }
    }
    if (relog::utils::shouldShowSource()) {
        auto source = getLogSourceName(*m_data);
        auto text = fmt::format("[{}]", source);
        if (auto label = CCLabelBMFont::create(text.c_str(), "Consolas.fnt"_spr)) {
            label->setAnchorPoint({0, 1});
            label->setColor({190, 190, 190});
            addChild(label);
            metadata.push_back({label, metadata.empty() ? size_t{0} : size_t{1}});
        }
    }
    if (!metadata.empty()) {
        m_labels.push_back(std::move(metadata));
        m_rowIndents.push_back(0);
    }

    std::istringstream lines(m_data->m_content);
    std::string line;
    bool firstLine = true;
    constexpr size_t TAB_WIDTH = 4;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();

        size_t pos = 0;
        size_t leadingSpaces = 0;
        while (pos < line.size() && (line[pos] == ' ' || line[pos] == '\t')) {
            leadingSpaces += (line[pos] == '\t') ? (TAB_WIDTH - (leadingSpaces % TAB_WIDTH)) : 1;
            pos++;
        }

        size_t col = leadingSpaces;
        if (firstLine && m_data->m_nestCount > 0)
            leadingSpaces += static_cast<size_t>(std::min(m_data->m_nestCount, 64));
        leadingSpaces = std::min<size_t>(leadingSpaces, 64);
        firstLine = false;

        std::vector<WordToken> row;
        size_t pendingSpaces = 0;
        while (pos < line.size()) {
            if (line[pos] == ' ' || line[pos] == '\t') {
                const size_t step = (line[pos] == '\t') ? (TAB_WIDTH - (col % TAB_WIDTH)) : 1;
                pendingSpaces += step;
                col += step;
                pos++;
                continue;
            }
            const size_t start = pos;
            while (pos < line.size() && line[pos] != ' ' && line[pos] != '\t') {pos++; col++; }
            const std::string word = line.substr(start, pos - start);
            auto label = CCLabelBMFont::create(word.c_str(), "Consolas.fnt"_spr);
            if (!label) continue;
            label->setAnchorPoint({0, 1});
            label->setColor(severityColor);
            addChild(label);
            row.push_back({label, row.empty() ? size_t{0} : pendingSpaces});
            pendingSpaces = 0;
        }
        m_labels.push_back(std::move(row));
        m_rowIndents.push_back(leadingSpaces);
    }

    if (m_labels.empty()) {
        m_labels.push_back({});
        m_rowIndents.push_back(0);
    }
    updateWrapping();
}

void LogCell::refreshForSettings() {rebuildLabels(); }

void LogCell::setFontScale(float scale) {
    m_fontScale = std::clamp(scale, 0.1f, 2.f);
    updateWrapping();
}

float LogCell::getFontScale() const {return m_fontScale; }
LogData* LogCell::getLogData() const {return m_data.get(); }

void LogCell::updateWrapping() {
    if (!m_bRunning || !m_data) return;
    const float scale = m_fontScale * relog::utils::getFontSize();
    const float width = std::max(1.f, getContentWidth());
    const float lineHeight = (s_charSize.height + relog::utils::getLineSpacing()) * scale;
    const float spaceWidth = s_charSize.width * scale;
    m_lockWrapping = true;

    struct Position {CCLabelBMFont* label; float x; unsigned int line; };
    std::vector<Position> positions;
    unsigned int lineIndex = 0;

    for (size_t i = 0; i < m_labels.size(); i++) {
        const auto& row = m_labels[i];
        const size_t indent = i < m_rowIndents.size() ? m_rowIndents[i] : 0;
        const float indentX = std::min(static_cast<float>(indent) * spaceWidth, width * 0.5f);
        float x = indentX;

        for (const auto& token : row) {
            if (!token.label) continue;
            token.label->setScale(scale);
            const float labelWidth = token.label->getScaledContentWidth();
            float gap = x > indentX ? static_cast<float>(token.spacesBefore) * spaceWidth : 0.f;

            if (x > indentX && x + gap + labelWidth > width) {
                lineIndex++;
                x = indentX;
                gap = 0.f;
            }
            positions.push_back({token.label, x + gap, lineIndex});
            x += gap + labelWidth;
        }
        lineIndex++;
    }

    setContentHeight(std::max(lineHeight, static_cast<float>(lineIndex) * lineHeight));
    for (const auto& position : positions) {
        position.label->setPosition({position.x, getContentHeight() - position.line * lineHeight});
    }
    m_lockWrapping = false;
}

void LogCell::onEnter() {
    CCNode::onEnter();
    updateWrapping();
}

void LogCell::setContentSize(const CCSize& contentSize) {
    const float oldWidth = getContentWidth();
    CCNode::setContentSize(contentSize);
    if (!m_lockWrapping && std::abs(oldWidth - contentSize.width) > 0.01f) updateWrapping();
}