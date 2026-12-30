#include "Console.hpp"
#include "LogHandler.hpp"
#include "Utils.hpp"
#include "BlurAPI.hpp"

#include <algorithm>
#include <cmath>

namespace {
    CCMenuItemLabel* makeButton(CCMenu* menu, CCObject* target, SEL_MenuHandler selector,
        std::string_view text, int tag = 0, float scale = 0.40f) {
        auto label = CCLabelBMFont::create(std::string(text).c_str(), "bigFont.fnt");
        if (!label || !menu) return nullptr;
        label->setScale(scale);
        auto item = CCMenuItemLabel::create(label, target, selector);
        if (!item) return nullptr;
        item->setTag(tag);
        menu->addChild(item);
        return item;
    }

    void setMenuItemPosition(CCMenuItemLabel* item, float x, float y) {
        if (item) item->setPosition({x, y});
    }
}

Console* Console::create() {
    auto ret = new Console();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool Console::init() {
    if (!CCNode::init()) return false;

    m_touchControls = Mod::get()->getSettingValue<bool>("console-touch-controls");
#ifdef GEODE_IS_DESKTOP
    m_scrollControls = Mod::get()->getSettingValue<bool>("console-scroll-controls");
#endif

    m_background = geode::NineSlice::create("square.png"_spr);
    if (!m_background) return false;
    m_background->setScaleMultiplier(0.5f);
    addChild(m_background);

    m_border = geode::NineSlice::create("border.png"_spr);
    if (!m_border) return false;
    m_border->setScaleMultiplier(0.5f);
    m_border->setZOrder(20);
    m_background->addChild(m_border);

    m_grabber = CCNodeRGBA::create();
    if (!m_grabber) return false;
    m_grabber->setCascadeOpacityEnabled(true);
    m_grabber->setAnchorPoint({0.5f, 0.5f});
    m_grabber->setOpacity(100);
    auto grabberSprite = CCSprite::create("grabber.png"_spr);
    if (grabberSprite) {
        grabberSprite->setScale(0.5f);
        m_grabber->addChild(grabberSprite);
        m_grabber->setContentSize(grabberSprite->getScaledContentSize() * 1.5f);
        grabberSprite->setPosition(m_grabber->getContentSize() / 2);
    }
    m_background->addChild(m_grabber, 25);

    m_scrollLayer = AdvancedScrollLayer::create({192.f, 150.f});
    if (!m_scrollLayer) return false;
    auto layout = static_cast<SimpleColumnLayout*>(ScrollLayer::createDefaultListLayout(0));
    if (layout) {
        layout->setGap(relog::utils::getLineSpacing());
        m_scrollLayer->getContentLayer()->setLayout(layout);
    }
    m_scrollLayer->setAnchorPoint({0, 0});
    m_scrollLayer->setPosition({4.f, 17.f});
#ifdef GEODE_IS_DESKTOP
    m_scrollLayer->setDraggingEnabled(m_touchControls);
#endif
    m_background->addChild(m_scrollLayer);

    createToolbar();
    createFilterPanel();
    createActionsPanel();
    createPageControls();

    m_emptyLabel = CCLabelBMFont::create("No Logs Match The Current Filters...", "bigFont.fnt");
    if (m_emptyLabel) {
        m_emptyLabel->setScale(0.42f);
        m_emptyLabel->setColor({190, 190, 190});
        m_background->addChild(m_emptyLabel);
        m_emptyLabel->setVisible(false);
    }

    setAnchorPoint({0, 1});
    const auto savedPos = relog::utils::getConsolePosition();
    setContentSize(relog::utils::getConsoleSize());
    setPosition(savedPos);
    m_normalSize =  m_sizeBeforeMinimize = getContentSize();
    applyAppearance();

    m_touchOverlay = Dragger::create(this);
    if (m_touchOverlay) {
        m_touchOverlay->setZOrder(10000);
        addChild(m_touchOverlay);
    }
#ifdef GEODE_IS_DESKTOP
    addEventListener("relog-ctrl-listener",
        KeyboardInputEvent(enumKeyCodes::KEY_LeftControl),
        [this](KeyboardInputData& data) {
            using Action = KeyboardInputData::Action;
            if (data.action == Action::Press) m_keyDown = true;
            else if (data.action == Action::Release) m_keyDown = false;
            if (m_keyDown && m_touchControls && m_touchOverlay) m_touchOverlay->instantHold();
            return ListenerResult::Propagate;
        }, Priority::VeryEarly);

    addEventListener("relog-scroll-listener", ScrollWheelEvent(),
        [this](double x, double y) {
            if (!m_scrollControls || !m_scrollLayer || m_minimized || !nodeIsVisible(this)) return ListenerResult::Propagate;
            if (!alpha::utils::isPointInsideNode(this, getMousePos())) return ListenerResult::Propagate;
            auto point = m_scrollLayer->getScrollPoint();
            m_scrollLayer->setScrollY(point.y + static_cast<float>(-y * 12.0));
            return ListenerResult::Stop;
        }, Priority::VeryEarly);
#endif
    return true;
}

void Console::createToolbar() {
    m_title = CCLabelBMFont::create("Re:Relog", "bigFont.fnt");
    if (m_title) {
        m_title->setAnchorPoint({0, 0.5f});
        m_title->setScale(0.52f);
        m_title->setColor({235, 235, 235});
        m_background->addChild(m_title, 30);
    }

    m_toolbarMenu = CCMenu::create();
    if (!m_toolbarMenu) return;
    m_toolbarMenu->setPosition({0, 0});
    m_background->addChild(m_toolbarMenu, 30);
    makeButton(m_toolbarMenu, this, menu_selector(Console::onToggleFilters), "F", 0, 0.43f);
    makeButton(m_toolbarMenu, this, menu_selector(Console::onToggleActions), "A", 0, 0.43f);
    makeButton(m_toolbarMenu, this, menu_selector(Console::onToggleCompact), "C", 0, 0.43f);
    makeButton(m_toolbarMenu, this, menu_selector(Console::onMinimize), "-", 0, 0.43f);
}

void Console::createFilterPanel() {
    m_filterPanel = CCNode::create();
    if (!m_filterPanel) return;
    m_background->addChild(m_filterPanel, 18);

    m_searchInput = CCTextInputNode::create(92.f, 20.f, "Search Logs", "bigFont.fnt");
    if (m_searchInput) {
        m_searchInput->setDelegate(this);
        m_searchInput->setString("");
        m_filterPanel->addChild(m_searchInput);
    }

    m_sourceLabel = CCLabelBMFont::create("All Sources", "bigFont.fnt");
    if (m_sourceLabel) {
        m_sourceLabel->setScale(0.30f);
        m_sourceLabel->setAnchorPoint({0.5f, 0.5f});
        m_filterPanel->addChild(m_sourceLabel);
    }

    m_filterMenu = CCMenu::create();
    if (m_filterMenu) {
        m_filterMenu->setPosition({0, 0});
        m_filterPanel->addChild(m_filterMenu);
        rebuildFilterMenu();
    }
}

void Console::createActionsPanel() {
    m_actionsPanel = CCNode::create();
    if (!m_actionsPanel) return;
    m_background->addChild(m_actionsPanel, 18);
    m_actionsMenu = CCMenu::create();
    if (!m_actionsMenu) return;
    m_actionsMenu->setPosition({0, 0});
    m_actionsPanel->addChild(m_actionsMenu);
    makeButton(m_actionsMenu, this, menu_selector(Console::onCopyVisible), "Copy Page", 0, 0.34f);
    makeButton(m_actionsMenu, this, menu_selector(Console::onCopyAll), "Copy All", 0, 0.34f);
    makeButton(m_actionsMenu, this, menu_selector(Console::onExportVisible), "Export Page", 0, 0.34f);
    makeButton(m_actionsMenu, this, menu_selector(Console::onExportAll), "Export All", 0, 0.34f);
    m_actionsPanel->setVisible(false);
}

void Console::createPageControls() {
    m_pageMenu = CCMenu::create();
    if (m_pageMenu) {
        m_pageMenu->setPosition({0, 0});
        m_background->addChild(m_pageMenu, 25);
        makeButton(m_pageMenu, this, menu_selector(Console::onLoadNewest), "Newest", 0, 0.34f);
        makeButton(m_pageMenu, this, menu_selector(Console::onLoadOlder), "Older", 0, 0.34f);
        auto items = m_pageMenu->getChildrenExt<CCMenuItemLabel>();
        if (items.size() >= 2) {
            setMenuItemPosition(items[0], 0, 0);
            setMenuItemPosition(items[1], 0, 0);
        }
    }
    m_countLabel = CCLabelBMFont::create("Showing 0 Of 0 Logs", "bigFont.fnt");
    if (m_countLabel) {
        m_countLabel->setAnchorPoint({0, 0.5f});
        m_countLabel->setScale(0.30f);
        m_countLabel->setColor({190, 190, 190});
        m_background->addChild(m_countLabel, 25);
    }
}

void Console::rebuildFilterMenu() {
    if (!m_filterMenu) return;
    m_filterMenu->removeAllChildrenWithCleanup(true);
    const auto filter = LogHandler::get()->getFilter();
    static constexpr const char* labels[] = {"T", "D", "I", "W", "E"};
    for (int i = 0; i < 5; i++) {
        std::string text = std::string(labels[i]) + (filter.severityEnabled[i] ? "+" : "-");
        auto item = makeButton(m_filterMenu, this, menu_selector(Console::onSeverityToggle), text, i, 0.31f);
        if (item) item->setColor(filter.severityEnabled[i] ? ccColor3B{150, 235, 150} : ccColor3B{150, 150, 150});
    }
    makeButton(m_filterMenu, this, menu_selector(Console::onSourcePrevious), "<", 0, 0.34f);
    makeButton(m_filterMenu, this, menu_selector(Console::onSourceNext), ">", 0, 0.34f);
    makeButton(m_filterMenu, this, menu_selector(Console::onClearFilters), "Clear", 0, 0.30f);
    rebuildSourceLabel();
    updateLayout();
}

void Console::rebuildSourceLabel() {
    if (!m_sourceLabel) return;
    const auto filter = LogHandler::get()->getFilter();
    std::string text = filter.selectedSource.empty() ? "All Sources" : filter.selectedSource;
    if (text.size() > 14) text = text.substr(0, 12) + "...";
    m_sourceLabel->setString(text.c_str());
}

void Console::refreshFilterControls() {
    if (m_searchInput) {
        auto search = LogHandler::get()->getFilter().search;
        if (search != m_searchInput->getString()) m_searchInput->setString(search);
    }
    rebuildFilterMenu();
}

void Console::textChanged(CCTextInputNode* input) {
    if (!input) return;
    auto filter = LogHandler::get()->getFilter();
    filter.search = input->getString();
    LogHandler::get()->setFilter(std::move(filter));
}

void Console::onToggleFilters(CCObject*) {
    m_filterOpen = !m_filterOpen;
    if (m_actionsOpen) m_actionsOpen = false;
    if (m_filterPanel) m_filterPanel->setVisible(m_filterOpen);
    if (m_actionsPanel) m_actionsPanel->setVisible(m_actionsOpen);
    updateLayout();
}

void Console::onToggleActions(CCObject*) {
    m_actionsOpen = !m_actionsOpen;
    if (m_actionsOpen) m_filterOpen = false;
    if (m_filterPanel) m_filterPanel->setVisible(m_filterOpen);
    if (m_actionsPanel) m_actionsPanel->setVisible(m_actionsOpen);
    updateLayout();
}

void Console::onToggleCompact(CCObject*) {
    setCompactMode(!m_compact);
}
void Console::onMinimize(CCObject*) {
    setMinimized(!m_minimized);
}

void Console::onSeverityToggle(CCObject* sender) {
    if (!sender) return;
    auto filter = LogHandler::get()->getFilter();
    auto index = static_cast<CCNode*>(sender)->getTag();
    if (index < 0 || index >= static_cast<int>(filter.severityEnabled.size())) return;
    filter.severityEnabled[index] = !filter.severityEnabled[index];
    LogHandler::get()->setFilter(std::move(filter));
}

void Console::onClearFilters(CCObject*) {
    LogFilter filter;
    filter.normalize();
    LogHandler::get()->setFilter(std::move(filter));
}

void Console::onSourcePrevious(CCObject*) {
    auto filter = LogHandler::get()->getFilter();
    auto sources = LogHandler::get()->getAvailableSources();
    sources.insert(sources.begin(), "");
    auto it = std::find(sources.begin(), sources.end(), filter.selectedSource);
    int index = it == sources.end() ? 0 : static_cast<int>(it - sources.begin());
    index = (index + static_cast<int>(sources.size()) - 1) % static_cast<int>(sources.size());
    filter.selectedSource = sources[index];
    LogHandler::get()->setFilter(std::move(filter));
}

void Console::onSourceNext(CCObject*) {
    auto filter = LogHandler::get()->getFilter();
    auto sources = LogHandler::get()->getAvailableSources();
    sources.insert(sources.begin(), "");
    auto it = std::find(sources.begin(), sources.end(), filter.selectedSource);
    int index = it == sources.end() ? 0 : static_cast<int>(it - sources.begin());
    index = (index + 1) % static_cast<int>(sources.size());
    filter.selectedSource = sources[index];
    LogHandler::get()->setFilter(std::move(filter));
}

void Console::onLoadOlder(CCObject*) {LogHandler::get()->loadOlderPage(); }
void Console::onLoadNewest(CCObject*) {LogHandler::get()->showNewestPage(); }

void Console::showOperationResult(Result<> result, std::string_view successMessage) {
    if (result.isErr()) {
        auto message = result.unwrapErr();
        Notification::create(fmt::format("Re:Relog: {}", message), NotificationIcon::Warning)->show();
        log::warn("Re:Relog Operation Failed: {}", message);
        return;
    }
    Notification::create(std::string(successMessage))->show();
}

void Console::showExportResult(Result<asp::fs::Path> result) {
    if (result.isErr()) {
        auto message = result.unwrapErr();
        Notification::create(fmt::format("Re:Relog Export Failed: {}", message), NotificationIcon::Warning)->show();
        log::warn("Re:Relog Export Failed: {}", message);
        return;
    }
    auto path = result.unwrap();
    const auto fileName = path.filename();
    const std::string displayName = fileName ? fileName->string() : path.string();
    Notification::create(fmt::format("Exported Logs: {}", displayName))->show();
}

void Console::onCopyVisible(CCObject*) {showOperationResult(LogHandler::get()->copyVisibleLogs(), "Copied Visible Logs"); }
void Console::onCopyAll(CCObject*) {showOperationResult(LogHandler::get()->copyAllLogs(), "Copied All Logs"); }
void Console::onExportVisible(CCObject*) {showExportResult(LogHandler::get()->exportVisibleLogs()); }
void Console::onExportAll(CCObject*) {showExportResult(LogHandler::get()->exportAllLogs()); }

void Console::updateLogCounts(size_t total, bool hasOlder) {
    if (m_emptyLabel) {
        m_emptyLabel->setVisible(m_displayedCount == 0 && !m_minimized);
        m_emptyLabel->setPosition({getContentWidth() / 2.f, getContentHeight() / 2.f});
    }
    if (m_countLabel) m_countLabel->setString(fmt::format("Showing {} Of {} Matching Logs", m_displayedCount, total).c_str());
    if (m_pageMenu) {
        auto items = m_pageMenu->getChildrenExt<CCMenuItemLabel>();
        if (items.size() >= 2) {
            items[0]->setEnabled(true);
            items[1]->setEnabled(hasOlder);
            items[1]->setColor(hasOlder ? ccColor3B{255, 255, 255} : ccColor3B{110, 110, 110});
        }
    }
}

void Console::setVisibleRecords(const std::vector<LogData*>& records, size_t shown, size_t total, bool hasOlder, bool followBottom) {
    if (!m_scrollLayer || !m_scrollLayer->getContentLayer()) return;
    const float oldScroll = m_scrollLayer->getScrollPoint().y;
    auto* content = m_scrollLayer->getContentLayer();
    content->removeAllChildrenWithCleanup(true);
    m_displayedCount = 0;

    for (auto* record : records) {
        if (!record) continue;
        auto cell = LogCell::create(record);
        if (!cell) {
            log::warn("Re:Relog Could Not Create A Log Cell");
            continue;
        }
        cell->setContentWidth(m_scrollLayer->getContentWidth());
        content->addChild(cell);
        m_displayedCount++;
    }
    content->setContentWidth(m_scrollLayer->getContentWidth());
    content->updateLayout();

    if (followBottom) m_scrollLayer->setScrollY(m_scrollLayer->getVerticalMax());
    else m_scrollLayer->setScrollY(std::clamp(oldScroll, 0.f, m_scrollLayer->getVerticalMax()));

    (void) shown;
    updateLogCounts(total, hasOlder);
}

void Console::appendVisibleRecord(LogData* record, size_t total, bool followBottom) {
    if (!record || !m_scrollLayer || !m_scrollLayer->getContentLayer()) return;
    const float oldScroll = m_scrollLayer->getScrollPoint().y;
    auto* content = m_scrollLayer->getContentLayer();
    auto cell = LogCell::create(record);
    if (!cell) {
        log::warn("Re:Relog Could Not Create An Incremental Log Cell");
        updateLogCounts(total, total > m_displayedCount);
        return;
    }
    cell->setContentWidth(m_scrollLayer->getContentWidth());
    content->addChild(cell);
    m_displayedCount++;

    const size_t pageLimit = static_cast<size_t>(relog::utils::getVisibleLogLimit());
    if (m_displayedCount > pageLimit) {
        auto cells = content->getChildrenExt<LogCell>();
        if (!cells.empty()) {
            content->removeChild(cells.front(), true);
            m_displayedCount--;
        }
    }

    content->setContentWidth(m_scrollLayer->getContentWidth());
    content->updateLayout();
    if (followBottom) m_scrollLayer->setScrollY(m_scrollLayer->getVerticalMax());
    else m_scrollLayer->setScrollY(std::clamp(oldScroll, 0.f, m_scrollLayer->getVerticalMax()));
    updateLogCounts(total, total > m_displayedCount);
}

void Console::applyAppearance() {
    if (m_background) {
        m_background->setColor(relog::utils::getColorSetting("background-color", {0, 0, 0}));
        m_background->setOpacity(static_cast<GLubyte>(std::clamp<int64_t>(
            Mod::get()->getSettingValue<int64_t>("background-opacity"), 0, 255)));
    }
    if (m_border) {
        m_border->setColor(relog::utils::getColorSetting("border-color", {255, 255, 255}));
        m_border->setOpacity(static_cast<GLubyte>(std::clamp<int64_t>(
            Mod::get()->getSettingValue<int64_t>("border-opacity"), 0, 255)));
    }
    updateLayout();
}

void Console::updateLayout() {
    if (!m_background) return;
    const auto size = getContentSize();
    const bool panelVisible = !m_minimized && (m_filterOpen || m_actionsOpen);
    const float panelHeight = panelVisible ? 31.f : 0.f;
    const float headerHeight = 24.f;
    const float footerHeight = 18.f;

    m_background->setContentSize(size);
    m_background->setPosition(size / 2.f);
    if (m_border) {
        m_border->setContentSize(size);
        m_border->setPosition(size / 2.f);
    }
    if (m_title) m_title->setPosition({8.f, size.height - 12.f});
    if (m_toolbarMenu) {
        m_toolbarMenu->setPosition({0, 0});
        auto items = m_toolbarMenu->getChildrenExt<CCMenuItemLabel>();
        const float right = size.width - 15.f, step = 27.f;
        for (size_t i = 0; i < items.size(); i++)
            items[i]->setPosition({right - static_cast<float>(items.size() - 1 - i) * step, size.height - 12.f});
    }

    if (m_filterPanel) {
        m_filterPanel->setVisible(!m_minimized && m_filterOpen);
        m_filterPanel->setPosition({0, size.height - headerHeight - panelHeight});
        if (m_searchInput) {
            m_searchInput->setPosition({54.f, 15.f});
            m_searchInput->setScale(std::min(1.f, size.width / 300.f));
        }
        if (m_sourceLabel) m_sourceLabel->setPosition({size.width - 66.f, 15.f});
        if (m_filterMenu) {
            m_filterMenu->setPosition({0, 0});
            auto items = m_filterMenu->getChildrenExt<CCMenuItemLabel>();
            for (size_t i = 0; i < items.size(); i++) {
                float x = 118.f + static_cast<float>(i) * 16.f;
                if (i == 5) x = size.width - 118.f;
                else if (i == 6) x = size.width - 94.f;
                else if (i == 7) x = size.width - 36.f;
                items[i]->setPosition({x, 15.f});
            }
        }
    }
    if (m_actionsPanel) {
        m_actionsPanel->setVisible(!m_minimized && m_actionsOpen);
        m_actionsPanel->setPosition({0, size.height - headerHeight - panelHeight});
        if (m_actionsMenu) {
            m_actionsMenu->setPosition({0, 0});
            auto items = m_actionsMenu->getChildrenExt<CCMenuItemLabel>();
            const float start = size.width / 2.f - 78.f;
            for (size_t i = 0; i < items.size(); i++)
                items[i]->setPosition({start + static_cast<float>(i) * 52.f, 15.f});
        }
    }

    if (m_scrollLayer) {
        m_scrollLayer->setVisible(!m_minimized);
        const float scrollHeight = std::max(30.f, size.height - headerHeight - footerHeight - panelHeight);
        m_scrollLayer->setContentSize({std::max(40.f, size.width - 8.f), scrollHeight});
        m_scrollLayer->setPosition({4.f, footerHeight});
        if (auto* content = m_scrollLayer->getContentLayer()) {
            content->setContentWidth(m_scrollLayer->getContentWidth());
            for (auto cell : content->getChildrenExt<LogCell>())
                cell->setContentWidth(m_scrollLayer->getContentWidth());
            content->updateLayout();
        }
    }

    if (m_pageMenu) {
        m_pageMenu->setVisible(!m_minimized);
        m_pageMenu->setPosition({0, 0});
        auto items = m_pageMenu->getChildrenExt<CCMenuItemLabel>();
        if (items.size() >= 2) {
            items[0]->setPosition({size.width - 86.f, 9.f});
            items[1]->setPosition({size.width - 30.f, 9.f});
        }
    }
    if (m_countLabel) {
        m_countLabel->setVisible(!m_minimized);
        m_countLabel->setPosition({8.f, 9.f});
    }
    if (m_emptyLabel && m_minimized) m_emptyLabel->setVisible(false);
    if (m_grabber) {
        m_grabber->setVisible(!m_minimized);
        m_grabber->setPosition({size.width, 0.f});
    }
}

void Console::setContentSize(const CCSize& contentSize) {
    auto* director = CCDirector::get();
    if (!director) {
        CCNode::setContentSize(contentSize);
        updateLayout();
        return;
    }
    auto winSize = director->getWinSize();
    const float maxWidth = std::max(60.f, winSize.width - 12.f);
    const float maxHeight = std::max(40.f, winSize.height - 12.f);
    const float minimumHeight = m_minimized ? 28.f : 60.f;
    CCSize newSize {
        std::clamp(contentSize.width, std::min(160.f, maxWidth), maxWidth),
        std::clamp(contentSize.height, std::min(minimumHeight, maxHeight), maxHeight)
    };
    CCNode::setContentSize(newSize);
    if (!m_internalSizeChange && !m_minimized && !m_compact) {
        Mod::get()->setSavedValue("console-width", newSize.width);
        Mod::get()->setSavedValue("console-height", newSize.height);
        m_normalSize = newSize;
    }
    setPosition(getPosition());
    updateLayout();
}

void Console::setPosition(const CCPoint& position) {
    auto* director = CCDirector::get();
    if (!director) {
        CCNode::setPosition(position);
        return;
    }
    auto winSize = director->getWinSize();
    auto newPos = position;
    newPos.x = std::clamp(newPos.x, -getContentWidth() + 10.f, std::max(10.f, winSize.width - 10.0f));
    newPos.y = std::clamp(newPos.y, 10.0f, std::max(10.f, winSize.height + getContentHeight() - 10.f));
    CCNode::setPosition(newPos);
    Mod::get()->setSavedValue("console-x", newPos.x);
    Mod::get()->setSavedValue("console-y", newPos.y);
}

void Console::setTouchControls(bool enable) {
    m_touchControls = enable;
    if (m_scrollLayer) m_scrollLayer->setDraggingEnabled(enable);
}

void Console::setScrollControls(bool enable) {m_scrollControls = enable; }

void Console::setBlurPasses(unsigned int passes) {
    if (auto* options = BlurAPI::getOptions(this)) {
        options->forcePasses = true;
        options->passes = static_cast<int>(std::clamp(passes, 1u, 20u));
    }
}

void Console::showBlur(bool show) {
    if (show) BlurAPI::addBlur(this);
    else BlurAPI::removeBlur(this);
}

void Console::setCompactMode(bool compact, bool persist) {
    if (m_compact == compact) return;
    if (compact) {
        if (!m_minimized) m_normalSize = getContentSize();
        m_compact = true;
        if (persist) Mod::get()->setSavedValue("console-compact", true);
        if (m_minimized) m_sizeBeforeMinimize = CCSize{320.f, 190.f};
        else {
            m_internalSizeChange = true;
            setContentSize({320.f, 190.f});
            m_internalSizeChange = false;
        }
    } else {
        m_compact = false;
        if (persist) Mod::get()->setSavedValue("console-compact", false);
        if (m_minimized) m_sizeBeforeMinimize = m_normalSize;
        else {
            m_internalSizeChange = true;
            setContentSize(m_normalSize);
            m_internalSizeChange = false;
        }
    }
}

void Console::setMinimized(bool minimized, bool persist) {
    if (m_minimized == minimized) return;
    if (minimized) {
        m_sizeBeforeMinimize = getContentSize();
        m_minimized = true;
        m_filterOpen = false;
        m_actionsOpen = false;
        if (persist) Mod::get()->setSavedValue("console-minimized", true);
        m_internalSizeChange = true;
        setContentSize({std::max(180.f, m_sizeBeforeMinimize.width), 28.f});
        m_internalSizeChange = false;
    } else {
        m_minimized = false;
        if (persist) Mod::get()->setSavedValue("console-minimized", false);
        m_internalSizeChange = true;
        setContentSize(m_sizeBeforeMinimize);
        m_internalSizeChange = false;
    }
    updateLayout();
}

bool Console::isAtBottom() const {
    if (!m_scrollLayer) return true;
    return std::abs(m_scrollLayer->getVerticalMax() - m_scrollLayer->getScrollPoint().y) <= 0.5f;
}

bool Console::isKeyDown() const {
#ifdef GEODE_IS_DESKTOP
    return m_keyDown;
#else
    return false;
#endif
}

bool Console::isInteractiveAt(const CCPoint& worldPoint) const {
    return (m_title && alpha::utils::isPointInsideNode(m_title, worldPoint)) ||
        (m_grabber && alpha::utils::isPointInsideNode(m_grabber, worldPoint));
}

void Console::onEnter() {CCNode::onEnter(); }
void Console::onExit() {
    if (m_touchOverlay) m_touchOverlay->stopAllActions();
    CCNode::onExit();
}

Dragger* Dragger::create(Console* console) {
    if (!console) return nullptr;
    auto ret = new Dragger();
    if (ret->init(console)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool Dragger::init(Console* console) {
    if (!CCNode::init() || !console) return false;
    m_console = console;
    return true;
}

void Dragger::onEnter() {
    CCNode::onEnter();
    if (auto* dispatcher = CCTouchDispatcher::get()) dispatcher->addTargetedDelegate(this, -10002, false);
}

void Dragger::onExit() {
    resetInteraction();
    if (auto* dispatcher = CCTouchDispatcher::get()) dispatcher->removeDelegate(this);
    CCNode::onExit();
}

bool Dragger::touchBegan(Touch* touch) {
    if (!m_console || !touch || !nodeIsVisible(m_console) || !m_console->isTouchControlsEnabled()) return false;
#ifdef GEODE_IS_DESKTOP
    if (touch->getButton() != MouseInputData::Button::Left) return false;
#endif
    const auto location = touch->getLocation();

    if (m_console->getGrabber() && alpha::utils::isPointInsideNode(m_console->getGrabber(), location)) {
        m_holdingGrabber = true;
        m_startLocation = location;
        m_consoleSize = m_console->getContentSize();
        m_console->getGrabber()->setOpacity(175);
        return true;
    }
    if (!m_console->isInteractiveAt(location)) return false;

    m_clicked = true;
    m_startLocation = location;
    scheduleOnce(schedule_selector(Dragger::waitForHold), m_console->isKeyDown() ? 0.f : 0.25f);
    return true;
}

void Dragger::touchMoved(Touch* touch) {
    if (!m_console || !touch) return;
    CCPoint previous = convertToNodeSpace(m_startLocation);
    CCPoint current = convertToNodeSpace(touch->getLocation());
    CCPoint delta = current - previous;

    if (m_holdingGrabber) m_console->setContentSize(m_consoleSize + CCSize{delta.x, -delta.y});
    else if (m_holding) m_console->setPosition(m_consolePos + delta);
    else if (m_clicked && delta.getLength() > 8.f) {
        unschedule(schedule_selector(Dragger::waitForHold));
        m_clicked = false;
    }
}

void Dragger::touchEnded(Touch*) {resetInteraction(); }
void Dragger::touchCancelled(Touch*) {resetInteraction(); }

void Dragger::resetInteraction() {
    unschedule(schedule_selector(Dragger::waitForHold));
    if (m_console) {
        if (m_holding && m_console->getBackground()) {
            m_console->getBackground()->stopAllActions();
            m_console->getBackground()->runAction(CCScaleTo::create(0.1f, 1.0f));
        }
        if (m_holdingGrabber && m_console->getGrabber()) m_console->getGrabber()->setOpacity(100);
        if (m_console->getScrollLayer())
            m_console->getScrollLayer()->setDraggingEnabled(m_console->isTouchControlsEnabled());
    }
    m_holdingGrabber = false;
    m_holding = false;
    m_clicked = false;
}

void Dragger::waitForHold(float) {
    if (!m_console || !m_clicked || m_holdingGrabber) return;
    m_holding = true;
    if (m_console->getScrollLayer()) m_console->getScrollLayer()->setDraggingEnabled(false);
    if (m_console->getBackground())
        m_console->getBackground()->runAction(CCScaleTo::create(0.1f, 1.02f));
    m_consolePos = m_console->getPosition();
}

void Dragger::instantHold() {
    if (!m_clicked || m_holding || m_holdingGrabber) return;
    unschedule(schedule_selector(Dragger::waitForHold));
    scheduleOnce(schedule_selector(Dragger::waitForHold), 0.f);
}
