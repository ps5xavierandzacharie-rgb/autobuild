#include "ThemePopup.hpp"
#include "Language.hpp"
#include "Fit.hpp"
#include "Online.hpp"

using namespace geode::prelude;

namespace yfad {
    bool themeAllowed(int style) {
        return style < kNewStyles || online::allowed(style < kCommunityStyles ? online::Feature::Themes : style < kMoreStyles ? online::Feature::CommunityThemes : style < kRequestedStyles ? online::Feature::MoreThemes : online::Feature::RequestedThemes);
    }

    CCNode* themePicture(Palette const& palette, CCSize size) {
        auto node = CCNode::create();
        node->setContentSize(size);
        auto color = [&](Role role) { return palette.roles[static_cast<size_t>(role)]; };
        auto box = [&](RGB c, float x, float y, float w, float h) {
            auto layer = CCLayerColor::create({c.r, c.g, c.b, 255}, w * size.width, h * size.height);
            layer->setPosition({x * size.width, y * size.height});
            node->addChild(layer);
        };
        auto half = [](RGB c) { return RGB {static_cast<uint8_t>(c.r / 2), static_cast<uint8_t>(c.g / 2), static_cast<uint8_t>(c.b / 2)}; };
        box(half(palette.sky), 0, 0.75f, 1, 0.25f);
        box(palette.sky, 0, 0, 1, 0.76f);
        for (auto [x, w, h] : {std::array {0.04f, 0.13f, 0.5f}, {0.2f, 0.1f, 0.66f}, {0.5f, 0.12f, 0.44f}, {0.66f, 0.09f, 0.7f}, {0.86f, 0.1f, 0.55f}}) box(color(Role::BgA), x, 0, w, h);
        box(palette.ground, 0, 0, 1, 0.2f);
        box(color(Role::Line), 0, 0.19f, 1, 0.025f);
        // Blocks with their outline and a tile inside
        float const line = 1.2f / size.width, high = 1.2f / size.height;
        for (auto [x, w, h] : {std::array {0.1f, 0.2f, 0.26f}, {0.3f, 0.14f, 0.45f}, {0.62f, 0.26f, 0.33f}}) {
            box(color(Role::Line), x, 0.2f, w, h);
            box(color(Role::Fill), x + line, 0.2f, w - 2 * line, h - high);
            box(color(Role::Tile), x + w * 0.25f, 0.2f + h * 0.2f, w * 0.5f, h * 0.45f);
        }
        box(color(Role::Detail), 0.16f, 0.46f, 0.03f, 0.12f);
        box(color(Role::Accent), 0.72f, 0.53f, 0.05f, 0.09f);
        box(color(Role::Glow), 0.48f, 0.72f, 0.04f, 0.07f);
        return node;
    }

    ThemePopup* ThemePopup::open(Options options, Done done) {
        auto popup = new ThemePopup;
        if (!popup->init(std::move(options), std::move(done))) {
            delete popup;
            return nullptr;
        }
        popup->autorelease();
        popup->show();
        return popup;
    }

    bool ThemePopup::init(Options options, Done done) {
        if (!Popup::init(440.f, 272.f)) return false;
        yfad::lang::attach(this);
        yfad::fitToScreen(this);
        m_options = std::move(options);
        m_chosen = std::move(done);
        this->setID("theme-popup"_spr);
        this->setTitle(m_options.title, "goldFont.fnt", 0.65f, 14.f);
        auto input = TextInput::create(250.f, "Search: water, snow, dark...", "chatFont.fnt");
        input->setCommonFilter(CommonFilter::Any);
        input->setMaxCharCount(24);
        input->setPosition({220, 234});
        input->setScale(0.85f);
        input->setID("search");
        input->setCallback([this](std::string const& value) { m_page = 0, m_wanted = value, this->search(value); });
        m_mainLayer->addChild(input);
        m_grid = CCMenu::create();
        m_grid->setPosition({0, 0});
        m_grid->setContentSize({440, 272});
        m_grid->setID("themes");
        m_mainLayer->addChild(m_grid);
        for (int step : {-1, 1}) {
            auto sprite = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
            sprite->setFlipX(step > 0);
            sprite->setScale(0.7f);
            m_arrows[step > 0] = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(ThemePopup::onPage));
            m_arrows[step > 0]->setTag(step);
            m_arrows[step > 0]->setID(step > 0 ? "next-page" : "previous-page");
        }
        auto arrows = CCMenu::create();
        arrows->setPosition({0, 0});
        m_arrows[0]->setPosition({52, 234}), m_arrows[1]->setPosition({388, 234});
        arrows->addChild(m_arrows[0]), arrows->addChild(m_arrows[1]);
        m_mainLayer->addChild(arrows);
        m_pages = CCLabelBMFont::create("", "bigFont.fnt");
        m_pages->setScale(0.35f);
        m_pages->setPosition({358, 234});
        m_mainLayer->addChild(m_pages);
        m_empty = CCLabelBMFont::create("No theme found", "bigFont.fnt");
        m_empty->setScale(0.45f);
        m_empty->setPosition({220, 130});
        m_mainLayer->addChild(m_empty);
        if (!m_options.about.empty()) {
            auto about = CCLabelBMFont::create(m_options.about.c_str(), "chatFont.fnt");
            about->limitLabelWidth(400, 0.55f, 0.1f);
            about->setPosition({220, 13});
            m_mainLayer->addChild(about);
        }
        if (m_options.current >= 0) {  // start at the page with the theme that is on now
            int before = m_options.none.empty() ? 0 : 1;
            for (int i = 0; i < m_options.current; ++i) before += themeAllowed(i);
            m_page = before / 20;
        }
        this->search("");
        return true;
    }

    void ThemePopup::search(std::string const& value) {
        constexpr float kW = 82, kH = 48;
        auto lower = [](std::string s) {
            for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return s;
        };
        std::string wanted = lower(value);
        string::trimIP(wanted);
        m_grid->removeAllChildren();
        constexpr int kOnPage = 20;
        int found = 0;
        for (int i = m_options.none.empty() ? 0 : -1; i < kBuiltinStyles; ++i) {
            if (i >= 0 && !themeAllowed(i)) continue;
            std::string const name = i < 0 ? m_options.none : builtinStyles()[i].name;
            if (lower(name + " " + (i < 0 ? "" : builtinStyles()[i].description)).find(wanted) == std::string::npos) continue;
            int const shown = found++ - m_page * kOnPage;
            if (shown < 0 || shown >= kOnPage) continue;
            auto card = CCSprite::create();
            card->setContentSize({kW - 4, kH - 4});
            auto back = NineSlice::create("square02b_001.png");
            back->setScale(0.35f);
            back->setContentSize(card->getContentSize() / 0.35f);
            back->setPosition(card->getContentSize() / 2);
            back->setColor(i == m_options.current ? ccColor3B {60, 160, 255} : ccColor3B {50, 28, 14});
            card->addChild(back);
            if (i >= 0) {
                auto picture = themePicture(builtinStyles()[i].palette, {kW - 12, 25});
                picture->setPosition({4, 4});
                card->addChild(picture);
            }
            auto label = CCLabelBMFont::create(name.c_str(), "bigFont.fnt");
            label->setPosition({(kW - 4) / 2, i < 0 ? (kH - 4) / 2 : kH - 11.5f});
            label->limitLabelWidth(kW - 12, 0.34f, 0.05f);
            card->addChild(label);
            auto button = CCMenuItemSpriteExtra::create(card, this, menu_selector(ThemePopup::onTheme));
            button->m_scaleMultiplier = 1.06f;
            button->setTag(i);
            button->setID(fmt::format("style-{}", i));
            button->setPosition({56.f + (shown % 5) * kW, 193.f - (shown / 5) * kH});
            m_grid->addChild(button);
        }
        m_empty->setVisible(!found);
        int const pages = (found + kOnPage - 1) / kOnPage;
        m_arrows[0]->setVisible(m_page > 0);
        m_arrows[1]->setVisible(m_page + 1 < pages);
        m_pages->setVisible(pages > 1);
        m_pages->setString(fmt::format("{}/{}", m_page + 1, pages).c_str());
    }

    void ThemePopup::onPage(CCObject* sender) {
        m_page += sender->getTag();
        this->search(m_wanted);
    }

    void ThemePopup::onTheme(CCObject* sender) {
        auto done = std::move(m_chosen);
        int const style = sender->getTag();
        this->onClose(nullptr);
        if (done) done(style);
    }
}
