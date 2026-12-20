#pragma once
#include "DailyPlan.hpp"
#include <Geode/Geode.hpp>

namespace yfad {
    /// The same new level for everybody, every day. It is made on the computer of the player.
    class DailyPopup : public geode::Popup {
    public:
        static DailyPopup* open();
        /// The level of a day in the list of the player, or nothing when it was not made yet
        static GJGameLevel* levelOf(daily::Plan const& plan);
        static int streak();
        void make();
        /// For the tests: called instead of opening the level
        static inline std::function<void(GJGameLevel*)> s_ready;
    protected:
        bool init() override;
        void onClose(cocos2d::CCObject* sender) override;
    private:
        void onPlay(cocos2d::CCObject* sender);
        void tick(float);
        void listen(float);
        daily::Plan m_plan;
        cocos2d::CCLabelBMFont* m_status = nullptr;
        cocos2d::CCLabelBMFont* m_next = nullptr;
        CCMenuItemSpriteExtra* m_play = nullptr;
        std::shared_ptr<std::atomic<bool>> m_stop;
        bool m_busy = false;
    };
}
