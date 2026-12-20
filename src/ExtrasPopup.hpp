#pragma once
#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>

namespace yfad {
    /// Small extra options of Build Level.
    class ExtrasPopup : public geode::Popup {
    public:
        static ExtrasPopup* open();
        /// Is there anything in it for this player?
        static bool any();

    protected:
        bool init();

    private:
        void updateBoss();
        void onBoss(cocos2d::CCObject* sender);
        float m_top = 160;  // height of the row of the boss
        cocos2d::CCMenu* m_bossMenu = nullptr;
    };
}
