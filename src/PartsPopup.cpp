#include "PartsPopup.hpp"
#include "Language.hpp"
#include "Fit.hpp"
#include "BuildPopup.hpp"
#include "Textures.hpp"

using namespace geode::prelude;

namespace yfad {
namespace {
    struct Part { int id; char const* name; };
    constexpr int kColumns = 9;
    constexpr std::array<Part, 27> kParts {{
        {part::OrbYellow, "Yellow"}, {part::OrbPink, "Pink"}, {part::OrbRed, "Red"}, {part::OrbBlue, "Blue"}, {part::OrbGreen, "Green"},
        {part::OrbBlack, "Black"}, {part::OrbDash, "Dash"}, {part::OrbDashFlip, "Pink dash"}, {part::OrbSpider, "Spider"},
        {part::PadYellow, "Yellow pad"}, {part::PadPink, "Pink pad"}, {part::PadRed, "Red pad"}, {part::PadBlue, "Blue pad"}, {part::PadSpider, "Spider pad"},
        {part::GravityDown, "Gravity down"}, {part::GravityUp, "Gravity up"}, {part::GravityFlip, "Gravity flip"}, {part::Mini, "Mini"},
        {part::Dual, "Dual"}, {part::Mirror, "Mirror"}, {part::Teleport, "Teleport"}, {part::Slope, "Slopes"},
        {part::Speeds[4], "Slow"}, {part::Speeds[0], "1x speed"}, {part::Speeds[1], "2x speed"}, {part::Speeds[2], "3x speed"}, {part::Speeds[3], "4x speed"},
    }};
    constexpr std::array kModeNames {"Cube", "Ship", "Ball", "UFO", "Wave", "Robot", "Spider", "Swing"};

    /// Parts that a form never gets
    bool unused(int id, int mode) {
        auto const m = static_cast<Mode>(mode);
        bool const flies = m == Mode::Ship || m == Mode::Ufo || m == Mode::Swing;
        if (id == part::Slope || id == part::Mirror || std::find(part::Speeds.begin(), part::Speeds.end(), id) != part::Speeds.end()) return false;
        if (id == part::Dual) return m == Mode::Spider;
        if (m == Mode::Wave) return true;
        return id == part::Teleport && flies;
    }
}

    PartsPopup* PartsPopup::open() {
        auto popup = new PartsPopup;
        if (!popup->init()) {
            delete popup;
            return nullptr;
        }
        popup->autorelease();
        popup->show();
        return popup;
    }

    bool PartsPopup::init() {
        if (!Popup::init(430.f, 296.f)) return false;
        yfad::lang::attach(this);
        yfad::fitToScreen(this);
        this->setID("parts-popup"_spr);
        this->setTitle("Orbs, Pads and Portals", "goldFont.fnt", 0.65f, 14.f);
        for (int i = -1; i < kModeCount; ++i) {
            auto card = CCSprite::create();
            card->setContentSize({44, 18});
            auto back = NineSlice::create("square02b_001.png");
            back->setScale(0.3f);
            back->setContentSize(CCSize {43, 17} / 0.3f);
            back->setPosition({22, 9});
            card->addChild(back);
            auto name = CCLabelBMFont::create(i < 0 ? "All" : kModeNames[i], "bigFont.fnt");
            name->setPosition({22, 9.5f});
            name->limitLabelWidth(38, 0.32f, 0.05f);
            card->addChild(name);
            auto button = CCMenuItemSpriteExtra::create(card, this, menu_selector(PartsPopup::onMode));
            button->setTag(i);
            button->setID(i < 0 ? "mode-all" : fmt::format("mode-{}", i));
            button->setPosition({31.f + (i + 1) * 46, 258});
            m_buttonMenu->addChild(button);
            m_tabs.push_back(back);
        }
        for (auto const& p : kParts) {
            int const i = static_cast<int>(m_items.size());
            float const x = 31.f + (i % kColumns) * 46, y = 219.f - (i / kColumns) * 64;
            auto icon = textures::frame(ObjectToolbox::sharedState()->intKeyToFrame(p.id));
            auto size = icon->getContentSize();
            icon->setScale(std::min({26.f / size.width, 28.f / size.height, 1.f}));
            icon->setPosition({x, y + 8});
            m_mainLayer->addChild(icon);
            auto name = CCLabelBMFont::create(p.name, "bigFont.fnt");
            name->setPosition({x, y - 13});
            name->limitLabelWidth(43, 0.26f, 0.05f);
            m_mainLayer->addChild(name);
            auto toggler = Toggler::createWithStandardSprites(0.45f, [this, id = p.id](Toggler*, bool on) { this->change(id, on); });
            toggler->setAnchorPoint({0.5f, 0.5f});
            toggler->setPosition({x, y - 27});
            toggler->setID(fmt::format("part-{}", p.id));
            m_mainLayer->addChild(toggler);
            m_items.push_back({p.id, toggler, icon, name});
        }
        for (int on : {1, 0}) {
            auto sprite = ButtonSprite::create(on ? "All on" : "All off", "bigFont.fnt", on ? "GJ_button_01.png" : "GJ_button_06.png", 0.6f);
            sprite->setScale(0.5f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(PartsPopup::onAll));
            button->setTag(on);
            button->setID(on ? "all-on" : "all-off");
            button->setPosition({on ? 188.f : 248.f, 19});
            m_buttonMenu->addChild(button);
        }
        auto extra = [&](char const* name, CCPoint pos, bool& value, char const* id) {
            auto toggler = Toggler::createWithStandardSprites(0.5f, [&value](Toggler*, bool on) { value = on; });
            toggler->setAnchorPoint({0.5f, 0.5f});
            toggler->setPosition(pos);
            toggler->setToggled(value);
            toggler->setID(id);
            m_mainLayer->addChild(toggler);
            auto label = CCLabelBMFont::create(name, "bigFont.fnt");
            label->setAnchorPoint({0, 0.5f});
            label->setScale(0.32f);
            label->setPosition({pos.x + 12, pos.y});
            m_mainLayer->addChild(label);
        };
        extra("Ship Firework", {24, 19}, buildOptions().firework, "ship-firework");
        extra("Coins", {350, 19}, buildOptions().coins, "coins");
        this->refresh();
        return true;
    }

    void PartsPopup::refresh() {
        m_refreshing = true;
        auto const& off = buildOptions().off;
        for (int i = 0; i < static_cast<int>(m_tabs.size()); ++i) {
            m_tabs[i]->setColor(i == m_mode + 1 ? ccColor3B {40, 150, 60} : ccColor3B {0, 0, 0});
            m_tabs[i]->setOpacity(i == m_mode + 1 ? 255 : 110);
        }
        for (auto& item : m_items) {
            // "All" is on when at least one form uses it.
            bool on = false;
            for (int m = 0; m < kModeCount; ++m) if ((m_mode < 0 || m == m_mode) && !unused(item.id, m)) on |= !off[m].contains(item.id);
            bool const usable = m_mode < 0 || !unused(item.id, m_mode);
            item.toggler->setToggled(on);
            item.toggler->setVisible(usable);
            item.icon->setOpacity(usable ? 255 : 50);
            item.name->setOpacity(usable ? 255 : 50);
        }
        m_refreshing = false;
    }

    void PartsPopup::change(int id, bool on) {
        if (m_refreshing) return;
        for (int m = 0; m < kModeCount; ++m) {
            if (m_mode >= 0 && m != m_mode) continue;
            if (on) buildOptions().off[m].erase(id);
            else buildOptions().off[m].insert(id);
        }
    }

    void PartsPopup::onMode(CCObject* sender) {
        m_mode = sender->getTag();
        this->refresh();
    }

    void PartsPopup::onAll(CCObject* sender) {
        for (auto const& p : kParts) this->change(p.id, sender->getTag());
        this->refresh();
    }
}
