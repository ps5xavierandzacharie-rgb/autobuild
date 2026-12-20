#pragma once
// Plays a built level by itself: the mod clicks on the frames of its macro.
#include "Macro.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <functional>

namespace yfad::macro {
    /// The next level that is played is played by the mod, with these clicks
    void playNext(std::vector<Press> presses);
    bool playing();

    /// Play Macro, Save .gdr and Coins, for the level that was built last
    class MacroPopup : public geode::Popup {
    public:
        using Status = std::function<void(std::string const&, cocos2d::ccColor3B)>;
        static MacroPopup* open(LevelEditorLayer* editor, Status status);
    protected:
        bool init(LevelEditorLayer* editor, Status status);
    private:
        void onPlay(cocos2d::CCObject*);
        void onSave(cocos2d::CCObject*);
        void onCoins(cocos2d::CCObject*);
        LevelEditorLayer* m_editor = nullptr;
        Status m_status;
        bool m_coins = true;
        cocos2d::CCLabelBMFont* m_info = nullptr;
    };
}
