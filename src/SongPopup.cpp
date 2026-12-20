#include "SongPopup.hpp"
#include "Language.hpp"
#include "Fit.hpp"
#include "MusicSelector.hpp"
#include "Online.hpp"

using namespace geode::prelude;

namespace yfad {
    SongPopup* SongPopup::open(int current, Done done) {
        auto popup = new SongPopup;
        if (!popup->init(current, std::move(done))) {
            delete popup;
            return nullptr;
        }
        popup->autorelease();
        popup->show();
        return popup;
    }

    bool SongPopup::init(int current, Done done) {
        constexpr int kColumns = 3;
        constexpr float kW = 134, kH = 25;
        if (!Popup::init(430.f, 262.f)) return false;
        yfad::lang::attach(this);
        yfad::fitToScreen(this);
        m_chosen = std::move(done);
        this->setID("song-popup"_spr);
        this->setTitle("Main Game Songs", "goldFont.fnt", 0.65f, 14.f);
        for (int i = 0; i <= music::kMainSongs; ++i) {
            int const track = i - 1;
            auto card = CCSprite::create();
            card->setContentSize({kW - 4, kH - 3});
            auto back = NineSlice::create("square02b_001.png");
            back->setScale(0.3f);
            back->setContentSize(card->getContentSize() / 0.3f);
            back->setPosition(card->getContentSize() / 2);
            back->setColor(track == current ? ccColor3B {60, 150, 60} : ccColor3B {60, 35, 20});
            card->addChild(back);
            float const seconds = track < 0 ? 0 : music::lengthOfTrack(track);
            auto name = CCLabelBMFont::create(track < 0 ? "Automatic" : music::trackTitle(track).c_str(), "bigFont.fnt");
            name->setAnchorPoint({0, 0.5f});
            name->setPosition({6, kH / 2 - 1});
            name->limitLabelWidth(track < 0 ? kW - 16 : kW - 42, 0.35f, 0.05f);
            card->addChild(name);
            if (track >= 0 && music::isReplaced(track)) name->setColor({120, 255, 255});  // a NONG of Jukebox
            if (seconds > 0) {
                auto time = CCLabelBMFont::create(fmt::format("{}:{:02}", static_cast<int>(seconds) / 60, static_cast<int>(seconds) % 60).c_str(), "chatFont.fnt");
                time->setScale(0.55f);
                time->setAnchorPoint({1, 0.5f});
                time->setPosition({kW - 9, kH / 2 - 1.5f});
                card->addChild(time);
            }
            auto button = CCMenuItemSpriteExtra::create(card, this, menu_selector(SongPopup::onSong));
            button->m_scaleMultiplier = 1.05f;
            button->setTag(track);
            button->setID(fmt::format("track-{}", track));
            button->setPosition({81.f + (i % kColumns) * kW, 216.f - (i / kColumns) * kH});
            m_buttonMenu->addChild(button);
        }
        if (Loader::get()->isModLoaded("fleym.nongd") && online::allowed(online::Feature::Jukebox)) {
            auto about = CCLabelBMFont::create("Blue = a NONG from Jukebox. The level follows that song.", "chatFont.fnt");
            about->setScale(0.5f);
            about->setPosition({215, 10});
            about->setColor({120, 255, 255});
            m_mainLayer->addChild(about);
        }
        return true;
    }

    void SongPopup::onSong(CCObject* sender) {
        auto done = std::move(m_chosen);
        int const track = sender->getTag();
        this->onClose(nullptr);
        if (done) done(track);
    }
}
