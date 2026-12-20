#include "ExtrasPopup.hpp"
#include "Language.hpp"
#include "Fit.hpp"
#include "BuildPopup.hpp"
#include "Online.hpp"
#include <Geode/ui/TextInput.hpp>
#include "Compat.hpp"

using namespace geode::prelude;

namespace yfad {
    namespace {
        struct Extra { online::Feature feature; char const* id; char const* name; char const* about; bool BuildOptions::* value; };
        constexpr std::array kExtras {
            Extra {online::Feature::Route, "route", "Show route", "Dots show a way through the level. Big dot = click, thick line = hold.", &BuildOptions::route},
            Extra {online::Feature::GetsHarder, "gets-harder", "Gets harder", "The level starts easier and ends at the difficulty you click.", &BuildOptions::rising},
            Extra {online::Feature::RandomName, "random-name", "Random name", "A level that is still called Unnamed gets a name.", &BuildOptions::naming},
        };
    }

    bool ExtrasPopup::any() {
        return online::allowed(online::Feature::BossFight) || std::any_of(kExtras.begin(), kExtras.end(), [](Extra const& e) { return online::allowed(e.feature); });
    }

    ExtrasPopup* ExtrasPopup::open() {
        auto popup = new ExtrasPopup;
        if (!popup->init()) {
            delete popup;
            return nullptr;
        }
        popup->autorelease();
        popup->show();
        return popup;
    }

    bool ExtrasPopup::init() {
        bool const boss = online::allowed(online::Feature::BossFight), other = boss && online::allowed(online::Feature::NewBoss);
        m_top = other ? 200.f : 160.f;
        if (!Popup::init(320.f, boss ? m_top + 50 : 170.f)) return false;
        yfad::lang::attach(this);
        yfad::fitToScreen(this);
        this->setID("extras-popup"_spr);
        this->setTitle("Extras", "goldFont.fnt", 0.65f, 14.f);
        float y = 120;
        if (boss) {
            y = m_top;
            auto text = [&](char const* value, char const* font, float scale, CCPoint at, float width = 112) {
                auto label = CCLabelBMFont::create(value, font);
                label->setAnchorPoint({0, 0.5f});
                label->setPosition(at);
                label->limitLabelWidth(width, scale, 0.1f);
                m_mainLayer->addChild(label);
            };
            text("Boss fight", "bigFont.fnt", 0.42f, {18, y + 7});
            text("Dodge lasers and blocks.", "chatFont.fnt", 0.6f, {18, y - 8});
            m_bossMenu = CCMenu::create();
            m_bossMenu->setPosition({0, 0});
            m_mainLayer->addChild(m_bossMenu);
            this->updateBoss();
            y -= 40;
            if (other) {
                auto toggler = Toggler::createWithStandardSprites(0.65f, [](Toggler*, bool on) { buildOptions().newBoss = on; });
                toggler->setAnchorPoint({0.5f, 0.5f});
                toggler->setPosition({30, y});
                toggler->setToggled(buildOptions().newBoss);
                toggler->setID("new-boss");
                m_mainLayer->addChild(toggler);
                text("New boss", "bigFont.fnt", 0.42f, {50, y + 7});
                text("Another one every time. Off = the boss of the theme.", "chatFont.fnt", 0.6f, {50, y - 8}, 168);
                auto seed = TextInput::create(100.f, "Random seed", "chatFont.fnt");
                seed->setCommonFilter(CommonFilter::Uint);
                seed->setMaxCharCount(6);
                seed->setScale(0.75f);
                seed->setPosition({264, y});
                seed->setID("boss-seed");
                if (int const n = buildOptions().bossSeed) seed->setString(std::to_string(n));
                seed->setCallback([](std::string const& value) { buildOptions().bossSeed = std::clamp(std::atoi(value.c_str()), 0, 999999); });
                m_mainLayer->addChild(seed);
                y -= 40;
            }
        }
        for (auto const& e : kExtras) {
            if (!online::allowed(e.feature)) continue;
            auto toggler = Toggler::createWithStandardSprites(0.65f, [&e](Toggler*, bool on) { buildOptions().*e.value = on; });
            toggler->setAnchorPoint({0.5f, 0.5f});
            toggler->setPosition({30, y});
            toggler->setToggled(buildOptions().*e.value);
            toggler->setID(e.id);
            m_mainLayer->addChild(toggler);
            auto name = CCLabelBMFont::create(e.name, "bigFont.fnt");
            name->setAnchorPoint({0, 0.5f});
            name->setScale(0.42f);
            name->setPosition({50, y + 7});
            m_mainLayer->addChild(name);
            auto about = CCLabelBMFont::create(e.about, "chatFont.fnt");
            about->setAnchorPoint({0, 0.5f});
            about->setPosition({50, y - 8});
            about->limitLabelWidth(256, 0.6f, 0.1f);
            m_mainLayer->addChild(about);
            y -= 40;
        }
        return true;
    }

    void ExtrasPopup::updateBoss() {
        m_bossMenu->removeAllChildren();
        constexpr std::array names {"Off", "At the end", "Whole level"};
        constexpr std::array places {150.f, 201.f, 271.f};
        for (int i = 0; i < 3; ++i) {
            auto sprite = ButtonSprite::create(names[i], "bigFont.fnt", buildOptions().boss == i ? "GJ_button_01.png" : "GJ_button_04.png", 0.6f);
            sprite->setScale(0.4f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(ExtrasPopup::onBoss));
            button->setTag(i);
            button->setID(fmt::format("boss-{}", i));
            button->setPosition({places[i], m_top});
            m_bossMenu->addChild(button);
        }
    }

    void ExtrasPopup::onBoss(CCObject* sender) {
        buildOptions().boss = sender->getTag();
        this->updateBoss();
    }
}
