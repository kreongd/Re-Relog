#pragma once

#include <Geode/Geode.hpp>

#include <memory>
#include <vector>
#include <cstddef>

using namespace geode::prelude;

struct LogData;

class LogCell : public CCNode {
public:
    static LogCell* create(LogData* logData);
    void updateWrapping();
    void refreshForSettings();

    void setContentSize(const CCSize& contentSize) override;
    void setFontScale(float scale);
    float getFontScale() const;
    LogData* getLogData() const;

protected:
    bool init(LogData* logData);
    void onEnter() override;
    void rebuildLabels();

    std::shared_ptr<LogData> m_data;
    bool m_lockWrapping = false;
    float m_fontScale = 0.3f;
    static CCSize s_charSize;
    static bool s_initFont;

    struct WordToken {
        CCLabelBMFont* label = nullptr;
        size_t spacesBefore = 0;
    };

    std::vector<std::vector<WordToken>> m_labels;
    std::vector<size_t> m_rowIndents;
};