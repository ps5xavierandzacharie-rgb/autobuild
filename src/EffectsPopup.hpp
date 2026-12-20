#pragma once
#include <Geode/Geode.hpp>

namespace yfad {
    /// A switch for everything the triggers of a built level may do.
    class EffectsPopup : public geode::Popup {
    public:
        static EffectsPopup* open();
    protected:
        bool init() override;
    private:
        void fill();
        void onAll(cocos2d::CCObject* sender);
        cocos2d::CCNode* m_list = nullptr;
    };
}
