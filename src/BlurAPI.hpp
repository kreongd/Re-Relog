#pragma once

#include <Geode/Geode.hpp>

#define BLUR_TAG "thesillydoggo.blur-api/blur-options"

namespace BlurAPI {
    class BlurOptions : public cocos2d::CCObject {
public:
        int apiVersion = 1;
        cocos2d::CCRenderTexture* rTex = nullptr;
        geode::Ref<cocos2d::CCClippingNode> clip = nullptr;
        bool forcePasses = false;
        int passes = 3;
        float alphaThreshold = 0.01f;

        virtual bool init() {return true; }
        CREATE_FUNC(BlurOptions);
    };

    inline BlurOptions* getOptions(cocos2d::CCNode* node) {
        if (!node) return nullptr;
        return static_cast<BlurOptions*>(node->getUserObject(BLUR_TAG));
    }

    inline void addBlur(cocos2d::CCNode* node) {
        if (!node || getOptions(node)) return;
        if (auto* options = BlurOptions::create()) node->setUserObject(BLUR_TAG, options);
    }

    inline void removeBlur(cocos2d::CCNode* node) {
        if (node) node->setUserObject(BLUR_TAG, nullptr);
    }

    inline bool isBlurAPIEnabled() {
        auto* loader = geode::Loader::get();
        if (!loader) return false;
        auto* blur = loader->getLoadedMod("thesillydoggo.blur-api");
        return blur && blur->hasSetting("enabled") && blur->getSettingValue<bool>("enabled");
    }

    inline bool willLoad() {
        auto* loader = geode::Loader::get();
        if (!loader) return false;
        auto* blur = loader->getInstalledMod("thesillydoggo.blur-api");
        return blur && blur->shouldLoad();
    }
}