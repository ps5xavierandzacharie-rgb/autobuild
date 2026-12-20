#pragma once
#include <Geode/Geode.hpp>
#include <functional>

namespace yfad {
    /// Which beat the level is built on: found by the mod, a BPM of your own, or the lines you tapped in the game.
    class BeatPopup : public geode::Popup {
    public:
        static BeatPopup* open(LevelEditorLayer* editor, std::function<void()> changed);
    protected:
        bool init(LevelEditorLayer* editor, std::function<void()> changed);
    private:
        void show(int mode);
        void onMode(cocos2d::CCObject* sender);
        void onFind(cocos2d::CCObject* sender);
        void waitForFinder(float);
        void onClose(cocos2d::CCObject* sender) override;
        LevelEditorLayer* m_editor = nullptr;
        std::function<void()> m_changed;
        cocos2d::CCMenu* m_modes = nullptr;
        geode::TextInput* m_bpm = nullptr;
        geode::TextInput* m_first = nullptr;
        cocos2d::CCLabelBMFont* m_about = nullptr;
        geode::Ref<cocos2d::CCNode> m_finder;
    };
}
