#include "DecoratorPopup.hpp"
#include "Language.hpp"
#include "Fit.hpp"
#include "Stepper.hpp"
#include "Textures.hpp"
#include "BackupManager.hpp"
#include "BuildPopup.hpp"
#include "DecoBlock.hpp"
#include "MusicSelector.hpp"
#include "Online.hpp"
#include "PlatformerPopup.hpp"
#include "PresetStorage.hpp"
#include "PreviewSystem.hpp"
#include "ThemePopup.hpp"
#include <random>

using namespace geode::prelude;

namespace yfad {
    static constexpr float kWidth = 520.f, kHeight = 296.f;
    static constexpr char const* kBarID = "yf.auto-decorator/preview-bar";

    // -------------------------------------------------------------------- saved settings
    GenerationConfig& currentConfig() {
        static GenerationConfig config = GenerationConfig::forStyle(0);
        return config;
    }

    void loadCurrentConfig() {
        auto saved = Mod::get()->getSavedValue<matjson::Value>("config");
        if (auto config = presets::fromJson(saved); config.isOk()) {
            auto& current = currentConfig() = config.unwrap();
            current.custom = saved["custom"].asBool().unwrapOr(false);
            // A style that is no longer there makes way for the one that replaces it.
            if (!current.custom && saved["base-style"].asString().unwrapOr("") != current.styleDef().key) {
                current.palette = current.styleDef().palette;
                current.name = current.styleDef().name;
            }
            // Version 1.0 stored this as off by default.
            if (saved["format"].asInt().unwrapOr(1) < 2) {
                current.levelColors = true;
                current.background = std::max(current.background, 70.f);
            }
        } else {
            currentConfig().seed = std::random_device {}() % 1000000000;
        }
    }

    void storeCurrentConfig() {
        auto json = presets::toJson(currentConfig());
        json["custom"] = currentConfig().custom;
        json["format"] = 2;
        Mod::get()->setSavedValue("config", json);
    }

    static ccColor3B toCC(RGB c) { return {c.r, c.g, c.b}; }

    static void fit(CCLabelBMFont* label, float width, float scale) { label->limitLabelWidth(width, scale, 0.1f); }

    static CCLabelBMFont* text(CCNode* parent, char const* value, CCPoint pos, float scale, char const* font = "bigFont.fnt", CCPoint anchor = {0, 0.5f}) {
        auto label = CCLabelBMFont::create(value, font);
        label->setScale(scale);
        label->setAnchorPoint(anchor);
        label->setPosition(pos);
        parent->addChild(label);
        return label;
    }

    static NineSlice* panel(CCNode* parent, CCRect area) {
        auto bg = NineSlice::create("square02b_001.png");
        bg->setScale(0.5f);
        bg->setContentSize(area.size * 2.f);
        bg->setColor({0, 0, 0});
        bg->setOpacity(75);
        bg->setPosition({area.getMidX(), area.getMidY()});
        parent->addChild(bg, -1);
        return bg;
    }

    // -------------------------------------------------------------------- name input
    class NamePopup : public Popup {
        TextInput* m_input = nullptr;
        std::function<void(std::string)> m_done;

        bool init(std::string const& name, std::function<void(std::string)> done) {
            if (!Popup::init(260.f, 120.f)) return false;
            yfad::lang::attach(this);
        yfad::fitToScreen(this);
            m_done = std::move(done);
            this->setTitle("Save Preset");
            m_input = TextInput::create(200.f, "Preset name");
            m_input->setCommonFilter(CommonFilter::Name);
            m_input->setMaxCharCount(24);
            m_input->setString(name);
            m_input->setPosition({130.f, 66.f});
            m_mainLayer->addChild(m_input);
            auto save = CCMenuItemSpriteExtra::create(ButtonSprite::create("Save", "goldFont.fnt", "GJ_button_01.png", 0.8f), this, menu_selector(NamePopup::onSave));
            save->setPosition({130.f, 27.f});
            m_buttonMenu->addChild(save);
            return true;
        }
        void onSave(CCObject*) {
            std::string name = m_input->getString();
            string::trimIP(name);
            if (name.empty()) return;
            auto done = std::move(m_done);
            this->onClose(nullptr);
            done(name);
        }
    public:
        static void open(std::string const& name, std::function<void(std::string)> done) {
            auto popup = new NamePopup;
            if (popup->init(name, std::move(done))) {
                popup->autorelease();
                popup->show();
            } else delete popup;
        }
    };

    // -------------------------------------------------------------------- preset list
    class PresetPopup : public Popup {
        std::vector<GenerationConfig> m_presets;
        std::function<void(GenerationConfig const&)> m_pick;
        CCNode* m_list = nullptr;

        bool init(std::function<void(GenerationConfig const&)> pick) {
            if (!Popup::init(340.f, 240.f)) return false;
            yfad::lang::attach(this);
        yfad::fitToScreen(this);
            m_pick = std::move(pick);
            this->setTitle("Custom Presets");
            panel(m_mainLayer, {20, 20, 300, 180});
            this->fill();
            return true;
        }
        void fill() {
            if (m_list) m_list->removeFromParent();
            m_presets = presets::list();
            auto scroll = ScrollLayer::create({300, 176});
            scroll->ignoreAnchorPointForPosition(false);
            scroll->setAnchorPoint({0, 0});
            scroll->setPosition({20, 22});
            m_list = scroll;
            m_mainLayer->addChild(scroll);

            constexpr float row = 30.f;
            auto content = scroll->m_contentLayer;
            float height = std::max(176.f, m_presets.size() * row);
            content->setContentSize({300, height});
            if (m_presets.empty()) {
                text(content, "No presets yet. Use Save Preset to make one.", {150, height / 2}, 0.6f, "chatFont.fnt", {0.5f, 0.5f});
            }
            auto menu = CCMenu::create();
            menu->setPosition({0, 0});
            menu->setContentSize({300, height});
            content->addChild(menu);
            for (size_t i = 0; i < m_presets.size(); ++i) {
                auto const& p = m_presets[i];
                float y = height - (i + 0.5f) * row;
                fit(text(content, p.name.c_str(), {8, y + 5}, 0.45f), 120, 0.45f);
                text(content, p.styleDef().name.c_str(), {8, y - 8}, 0.5f, "chatFont.fnt")->setOpacity(150);
                for (int c = 0; c < 5; ++c) {
                    auto swatch = yfad::textures::frame("whiteSquare60_001.png");
                    if (!swatch) break;
                    swatch->setScale(12.f / swatch->getContentSize().width);
                    swatch->setColor(toCC(p.palette.roles[c]));
                    swatch->setPosition({140.f + c * 13, y});
                    content->addChild(swatch);
                }
                auto load = CCMenuItemSpriteExtra::create(ButtonSprite::create("Load", "goldFont.fnt", "GJ_button_01.png", 0.6f), this, menu_selector(PresetPopup::onLoad));
                load->setTag(static_cast<int>(i));
                load->setPosition({235, y});
                load->getNormalImage()->setScale(0.6f);
                menu->addChild(load);
                auto del = CCMenuItemSpriteExtra::create(ButtonSprite::create("X", "bigFont.fnt", "GJ_button_06.png", 0.6f), this, menu_selector(PresetPopup::onDelete));
                del->setTag(static_cast<int>(i));
                del->setPosition({280, y});
                del->getNormalImage()->setScale(0.6f);
                menu->addChild(del);
            }
            scroll->moveToTop();
        }
        void onLoad(CCObject* sender) {
            auto preset = m_presets.at(sender->getTag());
            auto pick = std::move(m_pick);
            this->onClose(nullptr);
            pick(preset);
        }
        void onDelete(CCObject* sender) {
            auto name = m_presets.at(sender->getTag()).name;
            createQuickPopup("Delete Preset", fmt::format("Delete <cy>{}</c>?", name), "Cancel", "Delete",
                [self = WeakRef<PresetPopup>(this), name](auto, bool yes) {
                    auto popup = self.lock();
                    if (!yes || !popup) return;
                    presets::remove(name);
                    popup->fill();
                });
        }
    public:
        static void open(std::function<void(GenerationConfig const&)> pick) {
            auto popup = new PresetPopup;
            if (popup->init(std::move(pick))) {
                popup->autorelease();
                popup->show();
            } else delete popup;
        }
    };

    // -------------------------------------------------------------------- object preferences
    class ObjectsPopup : public Popup {
        static constexpr int kCols = 9, kRows = 4;
        std::vector<int> m_ids;
        std::set<int> m_disabled;
        std::function<void(std::set<int> const&)> m_done;
        CCMenu* m_grid = nullptr;
        CCLabelBMFont* m_pageLabel = nullptr;
        int m_page = 0;

        bool init(GenerationConfig const& config, std::function<void(std::set<int> const&)> done) {
            if (!Popup::init(400.f, 240.f)) return false;
            yfad::lang::attach(this);
        yfad::fitToScreen(this);
            m_done = std::move(done);
            m_disabled = config.disabledObjects;
            this->setTitle("Objects of this style");
            for (auto const& o : DecorationDatabase::get().all()) {
                // The scenery is drawn from its own shapes, a switch for these would do nothing.
                if (o.category == Category::Skyline || o.category == Category::BgLarge) continue;
                bool core = o.category == Category::Block || o.category == Category::Slope || o.category == Category::Gradient || o.category == Category::Orb;
                if (!core && (o.styles >> config.style & 1) && !ranges::contains(m_ids, o.id)) m_ids.push_back(o.id);
            }
            panel(m_mainLayer, {20, 36, 360, 168});
            text(m_mainLayer, "Click an object to turn it on or off.", {200, 24}, 0.6f, "chatFont.fnt", {0.5f, 0.5f});
            m_pageLabel = text(m_mainLayer, "", {330, 24}, 0.35f, "bigFont.fnt", {0.5f, 0.5f});
            for (int dir : {-1, 1}) {
                auto arrow = yfad::textures::frame("GJ_arrow_03_001.png");
                arrow->setScale(0.6f);
                arrow->setFlipX(dir > 0);
                auto button = CCMenuItemSpriteExtra::create(arrow, this, menu_selector(ObjectsPopup::onPage));
                button->setTag(dir);
                button->setPosition({dir < 0 ? 8.f : 392.f, 120});
                m_buttonMenu->addChild(button);
            }
            this->fill();
            return true;
        }
        int pages() const { return std::max(1, (static_cast<int>(m_ids.size()) + kCols * kRows - 1) / (kCols * kRows)); }
        void fill() {
            if (m_grid) m_grid->removeFromParent();
            m_grid = CCMenu::create();
            m_grid->setPosition({20, 36});
            m_mainLayer->addChild(m_grid);
            m_pageLabel->setString(fmt::format("{}/{}", m_page + 1, pages()).c_str());
            for (int i = 0; i < kCols * kRows && m_page * kCols * kRows + i < static_cast<int>(m_ids.size()); ++i) {
                int id = m_ids[m_page * kCols * kRows + i];
                auto node = CCSprite::create("square02b_small.png");
                if (!node) node = CCSprite::create();
                auto holder = CCSprite::create();
                holder->setContentSize({36, 38});
                auto sprite = yfad::textures::frame(ObjectToolbox::sharedState()->intKeyToFrame(id));
                if (sprite) {
                    auto size = sprite->getContentSize();
                    sprite->setScale(std::min(1.2f, 30.f / std::max(size.width, size.height)));
                    sprite->setPosition({18, 19});
                    bool off = m_disabled.contains(id);
                    sprite->setOpacity(off ? 60 : 255);
                    sprite->setColor(off ? ccColor3B {255, 60, 60} : ccColor3B {255, 255, 255});
                    holder->addChild(sprite);
                }
                auto button = CCMenuItemSpriteExtra::create(holder, this, menu_selector(ObjectsPopup::onToggle));
                button->setTag(id);
                button->setPosition({20.f + (i % kCols) * 40, 147.f - (i / kCols) * 42});
                m_grid->addChild(button);
            }
        }
        void onPage(CCObject* sender) {
            m_page = (m_page + sender->getTag() + pages()) % pages();
            this->fill();
        }
        void onToggle(CCObject* sender) {
            int id = sender->getTag();
            if (!m_disabled.erase(id)) m_disabled.insert(id);
            this->fill();
        }
        void onClose(CCObject* sender) override {
            if (m_done) m_done(m_disabled);
            Popup::onClose(sender);
        }
    public:
        static void open(GenerationConfig const& config, std::function<void(std::set<int> const&)> done) {
            auto popup = new ObjectsPopup;
            if (popup->init(config, std::move(done))) {
                popup->autorelease();
                popup->show();
            } else delete popup;
        }
    };

    // -------------------------------------------------------------------- main menu
    DecoratorPopup* DecoratorPopup::open(LevelEditorLayer* layer) {
        if (!layer || GenerationJob::isBusy()) return nullptr;
        if (editor::isPlaytesting(layer)) {
            Notification::create(yfad::lang::tr("Stop the playtest first"), NotificationIcon::Warning)->show();
            return nullptr;
        }
        PreviewBar::hide();
        PreviewSystem::clear();
        auto popup = new DecoratorPopup;
        if (!popup->init(layer)) {
            delete popup;
            return nullptr;
        }
        popup->autorelease();
        popup->show();
        return popup;
    }

    bool DecoratorPopup::init(LevelEditorLayer* layer) {
        if (!Popup::init(kWidth, kHeight)) return false;
        yfad::lang::attach(this);
        yfad::fitToScreen(this);
        m_editor = layer;
        this->setID("decorator-popup"_spr);
        this->setTitle("Autobuild", "goldFont.fnt", 0.65f, 15.f);
        this->buildStyles();
        this->buildSettings();
        this->buildActions();
        this->refresh();
        this->setStatus("Pick a theme and press Generate, or start with Build Level.");
        return true;
    }

    void DecoratorPopup::buildStyles() {
        panel(m_mainLayer, {12, 84, 262, 186});
        m_styleMenu = CCMenu::create();
        m_styleMenu->setPosition({12, 84});
        m_styleMenu->setContentSize({262, 186});
        m_mainLayer->addChild(m_styleMenu);

        m_styleName = text(m_mainLayer, "", {143, 257}, 0.6f, "goldFont.fnt", {0.5f, 0.5f});
        m_styleInfo = text(m_mainLayer, "", {143, 241}, 0.55f, "chatFont.fnt", {0.5f, 0.5f});
        for (int dir : {-1, 1}) {
            auto arrow = textures::frame("GJ_arrow_03_001.png");
            arrow->setScale(0.7f);
            arrow->setFlipX(dir > 0);
            auto button = CCMenuItemSpriteExtra::create(arrow, this, menu_selector(DecoratorPopup::onNextStyle));
            button->setTag(dir);
            button->setID(dir < 0 ? "previous-theme" : "next-theme");
            button->setPosition({131.f + dir * 113, 107});
            m_styleMenu->addChild(button);
        }
        auto add = [&](char const* name, char const* bg, float x, SEL_MenuHandler callback, char const* id) {
            auto sprite = ButtonSprite::create(name, "bigFont.fnt", bg, 0.7f);
            sprite->setScale(0.6f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, callback);
            button->setPosition({x, 38});
            button->setID(id);
            m_styleMenu->addChild(button);
        };
        add("Search Themes", "GJ_button_01.png", 131, menu_selector(DecoratorPopup::onSearchThemes), "search-themes");
    }

    // What the colours of the palette are for; the last two are the sky and the ground of the level.
    static constexpr std::array kColourNames {"Blocks", "Tiles", "Lines", "Detail", "Accent", "Glow", "Scenery", "Haze", "Sky", "Ground"};
    static constexpr std::array kColourInfo {"inside of blocks and spikes", "tiles inside the blocks", "lines around blocks and spikes", "small details and lights", "eye-catchers",
        "glow around blocks", "shapes in the background", "mist in the background", "the sky", "the ground"};

    void DecoratorPopup::rebuildSwatches() {
        if (m_swatches) m_swatches->removeFromParent();
        m_swatches = CCMenu::create();
        m_swatches->setPosition({0, 0});
        m_mainLayer->addChild(m_swatches);
        auto const& palette = currentConfig().palette;
        text(m_swatches, "Colors", {20, 91}, 0.28f);
        for (int i = 0; i < kPaletteRoles + 2; ++i) {
            RGB color = i < kPaletteRoles ? palette.roles[i] : i == kPaletteRoles ? palette.sky : palette.ground;
            auto box = CCSprite::create();
            // Bigger than it looks, so a finger hits it too
            box->setContentSize({20, 17});
            auto border = CCLayerColor::create({255, 255, 255, 160}, 15, 11);
            border->setPosition({2.5f, 3});
            auto inner = CCLayerColor::create({color.r, color.g, color.b, 255}, 13, 9);
            inner->setPosition({3.5f, 4});
            box->addChild(border);
            box->addChild(inner);
            auto button = CCMenuItemSpriteExtra::create(box, this, menu_selector(DecoratorPopup::onColor));
            button->setTag(i);
            float const x = 76.f + i * 21;
            button->setPosition({x, 93.5f});
            m_swatches->addChild(button);
            text(m_swatches, kColourNames[i], {x, 82}, 0.45f, "chatFont.fnt", {0.5f, 0.5f})->limitLabelWidth(20.5f, 0.45f, 0.1f);
        }
    }

    void DecoratorPopup::buildSettings() {
        panel(m_mainLayer, {282, 84, 226, 186});
        auto add = [&](char const* name, float GenerationConfig::* member, float y) {
            text(m_mainLayer, name, {290, y}, 0.32f);
            auto value = text(m_mainLayer, "", {502, y}, 0.32f, "bigFont.fnt", {1, 0.5f});
            std::function<void(float)> apply = [member, value](float v) {
                currentConfig().*member = std::round(v);
                value->setString(fmt::format("{:.0f}%", v).c_str());
            };
            auto slider = SliderNode::create([apply](SliderNode*, float v) { apply(v); });
            slider->setMin(0);
            slider->setMax(100);
            slider->setSnapStep(1);
            slider->setContentSize({70, 10});
            slider->setAnchorPoint({0.5f, 0.5f});
            slider->setPosition({423, y});
            slider->setUserObject("value"_spr, value);
            slider->setID(name);
            m_mainLayer->addChild(slider);
            m_sliders.emplace_back(slider, member);
            yfad::addSteps(m_mainLayer, slider, 5, apply);
        };
        bool noHitbox = online::allowed(online::Feature::NoHitbox), chooseLayer = online::allowed(online::Feature::DecoLayer);
        bool extraRow = noHitbox || chooseLayer;
        float step = extraRow ? 19.f : 22.f;
        add("Density", &GenerationConfig::density, 258);
        add("Detail Level", &GenerationConfig::detail, 258 - step);
        add("Glow Amount", &GenerationConfig::glow, 258 - step * 2);
        add("Background", &GenerationConfig::background, 258 - step * 3);
        add("Randomness", &GenerationConfig::randomness, 258 - step * 4);

        auto toggle = [&](char const* name, float x, float y, bool GenerationConfig::* member) {
            auto toggler = Toggler::createWithStandardSprites(0.55f, [member](Toggler*, bool on) { currentConfig().*member = on; });
            toggler->setAnchorPoint({0.5f, 0.5f});
            toggler->setPosition({x, y});
            m_mainLayer->addChild(toggler);
            text(m_mainLayer, name, {x + 12, y}, 0.32f);
            return toggler;
        };
        m_symmetry = toggle("Symmetry", 299, extraRow ? 162 : 147, &GenerationConfig::symmetry);
        bool const spikes = online::allowed(online::Feature::NewBuilder);
        m_levelColors = toggle("Full sky", spikes ? 377 : 399, extraRow ? 162 : 147, &GenerationConfig::levelColors);
        m_symmetry->setID("symmetry");
        m_levelColors->setID("recolor");

        if (spikes) {
            m_spikes = toggle("Spikes", 448, extraRow ? 162 : 147, &GenerationConfig::spikes);
            m_spikes->setID("spikes");
        }
        if (noHitbox) {
            m_noHitbox = toggle("No hitbox", 299, 141, &GenerationConfig::noHitbox);
            m_noHitbox->setID("no-hitbox");
        }
        if (chooseLayer) {
            auto number = [&](char const* name, float x, int GenerationConfig::* value, char const* id) {
                text(m_mainLayer, name, {x, 141}, 0.28f);
                auto input = TextInput::create(46.f, "0", "chatFont.fnt");
                input->setCommonFilter(CommonFilter::Uint);
                input->setMaxCharCount(3);
                input->setScale(0.65f);
                input->setPosition({x + 47, 141});
                input->setID(id);
                input->setCallback([value](std::string const& text) { currentConfig().*value = std::atoi(text.c_str()); });
                m_mainLayer->addChild(input);
                return input;
            };
            m_layer = number("Layer", 372, &GenerationConfig::editorLayer, "layer");
            m_backLayer = number("BG lay", 438, &GenerationConfig::backgroundLayer, "background-layer");
        }

        text(m_mainLayer, "Seed", {290, 119}, 0.32f);
        m_seed = TextInput::create(96.f, "Seed", "chatFont.fnt");
        m_seed->setCommonFilter(CommonFilter::Uint);
        m_seed->setMaxCharCount(15);
        m_seed->setScale(0.75f);
        m_seed->setPosition({364, 119});
        m_seed->setCallback([](std::string const& value) { currentConfig().seed = std::strtoull(value.c_str(), nullptr, 10); });
        m_mainLayer->addChild(m_seed);

        auto smallButton = [&](char const* label, char const* bg, float x, float y, SEL_MenuHandler callback, char const* id) {
            auto sprite = ButtonSprite::create(label, "bigFont.fnt", bg, 0.6f);
            sprite->setScale(0.5f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, callback);
            button->setPosition({x, y});
            button->setID(id);
            m_styleMenu->addChild(button);
        };
        smallButton("New Seed", "GJ_button_05.png", 452 - 12, 119 - 84, menu_selector(DecoratorPopup::onNewSeed), "new-seed");
        smallButton("Objects", "GJ_button_04.png", 323 - 12, 97 - 84, menu_selector(DecoratorPopup::onObjects), "objects");
        smallButton("Presets", "GJ_button_04.png", 393 - 12, 97 - 84, menu_selector(DecoratorPopup::onCustom), "presets");
        smallButton("Backups", "GJ_button_04.png", 463 - 12, 97 - 84, menu_selector(DecoratorPopup::onBackups), "backups");
    }

    void DecoratorPopup::buildActions() {
        m_status = text(m_mainLayer, "", {kWidth / 2, 73}, 0.6f, "chatFont.fnt", {0.5f, 0.5f});
        #if __has_include(<Geode/ui/Toggler.hpp>)
        m_progress = ProgressBar::create(ProgressBar::Style::Solid);
#else
        m_progress = ProgressBar::create(ProgressBarStyle::Solid);
#endif
        m_progress->setAnchorPoint({0.5f, 0.5f});
        m_progress->setPosition({kWidth / 2, 59});
        m_progress->setVisible(false);
        m_mainLayer->addChild(m_progress);

        m_actions = CCMenu::create();
        m_actions->setPosition({0, 0});
        m_mainLayer->addChild(m_actions);
        auto add = [&](char const* label, char const* bg, float x, float y, float width, SEL_MenuHandler callback, char const* id) {
            auto sprite = ButtonSprite::create(label, static_cast<int>(width / 0.6f), true, "goldFont.fnt", bg, 28.f, 0.7f);
            sprite->setScale(0.6f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, callback);
            button->setPosition({x, y});
            button->setID(id);
            m_actions->addChild(button);
        };
        add("Analyze", "GJ_button_02.png", 68, 42, 88, menu_selector(DecoratorPopup::onAnalyze), "analyze");
        add("Preview", "GJ_button_02.png", 68, 18, 88, menu_selector(DecoratorPopup::onPreview), "preview");
        add("Generate Decoration", "GJ_button_01.png", 210, 42, 162, menu_selector(DecoratorPopup::onGenerate), "generate");
        if (online::allowed(online::Feature::OnlyBackground)) {
            add("Regenerate", "GJ_button_01.png", 168, 18, 78, menu_selector(DecoratorPopup::onRegenerate), "regenerate");
            add("Only Background", "GJ_button_02.png", 252, 18, 78, menu_selector(DecoratorPopup::onOnlyBackground), "only-background");
        } else add("Regenerate", "GJ_button_01.png", 210, 18, 162, menu_selector(DecoratorPopup::onRegenerate), "regenerate");
        add("Undo Decoration", "GJ_button_03.png", 368, 42, 122, menu_selector(DecoratorPopup::onUndo), "undo");
        add("Remove Generated", "GJ_button_06.png", 368, 18, 122, menu_selector(DecoratorPopup::onRemove), "remove");
        bool decoBlocks = online::allowed(online::Feature::DecoBlock);
        if (decoBlocks) add("Deco Style", "GJ_button_02.png", 472, 42, 64, menu_selector(DecoratorPopup::onDecoStyle), "deco-style");
        add("Save Preset", "GJ_button_04.png", 472, decoBlocks ? 18 : 30, 64, menu_selector(DecoratorPopup::onSavePreset), "save-preset");
        if (online::allowed(online::Feature::BuildLevel)) add("Build Level", "GJ_button_01.png", 455, 281, 100, menu_selector(DecoratorPopup::onBuild), "build-level");
        if (online::allowed(online::Feature::AutoMusic)) add("Auto Music", "GJ_button_02.png", 84, 281, 88, menu_selector(DecoratorPopup::onMusic), "auto-music");
    }

    void DecoratorPopup::refresh() {
        auto const& c = currentConfig();
        for (auto& [slider, member] : m_sliders) {
            slider->setValue(c.*member);
            if (auto label = typeinfo_cast<CCLabelBMFont*>(slider->getUserObject("value"_spr))) {
                label->setString(fmt::format("{:.0f}%", c.*member).c_str());
            }
        }
        m_symmetry->setToggled(c.symmetry);
        m_levelColors->setToggled(c.levelColors);
        if (m_noHitbox) m_noHitbox->setToggled(c.noHitbox);
        if (m_spikes) m_spikes->setToggled(c.spikes);
        if (m_layer) m_layer->setString(std::to_string(c.editorLayer));
        if (m_backLayer) m_backLayer->setString(std::to_string(c.backgroundLayer));
        m_seed->setString(std::to_string(c.seed));
        if (m_picture) m_picture->removeFromParent();
        m_picture = themePicture(c.palette, {184, 84});
        m_picture->setPosition({51, 148});
        m_picture->setID("theme-picture");
        m_mainLayer->addChild(m_picture);
        m_styleName->setString(c.custom ? fmt::format("{} (based on {})", c.name, c.styleDef().name).c_str() : c.styleDef().name.c_str());
        fit(m_styleName, 245, 0.6f);
        m_styleInfo->setString(c.styleDef().description.c_str());
        fit(m_styleInfo, 245, 0.55f);
        this->rebuildSwatches();
    }

    void DecoratorPopup::selectStyle(int index) {
        // Sliders, symmetry and seed stay as they are; the style brings palette and objects.
        auto& c = currentConfig();
        auto fresh = GenerationConfig::forStyle(index);
        c.style = fresh.style;
        c.palette = fresh.palette;
        c.name = fresh.name;
        c.custom = false;
        c.disabledObjects.clear();
        this->refresh();
    }

    void DecoratorPopup::makeCustom() {
        auto& c = currentConfig();
        if (!c.custom) {
            c.custom = true;
            c.name = "My " + c.styleDef().name;
        }
        this->refresh();
    }

    void DecoratorPopup::setStatus(std::string const& value, ccColor3B color) {
        m_status->setString(value.c_str());
        m_status->setColor(color);
        fit(m_status, kWidth - 40, 0.6f);
    }

    void DecoratorPopup::setBusy(bool busy) {
        m_busy = busy;
        m_actions->setEnabled(!busy);
        m_styleMenu->setEnabled(!busy);
        m_swatches->setEnabled(!busy);
        m_closeBtn->setVisible(!busy);
        m_progress->setVisible(busy);
        if (busy) m_progress->updateProgress(0);
    }

    void DecoratorPopup::onNextStyle(CCObject* sender) {
        int style = currentConfig().style;
        do style = (style + sender->getTag() + kBuiltinStyles) % kBuiltinStyles; while (!themeAllowed(style));
        this->selectStyle(style);
    }

    void DecoratorPopup::onSearchThemes(CCObject*) {
        ThemePopup::Options options;
        options.current = currentConfig().custom ? -1 : currentConfig().style;
        ThemePopup::open(options, [self = Ref<DecoratorPopup>(this)](int style) { self->selectStyle(style); });
    }

    void DecoratorPopup::onCustom(CCObject*) {
        PresetPopup::open([self = Ref<DecoratorPopup>(this)](GenerationConfig const& preset) {
            currentConfig() = preset;
            self->refresh();
            self->setStatus("Loaded preset " + preset.name + ".");
        });
    }

    void DecoratorPopup::onColor(CCObject* sender) {
        int index = sender->getTag();
        auto target = [index]() -> RGB& {
            auto& palette = currentConfig().palette;
            return index < kPaletteRoles ? palette.roles[index] : index == kPaletteRoles ? palette.sky : palette.ground;
        };
        auto popup = ColorPickPopup::create(toCC(target()));
        popup->setCallback([self = Ref<DecoratorPopup>(this), target](ccColor4B const& color) {
            RGB picked {color.r, color.g, color.b};
            if (picked == target()) return;
            target() = picked;
            self->makeCustom();
        });
        popup->show();
        this->setStatus(fmt::format("{}: {}.", kColourNames[index], kColourInfo[index]));
    }

    void DecoratorPopup::onObjects(CCObject*) {
        ObjectsPopup::open(currentConfig(), [self = Ref<DecoratorPopup>(this)](std::set<int> const& disabled) {
            if (disabled == currentConfig().disabledObjects) return;
            currentConfig().disabledObjects = disabled;
            self->makeCustom();
        });
    }

    void DecoratorPopup::onNewSeed(CCObject*) {
        currentConfig().seed = std::random_device {}() % 1000000000;
        m_seed->setString(std::to_string(currentConfig().seed));
    }

    void DecoratorPopup::onAnalyze(CCObject*) {
        auto a = LevelAnalyzer::analyze(editor::readLevel(m_editor, usableConfig().noHitbox));
        if (a.empty()) return this->setStatus("This level has no blocks or spikes yet.", {255, 190, 90});
        auto symmetric = std::count_if(a.structures.begin(), a.structures.end(), [](auto const& s) { return s.symmetric; });
        auto message = fmt::format(
            "Blocks: <cg>{}</c>   Platforms: <cg>{}</c>   Slopes: <cg>{}</c>\n"
            "Spikes and saws: <cr>{}</c>   Orbs, pads, portals: <cy>{}</c>\n"
            "Structures: <cg>{}</c> ({} symmetric)   Gaps: <cg>{}</c>\n"
            "Open columns: <cg>{}</c>   Gameplay sections: <cg>{}</c>\n"
            "Existing decoration: <cj>{}</c>   Triggers: <cj>{}</c>\n"
            "Moving blocks and spikes (left alone): <co>{}</c>\n"
            "Generated earlier: <cp>{}</c>{}",
            a.blockCount, a.platformCount, a.slopeCount, a.hazardCount, a.interactiveCount, a.structures.size(), symmetric,
            a.gaps.size(), a.openSpans.size(), a.sections.size(), a.decorationCount, a.triggerCount, a.dynamicCount,
            editor::findGenerated(m_editor).size(), a.clipped ? "\n<cr>The level is too large; the last part is skipped.</c>" : "");
        FLAlertLayer::create(nullptr, "Level Analysis", message, "OK", nullptr, 400.f)->show();
        this->setStatus(fmt::format("Analyzed: {} structures in {} sections.", a.structures.size(), a.sections.size()));
    }

    GenerationConfig DecoratorPopup::usableConfig() {
        auto config = currentConfig();
        config.maxObjects = static_cast<int>(Mod::get()->getSettingValue<int64_t>("max-objects"));
        config.spikes &= online::allowed(online::Feature::NewBuilder);
        config.noHitbox &= online::allowed(online::Feature::NoHitbox);
        config.onlyBackground &= online::allowed(online::Feature::OnlyBackground);
        if (!online::allowed(online::Feature::DecoLayer)) config.editorLayer = config.backgroundLayer = 0;
        return config;
    }

    void DecoratorPopup::onPreview(CCObject*) {
        auto config = usableConfig();
        auto count = PreviewSystem::show(m_editor, config);
        if (!count) return this->setStatus("Nothing to preview: the level has no blocks or spikes yet.", {255, 190, 90});
        auto layer = m_editor;
        this->onClose(nullptr);
        PreviewBar::show(layer, count);
    }

    void DecoratorPopup::generate(bool newSeed) {
        if (m_busy) return;
        if (newSeed) this->onNewSeed(nullptr);
        auto config = usableConfig();
        if (auto look = std::exchange(m_look, std::nullopt)) {
            // The theme of a platformer level; the sliders stay those of the player
            look->density = config.density, look->detail = config.detail, look->glow = config.glow, look->randomness = config.randomness;
            look->background = std::max(config.background, 40.f), look->symmetry = config.symmetry, look->levelColors = config.levelColors;
            look->spikes = config.spikes, look->maxObjects = config.maxObjects, look->editorLayer = config.editorLayer, look->backgroundLayer = config.backgroundLayer;
            config = std::move(*look);
        }
        this->setBusy(true);
        this->setStatus("Making a backup and analyzing the level...");
        Ref<DecoratorPopup> self(this);
        auto job = GenerationJob::start(m_editor, config,
            [self](size_t placed, size_t total) {
                self->m_progress->updateProgress(total ? 100.f * placed / total : 100.f);
                self->setStatus(fmt::format("Placing objects: {} / {}", placed, total));
            },
            [self](JobResult const& result) {
                self->setBusy(false);
                if (!result.ok()) return self->setStatus(result.error, {255, 110, 110});
                auto message = fmt::format("Placed {} objects. A backup was made.", result.placed);
                if (result.replaced) message = fmt::format("Placed {} objects, replacing {} from before. A backup was made.", result.placed, result.replaced);
                if (result.dropped) message += fmt::format(" Limit reached: {} left out.", result.dropped);
                if (usableConfig().onlyBackground) message += fmt::format(" Only the background and {} Deco Blocks.", decoblock::count(self->m_editor));
                if (auto song = std::exchange(self->m_song, ""); !song.empty()) message += " Music: " + song + ".";
                self->setStatus(message, {130, 255, 130});
            });
        if (!job) {
            this->setBusy(false);
            this->setStatus("A generation is already running.", {255, 110, 110});
        }
    }

    void DecoratorPopup::onGenerate(CCObject*) {
        currentConfig().onlyBackground = false;
        this->generate(false);
    }
    void DecoratorPopup::onOnlyBackground(CCObject*) {
        currentConfig().onlyBackground = true;
        this->generate(false);
    }
    void DecoratorPopup::onRegenerate(CCObject*) { this->generate(true); }

    /// For the selected Deco Blocks, or else for the ones that are placed from now on
    void DecoratorPopup::onDecoStyle(CCObject*) {
        std::vector<Ref<GameObject>> blocks;
        for (auto object : CCArrayExt<GameObject*>(m_editor->m_editorUI->getSelectedObjects())) if (decoblock::is(object)) blocks.push_back(object);
        int current = blocks.empty() ? decoblock::nextStyle() : decoblock::styleOf(blocks[0]);
        auto about = blocks.empty() ? std::string("For new Deco Blocks. Select some first to change only those.") : fmt::format("For the {} selected Deco Blocks.", blocks.size());
        ThemePopup::open({"Deco Style", about, "Same as menu", current}, [self = Ref<DecoratorPopup>(this), blocks](int style) {
            for (auto const& block : blocks) decoblock::setStyle(self->m_editor, block, style);
            if (blocks.empty()) decoblock::nextStyle() = style;
            std::string name = style < 0 ? "the style of this menu" : builtinStyles()[style].name;
            self->setStatus(blocks.empty() ? fmt::format("New Deco Blocks get {}.", name) : fmt::format("{} Deco Blocks get {}. Generate to see it.", blocks.size(), name), {130, 255, 130});
        });
    }

    void DecoratorPopup::onUndo(CCObject*) {
        auto result = editor::undoGeneration(m_editor);
        if (result.isErr()) return this->setStatus(result.unwrapErr(), {255, 190, 90});
        this->setStatus("The last generation was undone.", {130, 255, 130});
    }

    void DecoratorPopup::onRemove(CCObject*) {
        auto count = editor::findGenerated(m_editor).size();
        if (!count) return this->setStatus("There is no generated decoration in this level.", {255, 190, 90});
        createQuickPopup("Remove Generated", fmt::format("Remove <cy>{}</c> generated objects?\nYour own objects stay.", count), "Cancel", "Remove",
            [self = Ref<DecoratorPopup>(this)](auto, bool yes) {
                if (!yes) return;
                auto result = editor::removeGenerated(self->m_editor);
                self->setStatus(fmt::format("Removed {} generated objects.", result.removed), {130, 255, 130});
            });
    }

    void DecoratorPopup::onSavePreset(CCObject*) {
        auto const& c = currentConfig();
        NamePopup::open(c.custom ? c.name : "My " + c.styleDef().name.substr(0, c.styleDef().name.find('-')), [self = Ref<DecoratorPopup>(this)](std::string name) {
            auto& config = currentConfig();
            config.name = name;
            config.custom = true;
            auto result = presets::save(config);
            self->refresh();
            if (result.isErr()) return self->setStatus(result.unwrapErr(), {255, 110, 110});
            self->setStatus("Saved preset " + name + ".", {130, 255, 130});
        });
    }

    void DecoratorPopup::onMusic(CCObject*) {
        auto choose = [self = Ref<DecoratorPopup>(this)] {
            auto title = music::apply(self->m_editor->m_level, currentConfig().style, music::energyOf(self->m_editor));
            bool built = !editor::findBuilt(self->m_editor).empty();
            self->setStatus("Music: " + title + (built ? ". The built level still follows the old song; build again to match." : ". Click again for another song."), {130, 255, 130});
        };
        if (!music::hasCustomSong(m_editor->m_level)) return choose();
        createQuickPopup("Auto Music", "This level has a <cy>song you picked</c>. Replace it?", "Cancel", "Replace", [choose](auto, bool yes) { if (yes) choose(); });
    }

    void DecoratorPopup::onBuild(CCObject*) { this->openBuild(); }

    void DecoratorPopup::openBuild() {
        BuildPopup::open(m_editor, [self = Ref<DecoratorPopup>(this)](bool decorate, std::string const& song) {
            self->m_song = song;
            if (decorate) {
                currentConfig().onlyBackground = false;
                self->generate(true);
            } else self->setStatus("The level is ready." + (song.empty() ? "" : " Music: " + song + "."), {130, 255, 130});
        }, [self = Ref<DecoratorPopup>(this)] { self->openPlatformer(); });
    }

    void DecoratorPopup::openPlatformer() {
        PlatformerPopup::open(m_editor, [self = Ref<DecoratorPopup>(this)](std::optional<GenerationConfig> look) {
            if (!look) return self->setStatus("The platformer level is ready.", {130, 255, 130});
            self->m_look = std::move(look);
            self->generate(false);
        }, [self = Ref<DecoratorPopup>(this)] { self->openBuild(); });
    }

    void DecoratorPopup::onBackups(CCObject*) {
        std::error_code ec;
        std::filesystem::create_directories(BackupManager::folder(), ec);
        utils::file::openFolder(BackupManager::folder().string());
    }

    void DecoratorPopup::keyBackClicked() {
        if (!m_busy) Popup::keyBackClicked();
    }

    void DecoratorPopup::onClose(CCObject* sender) {
        if (m_busy) return;
        storeCurrentConfig();
        Popup::onClose(sender);
    }

    // -------------------------------------------------------------------- preview bar
    void PreviewBar::show(LevelEditorLayer* layer, size_t count) {
        hide();
        auto bar = new PreviewBar;
        if (bar->init(layer, count)) {
            bar->autorelease();
            layer->m_editorUI->addChild(bar, 500);
        } else delete bar;
    }

    void PreviewBar::hide() {
        auto ui = EditorUI::get();
        if (auto bar = ui ? ui->getChildByID(kBarID) : nullptr) bar->removeFromParent();
    }

    bool PreviewBar::init(LevelEditorLayer* layer, size_t count) {
        if (!CCMenu::init()) return false;
        m_editor = layer;
        this->setID(kBarID);
        auto win = CCDirector::get()->getWinSize();
        this->setPosition({win.width / 2, win.height - 66});
        this->setContentSize({0, 0});
        auto bg = NineSlice::create("square02b_001.png");
        bg->setScale(0.5f);
        bg->setContentSize({560, 84});
        bg->setColor({0, 0, 0});
        bg->setOpacity(170);
        this->addChild(bg, -1);
        text(this, fmt::format("Preview: {} objects. Nothing is placed yet.", count).c_str(), {0, 13}, 0.6f, "chatFont.fnt", {0.5f, 0.5f});
        auto add = [&](char const* label, char const* sprite, float x, SEL_MenuHandler callback) {
            auto image = ButtonSprite::create(label, 110, true, "goldFont.fnt", sprite, 28.f, 0.7f);
            image->setScale(0.65f);
            auto button = CCMenuItemSpriteExtra::create(image, this, callback);
            button->setPosition({x, -7});
            this->addChild(button);
        };
        add("Generate", "GJ_button_01.png", -88, menu_selector(PreviewBar::onApply));
        add("Settings", "GJ_button_02.png", 0, menu_selector(PreviewBar::onBack));
        add("Close", "GJ_button_06.png", 88, menu_selector(PreviewBar::onClose));
        return true;
    }

    void PreviewBar::onApply(CCObject*) {
        // open() removes this bar
        if (auto popup = DecoratorPopup::open(m_editor)) popup->generate(false);
    }
    void PreviewBar::onBack(CCObject*) { DecoratorPopup::open(m_editor); }
    void PreviewBar::onClose(CCObject*) {
        PreviewSystem::clear();
        hide();
    }
}
