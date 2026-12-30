#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/NineSlice.hpp>
#include <alphalaneous.alphas-ui-pack/API.hpp>

#include "LogCell.hpp"
#include "LogFilter.hpp"

#include <vector>
#include <asp/fs/Path.hpp>
#include <string_view>

using namespace geode::prelude;
using namespace alpha::prelude;

struct LogData;
class Dragger;

class Console : public CCNode, public TextInputDelegate {
public:
    static Console* create();

    void setVisibleRecords(const std::vector<LogData*>& records, size_t shown, size_t total, bool hasOlder, bool followBottom);
    void appendVisibleRecord(LogData* record, size_t total, bool followBottom);
    void updateLogCounts(size_t total, bool hasOlder);
    size_t getVisibleRecordCount() const {return m_displayedCount; }
    void setContentSize(const CCSize& contentSize) override;
    void setPosition(const CCPoint& position) override;
    void updateLayout();
    void refreshFilterControls();
    void applyAppearance();
    void setTouchControls(bool enable);
    void setScrollControls(bool enable);
    void setBlurPasses(unsigned int passes);
    void showBlur(bool show);
    void setMinimized(bool minimized, bool persist = true);
    void setCompactMode(bool compact, bool persist = true);

    bool isAtBottom() const;
    bool isMinimized() const {return m_minimized; }
    bool isCompact() const {return m_compact; }
    bool isKeyDown() const;
    bool isTouchControlsEnabled() const {return m_touchControls;}

    geode::NineSlice* getBackground() const {return m_background; }
    AdvancedScrollLayer* getScrollLayer() const {return m_scrollLayer; }
    CCNodeRGBA* getGrabber() const {return m_grabber; }
    CCLabelBMFont* getTitleLabel() const {return m_title; }

    void textChanged(CCTextInputNode* input) override;

protected:
    bool init() override;
    void onEnter() override;
    void onExit() override;

private:
    friend class Dragger;

    void createToolbar();
    void createFilterPanel();
    void createActionsPanel();
    void createPageControls();
    void rebuildFilterMenu();
    void rebuildSourceLabel();
    void showOperationResult(Result<> result, std::string_view successMessage);
    void showExportResult(Result<asp::fs::Path> result);
    bool isInteractiveAt(const CCPoint& worldPoint) const;

    void onToggleFilters(CCObject* sender);
    void onToggleActions(CCObject* sender);
    void onToggleCompact(CCObject* sender);
    void onMinimize(CCObject* sender);
    void onSeverityToggle(CCObject* sender);
    void onClearFilters(CCObject* sender);
    void onSourcePrevious(CCObject* sender);
    void onSourceNext(CCObject* sender);
    void onLoadOlder(CCObject* sender);
    void onLoadNewest(CCObject* sender);
    void onCopyVisible(CCObject* sender);
    void onCopyAll(CCObject* sender);
    void onExportVisible(CCObject* sender);
    void onExportAll(CCObject* sender);

    geode::NineSlice* m_background = nullptr;
    geode::NineSlice* m_border = nullptr;
    CCNodeRGBA* m_grabber = nullptr;
    AdvancedScrollLayer* m_scrollLayer = nullptr;
    Dragger* m_touchOverlay = nullptr;

    CCLabelBMFont* m_title = nullptr;
    CCLabelBMFont* m_countLabel = nullptr;
    CCLabelBMFont* m_emptyLabel = nullptr;
    CCLabelBMFont* m_sourceLabel = nullptr;
    CCTextInputNode* m_searchInput = nullptr;
    CCMenu* m_toolbarMenu = nullptr;
    CCMenu* m_filterMenu = nullptr;
    CCMenu* m_actionsMenu = nullptr;
    CCMenu* m_pageMenu = nullptr;
    CCNode* m_filterPanel = nullptr;
    CCNode* m_actionsPanel = nullptr;

    bool m_touchControls = true;
    bool m_scrollControls = false;
    bool m_keyDown = false;
    bool m_filterOpen = false;
    bool m_actionsOpen = false;
    bool m_compact = false;
    bool m_minimized = false;
    bool m_internalSizeChange = false;
    size_t m_displayedCount = 0;
    CCSize m_normalSize {420.f, 260.f};
    CCSize m_sizeBeforeMinimize {420.f, 260.f};
};

class Dragger : public CCNode, public TouchDelegate {
public:
    static Dragger* create(Console* console);
    void onEnter() override;
    void onExit() override;

    bool touchBegan(Touch* touch) override;
    void touchMoved(Touch* touch) override;
    void touchEnded(Touch* touch) override;
    void touchCancelled(Touch* touch) override;
    void instantHold();

protected:
    bool init(Console* console);
    void waitForHold(float dt);
    void resetInteraction();

    CCPoint m_startLocation;
    CCPoint m_consolePos;
    CCSize m_consoleSize;
    Console* m_console = nullptr;
    bool m_clicked = false;
    bool m_holding = false;
    bool m_holdingGrabber = false;
};
