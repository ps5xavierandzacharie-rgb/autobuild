#include "EffectsPopup.hpp"
#include "Language.hpp"
#include "Fit.hpp"
#include "BuildPopup.hpp"
#include "Effects.hpp"
#include "Compat.hpp"

using namespace geode::prelude;

namespace yfad {
    EffectsPopup* EffectsPopup::open() {
        auto popup = new EffectsPopup;
        if (!popup->init()) {
            delete popup;
            return nullptr;
        }
        popup->autorelease();
        popup->show();
        return popup;
    }

    bool EffectsPopup::init() {
        if (!Popup::init(420.f, 270.f)) return false;
        yfad::lang::attach(this);
        yfad::fitToScreen(this);
        this->setID("effects-popup"_spr);
        this->setTitle("Trigger Effects", "goldFont.fnt", 0.65f, 14.f);
        for (int on : {1, 0}) {
            auto sprite = ButtonSprite::create(on ? "All on" : "All off", "bigFont.fnt", on ? "GJ_button_01.png" : "GJ_button_06.png", 0.6f);
            sprite->setScale(0.5f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(EffectsPopup::onAll));
            button->setTag(on);
            button->setID(on ? "effects-on" : "effects-off");
            button->setPosition({on ? 180.f : 240.f, 19});
            m_buttonMenu->addChild(button);
        }
        this->fill();
        return true;
    }

    void EffectsPopup::fill() {
        if (m_list) m_list->removeFromParent();
        m_list = CCNode::create();
        m_mainLayer->addChild(m_list);
        for (int i = 0; i < kEffectCount; ++i) {
            float const x = 24.f + (i % 2) * 196, y = 229.f - (i / 2) * 29;
            auto toggler = Toggler::createWithStandardSprites(0.55f, [i](Toggler*, bool on) {
                auto& effects = buildOptions().effects;
                effects = on ? effects | 1u << i : effects & ~(1u << i);
            });
            toggler->setAnchorPoint({0.5f, 0.5f});
            toggler->setPosition({x, y});
            toggler->setToggled(buildOptions().effects >> i & 1);
            toggler->setID(fmt::format("effect-{}", kEffects[i].id));
            m_list->addChild(toggler);
            auto name = CCLabelBMFont::create(kEffects[i].name, "bigFont.fnt");
            name->setAnchorPoint({0, 0.5f});
            name->setScale(0.34f);
            name->setPosition({x + 14, y + 5});
            m_list->addChild(name);
            auto about = CCLabelBMFont::create(kEffects[i].about, "chatFont.fnt");
            about->setAnchorPoint({0, 0.5f});
            about->setPosition({x + 14, y - 7});
            about->limitLabelWidth(176, 0.5f, 0.1f);
            m_list->addChild(about);
        }
    }

    void EffectsPopup::onAll(CCObject* sender) {
        buildOptions().effects = sender->getTag() ? kAllEffects : 0;
        this->fill();
    }
}
