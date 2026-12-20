#pragma once
#include "Online.hpp"
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>

namespace yfad {
    /// The menu behind the red button in the main menu: updates, keys and the dev menu.
    class ModMenu : public geode::Popup {
    public:
        static ModMenu* open();
        void setStatus(std::string const& text, cocos2d::ccColor3B color = {255, 255, 255});
        void refresh();

    protected:
        bool init() override;

    private:
        void onDaily(cocos2d::CCObject* sender);
        void onChangelog(cocos2d::CCObject* sender);
        void onUpdate(cocos2d::CCObject* sender);
        void onNormal(cocos2d::CCObject* sender);
        void install(online::Update const& update);
        void onKey(cocos2d::CCObject* sender);
        void onDev(cocos2d::CCObject* sender);
        void onFeedback(cocos2d::CCObject* sender);

        cocos2d::CCLabelBMFont* m_rank = nullptr;
        cocos2d::CCLabelBMFont* m_player = nullptr;
        cocos2d::CCLabelBMFont* m_status = nullptr;
        cocos2d::CCMenu* m_row = nullptr;
        std::optional<online::Update> m_normal;  // to go back to, when this is a beta version
        bool m_busy = false;
    };

    class KeyPopup : public geode::Popup {
    public:
        static KeyPopup* open(ModMenu* menu);

    protected:
        bool init(ModMenu* menu);

    private:
        void onUse(cocos2d::CCObject* sender);
        void onForget(cocos2d::CCObject* sender);

        geode::Ref<ModMenu> m_menu;
        geode::TextInput* m_input = nullptr;
        cocos2d::CCLabelBMFont* m_status = nullptr;
        bool m_busy = false;
    };

    /// For every rank: opens the feedback page with the text filled in.
    class FeedbackPopup : public geode::Popup {
    public:
        static FeedbackPopup* open();

    protected:
        bool init() override;

    private:
        void rebuild();
        void onKind(cocos2d::CCObject* sender);
        void onSend(cocos2d::CCObject* sender);

        cocos2d::CCMenu* m_kinds = nullptr;
        geode::TextInput* m_input = nullptr;
        cocos2d::CCLabelBMFont* m_status = nullptr;
        int m_kind = 0;
    };

    /// Who can use which feature, and all keys. Only for devs.
    class DevMenu : public geode::Popup {
    public:
        static DevMenu* open();

    protected:
        bool init() override;

    private:
        void rebuild();
        void setStatus(std::string const& text, cocos2d::ccColor3B color = {255, 255, 255});
        void finished(geode::Result<std::string> result);
        bool start(std::string const& text);
        void onTab(cocos2d::CCObject* sender);
        void onPage(cocos2d::CCObject* sender);
        void onFeature(cocos2d::CCObject* sender);
        void onToggleKey(cocos2d::CCObject* sender);
        void onMakeKey(cocos2d::CCObject* sender);
        void onReadFeedback(cocos2d::CCObject* sender);
        void onCloseFeedback(cocos2d::CCObject* sender);
        void loadFeedback();

        std::vector<online::Feedback> m_feedback;

        cocos2d::CCNode* m_list = nullptr;
        cocos2d::CCMenu* m_listMenu = nullptr;
        cocos2d::CCMenu* m_tabs = nullptr;
        geode::TextInput* m_player = nullptr;
        cocos2d::CCMenu* m_makeMenu = nullptr;
        cocos2d::CCLabelBMFont* m_status = nullptr;
        int m_tab = 0, m_page = 0;
        bool m_busy = false;
    };
}
