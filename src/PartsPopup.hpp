#pragma once
#include <Geode/Geode.hpp>
#include "Compat.hpp"

namespace yfad {
    /// A switch for every orb, pad and portal the level builder may use, for all forms or for one of them.
    class PartsPopup : public geode::Popup {
    public:
        static PartsPopup* open();
    protected:
        bool init() override;
    private:
        struct Item { int id; Toggler* toggler; cocos2d::CCSprite* icon; cocos2d::CCLabelBMFont* name; };
        void onAll(cocos2d::CCObject* sender);
        void onMode(cocos2d::CCObject* sender);
        void change(int id, bool on);
        void refresh();
        std::vector<Item> m_items;
        std::vector<geode::NineSlice*> m_tabs;
        int m_mode = -1;  // -1 = all forms
        bool m_refreshing = false;
    };
}
