#pragma once
#include "StylePresets.hpp"
#include <Geode/Geode.hpp>

namespace yfad {
    /// A small drawing of a theme: its sky, ground, scenery and blocks.
    cocos2d::CCNode* themePicture(Palette const& palette, cocos2d::CCSize size);

    /// Is this theme open to the rank of the player?
    bool themeAllowed(int style);

    /// All themes, with a field to search them.
    class ThemePopup : public geode::Popup {
    public:
        using Done = std::function<void(int style)>;
        struct Options {
            std::string title = "Search Themes", about, none;  // none: the name of a choice for "no theme" (-1)
            int current = 0;
        };
        static ThemePopup* open(Options options, Done done);
    protected:
        bool init(Options options, Done done);
    private:
        void search(std::string const& text);
        void onTheme(cocos2d::CCObject* sender);
        void onPage(cocos2d::CCObject* sender);
        Options m_options;
        Done m_chosen;
        cocos2d::CCMenu* m_grid = nullptr;
        cocos2d::CCLabelBMFont* m_empty = nullptr;
        cocos2d::CCLabelBMFont* m_pages = nullptr;
        std::array<CCMenuItemSpriteExtra*, 2> m_arrows {};
        std::string m_wanted;
        int m_page = 0;
    };
}
