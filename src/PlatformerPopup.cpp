#include "PlatformerPopup.hpp"
#include "Language.hpp"
#include "Fit.hpp"
#include "Stepper.hpp"
#include "EditorIntegration.hpp"
#include "Boss.hpp"
#include "Online.hpp"
#include "MusicSelector.hpp"
#include "Textures.hpp"
#include <random>
#include <thread>

using namespace geode::prelude;

namespace yfad {
    using platformer::Kind;

    struct KindInfo { Kind kind; char const* id; char const* name; char const* about; };
    static constexpr std::array<KindInfo, 6> kKindInfo {{
        {Kind::Rooms, "rooms", "Rooms", "Small rooms of one screen, with a portal to the next one. Up to 100 rooms."},
        {Kind::Obby, "obby", "Obby", "One obstacle after the other above a pit of spikes, with orbs and pads."},
        {Kind::OnlyUp, "only-up", "Only Up", "Higher and higher. Falling does not kill you, but you have to climb again."},
        {Kind::Boss, "boss", "Boss Fight", "Get past its attacks and touch the button at the end of every round to hit it."},
        {Kind::ShipBoss, "ship-boss", "Ship Boss", "Fly around the boss and survive his lasers, fists and crystals. Every crystal you take starts another attack."},
        {Kind::Tower, "tower", "Tower", "Climb up floor after floor. The way up is on the other side every time."},
    }};
    constexpr std::array<char const*, 3> kMusicFrom {"Mix", "Game", "Newgrounds"};
    // Orbs and pads that can be switched off, per kind of platformer level
    struct PartInfo { int id; char const* name; };
    static constexpr std::array<PartInfo, 6> kPlatformerParts {{
        {part::OrbYellow, "Yellow orb"}, {part::OrbPink, "Pink orb"}, {part::OrbRed, "Red orb"},
        {part::PadYellow, "Yellow pad"}, {part::PadPink, "Pink pad"}, {part::PadRed, "Red pad"},
    }};
    static std::string offKey(char const* kind) { return fmt::format("platformer-off-{}", kind); }
    static uint32_t offMask(char const* kind) { return static_cast<uint32_t>(Mod::get()->getSavedValue<int64_t>(offKey(kind), 0)); }
    static bool hasParts(Kind kind) { return kind == Kind::Rooms || kind == Kind::Obby || kind == Kind::OnlyUp; }

    /// Which orbs and pads a kind of platformer level may use
    class PartsChoice : public geode::Popup {
    public:
        static void open(char const* id, char const* name) {
            auto popup = new PartsChoice;
            if (!popup->init(id, name)) return delete popup;
            popup->autorelease();
            popup->Popup::show();
        }
    protected:
        bool init(char const* id, char const* name) {
            if (!Popup::init(300.f, 180.f)) return false;
            yfad::lang::attach(this);
            yfad::fitToScreen(this);
            this->setID("platformer-parts"_spr);
            this->setTitle(fmt::format("Orbs & Pads: {}", name), "goldFont.fnt", 0.7f, 16.f);
            std::string const kind = id;
            for (size_t i = 0; i < kPlatformerParts.size(); ++i) {
                auto const& p = kPlatformerParts[i];
                CCPoint const pos {i < 3 ? 40.f : 170.f, 125.f - static_cast<float>(i % 3) * 32};
                auto toggler = Toggler::createWithStandardSprites(0.6f, [kind, i](Toggler*, bool on) {
                    uint32_t mask = offMask(kind.c_str());
                    mask = on ? mask & ~(1u << i) : mask | (1u << i);
                    Mod::get()->setSavedValue<int64_t>(offKey(kind.c_str()), mask);
                });
                toggler->setAnchorPoint({0.5f, 0.5f});
                toggler->setPosition(pos);
                toggler->setToggled(!(offMask(id) >> i & 1));
                toggler->setID(fmt::format("part-{}", p.id));
                m_mainLayer->addChild(toggler);
                auto label = CCLabelBMFont::create(p.name, "bigFont.fnt");
                label->setScale(0.4f);
                label->setAnchorPoint({0, 0.5f});
                label->setPosition({pos.x + 16, pos.y});
                m_mainLayer->addChild(label);
            }
            auto info = CCLabelBMFont::create("Rooms that need one that is off are left out.", "chatFont.fnt");
            info->setScale(0.6f);
            info->setPosition({150, 24});
            m_mainLayer->addChild(info);
            return true;
        }
    };

    /// The kinds this player may choose; the last ones are still for testers
    static int kindCount() { return online::allowed(online::Feature::Tower) ? 6 : 5; }

    PlatformerOptions& platformerOptions() {
        static PlatformerOptions options = [] {
            PlatformerOptions o;
            auto mod = Mod::get();
            o.kind = std::clamp(static_cast<int>(mod->getSavedValue<int64_t>("platformer-kind", 0)), 0, static_cast<int>(kKindInfo.size()) - 1);
            if (o.kind >= kindCount()) o.kind = 0;
            o.rooms = std::clamp(static_cast<int>(mod->getSavedValue<int64_t>("platformer-rooms", 10)), 3, platformer::mostRooms(Kind::Rooms));
            o.seed = std::max(0, static_cast<int>(mod->getSavedValue<int64_t>("platformer-seed", 0)));
            o.checkpoints = mod->getSavedValue<bool>("platformer-checkpoints", true);
            o.howMany = std::clamp(static_cast<int>(mod->getSavedValue<int64_t>("platformer-checkpoint-count", -1)), -1, 29);
            o.moving = mod->getSavedValue<bool>("platformer-moving", true);
            o.decorate = mod->getSavedValue<bool>("platformer-decorate", true);
            o.music = mod->getSavedValue<bool>("platformer-music", true);
            o.musicFrom = std::clamp(static_cast<int>(mod->getSavedValue<int64_t>("platformer-music-from", 0)), 0, 2);
            return o;
        }();
        return options;
    }

    static void storeOptions() {
        auto const& o = platformerOptions();
        auto mod = Mod::get();
        mod->setSavedValue<int64_t>("platformer-kind", o.kind);
        mod->setSavedValue<int64_t>("platformer-rooms", o.rooms);
        mod->setSavedValue<int64_t>("platformer-seed", o.seed);
        mod->setSavedValue("platformer-checkpoints", o.checkpoints);
        mod->setSavedValue<int64_t>("platformer-checkpoint-count", o.howMany);
        mod->setSavedValue("platformer-moving", o.moving);
        mod->setSavedValue("platformer-decorate", o.decorate);
        mod->setSavedValue("platformer-music", o.music);
        mod->setSavedValue<int64_t>("platformer-music-from", o.musicFrom);
    }

    // -------------------------------------------------------------------- themes
    namespace {
        struct Place { char const* name; char const* style; Backdrop scene; std::optional<Palette> palette; };
        // Palette order: fill, tile, line, detail, accent, glow, far background, light background | sky, ground
        std::vector<Place> const& places() {
            static std::vector<Place> const list {
                {"Mountain", "nature", Backdrop::Mountains, Palette {{{{70,74,84},{98,104,116},{206,214,224},{120,150,110},{255,220,130},{200,220,240},{92,116,150},{150,176,206}}}, {126,170,214}, {74,92,78}}},
                {"Cave", "hell", Backdrop::Spires, Palette {{{{34,26,22},{62,48,38},{176,140,100},{104,82,62},{255,200,110},{255,170,80},{52,38,30},{84,62,46}}}, {26,18,14}, {20,14,10}}},
                {"Volcano", "fire", Backdrop::Volcano, std::nullopt},
                {"Snow Peak", "ice", Backdrop::Snow, std::nullopt},
                {"Crystal Cave", "ice", Backdrop::Shards, Palette {{{{34,18,58},{62,36,98},{214,170,255},{140,90,220},{255,240,255},{180,110,255},{70,40,120},{120,80,190}}}, {30,14,54}, {20,10,38}}},
                {"Forest", "nature", Backdrop::Forest, std::nullopt},
                {"Space", "space", Backdrop::Cosmos, std::nullopt},
                {"City", "cyberpunk", Backdrop::City, std::nullopt},
                {"Factory", "industrial", Backdrop::Factory, std::nullopt},
                {"Circuit", "tech", Backdrop::Circuit, std::nullopt},
                {"Prison", "hell", Backdrop::Prison, Palette {{{{36,38,44},{58,62,70},{170,180,196},{100,108,122},{255,90,70},{255,110,80},{48,52,62},{78,84,98}}}, {24,26,32}, {18,20,24}}},
                {"Deep Sea", "aqua", Backdrop::Ocean, std::nullopt},
                {"Candy Land", "candy", Backdrop::Candy, std::nullopt},
                {"Graveyard", "halloween", Backdrop::Graveyard, std::nullopt},
                {"Winter Village", "christmas", Backdrop::Village, std::nullopt},
                {"Desert", "desert", Backdrop::Desert, std::nullopt},
            };
            return list;
        }
    }
    int sceneryCount() { return static_cast<int>(places().size()); }

    Scenery sceneryOf(uint64_t seed, bool newStyles) {
        auto rng = Rng(seed).fork(0x7EE);
        for (;;) {
            auto const& place = places()[rng.below(sceneryCount())];
            int const style = styleIndex(place.style);
            if (style < 0 || (style >= kNewStyles && !newStyles)) continue;
            Scenery out {place.name, GenerationConfig::forStyle(style)};
            out.look.scene = static_cast<int>(place.scene);
            out.look.seed = seed;
            if (place.palette) out.look.palette = *place.palette, out.look.custom = true;
            return out;
        }
    }

    // -------------------------------------------------------------------- menu
    PlatformerPopup* PlatformerPopup::open(LevelEditorLayer* layer, Done done, std::function<void()> normal) {
        auto popup = new PlatformerPopup;
        if (!popup->init(layer, std::move(done), std::move(normal))) {
            delete popup;
            return nullptr;
        }
        popup->autorelease();
        popup->show();
        return popup;
    }

    static CCLabelBMFont* text(CCNode* parent, char const* value, CCPoint pos, float scale, char const* font, CCPoint anchor) {
        auto label = CCLabelBMFont::create(value, font);
        label->setScale(scale);
        label->setAnchorPoint(anchor);
        label->setPosition(pos);
        parent->addChild(label);
        return label;
    }

    bool PlatformerPopup::init(LevelEditorLayer* layer, Done done, std::function<void()> normal) {
        if (!Popup::init(420.f, 290.f)) return false;
        yfad::lang::attach(this);
        yfad::fitToScreen(this);
        m_editor = layer;
        m_done = std::move(done);
        m_normal = std::move(normal);
        this->setID("platformer-popup"_spr);
        this->setTitle("Platformer", "goldFont.fnt", 0.7f, 16.f);

        auto panel = [&](CCRect area) {
            auto bg = NineSlice::create("square02b_001.png");
            bg->setScale(0.5f);
            bg->setContentSize(area.size * 2.f);
            bg->setColor({0, 0, 0});
            bg->setOpacity(75);
            bg->setPosition({area.getMidX(), area.getMidY()});
            m_mainLayer->addChild(bg, -1);
        };
        panel({14, 88, 392, 130});
        panel({14, 34, 392, 48});

        auto tab = ButtonSprite::create("Normal", "bigFont.fnt", "GJ_button_04.png", 0.6f);
        tab->setScale(0.45f);
        auto back = CCMenuItemSpriteExtra::create(tab, this, menu_selector(PlatformerPopup::onNormal));
        back->setPosition({66, 273});
        back->setID("normal");
        m_buttonMenu->addChild(back);

        m_kinds = CCMenu::create();
        m_kinds->setPosition({0, 0});
        m_mainLayer->addChild(m_kinds);
        m_about = text(m_mainLayer, "", {210, 226}, 0.55f, "chatFont.fnt", {0.5f, 0.5f});
        this->showKinds();

        // The faces of the game, in the order of the difficulties
        constexpr std::array frames {1, 2, 3, 4, 5, 7, 8, 6, 9, 10};
        for (int i = 0; i < kDifficultyCount; ++i) {
            auto card = CCSprite::create();
            card->setContentSize({74, 60});
            if (auto face = yfad::textures::frame(fmt::format("difficulty_{:02}_btn_001.png", frames[i]).c_str())) {
                auto size = face->getContentSize();
                face->setScale(std::min(42.f / size.height, 58.f / size.width));
                face->setPosition({37, 37});
                card->addChild(face);
            }
            if (i >= static_cast<int>(Difficulty::EasyDemon)) {
                text(card, kDifficultyNames[i], {37, 8}, 0.32f, "bigFont.fnt", {0.5f, 0.5f})->limitLabelWidth(70, 0.32f, 0.1f);
            }
            auto button = CCMenuItemSpriteExtra::create(card, this, menu_selector(PlatformerPopup::onDifficulty));
            button->setTag(i);
            button->setID(fmt::format("difficulty-{}", i));
            button->setPosition({54.f + (i % 5) * 78, 185.f - (i / 5) * 63});
            button->m_scaleMultiplier = 1.1f;
            m_buttonMenu->addChild(button);
        }

        auto& o = platformerOptions();
        auto toggle = [&](char const* name, CCPoint pos, bool& value, char const* id) {
            auto toggler = Toggler::createWithStandardSprites(0.5f, [&value](Toggler*, bool on) { value = on; });
            toggler->setAnchorPoint({0.5f, 0.5f});
            toggler->setPosition(pos);
            toggler->setToggled(value);
            toggler->setID(id);
            m_mainLayer->addChild(toggler);
            text(m_mainLayer, name, {pos.x + 11, pos.y}, 0.3f, "bigFont.fnt", {0, 0.5f})->limitLabelWidth(100, 0.3f, 0.1f);
        };
        toggle("Moving platforms", {160, 69}, o.moving, "moving");
        toggle("Decorate", {290, 69}, o.decorate, "decorate");
        auto input = [&](char const* label, char const* hint, float x, float width, int digits, std::string const& value, char const* id, std::function<void(int)> changed) {
            text(m_mainLayer, label, {x, 46}, 0.3f, "bigFont.fnt", {0, 0.5f});
            auto field = TextInput::create(width, hint, "chatFont.fnt");
            field->setCommonFilter(CommonFilter::Uint);
            field->setMaxCharCount(digits);
            field->setScale(0.7f);
            field->setPosition({x + 50 + width * 0.35f, 46});
            field->setID(id);
            field->setString(value);
            field->setCallback([changed](std::string const& v) { changed(std::atoi(v.c_str())); });
            m_mainLayer->addChild(field);
            return field;
        };
        auto rooms = m_roomsInput = input("Rooms", "10", 24, 50, 3, std::to_string(o.rooms), "rooms-count", [](int n) { platformerOptions().rooms = std::clamp(n ? n : 10, 3, platformer::mostRooms(Kind::Rooms)); });
        yfad::addSteps(m_mainLayer, rooms, 1, 3, platformer::mostRooms(Kind::Rooms), 10);
        input("Seed", "New every time", 134, 112, 9, o.seed ? std::to_string(o.seed) : "", "seed", [](int n) { platformerOptions().seed = std::max(0, n); });
        toggle("Auto music", {290, 46}, o.music, "music");
        if (online::allowed(online::Feature::NewgroundsMusic)) {
            // Where the automatic songs come from
            auto sprite = ButtonSprite::create(kMusicFrom[std::clamp(o.musicFrom, 0, 2)], "bigFont.fnt", "GJ_button_04.png", 0.6f);
            sprite->setScale(0.35f);
            auto button = CCMenuItemExt::createSpriteExtra(sprite, [sprite](CCMenuItemSpriteExtra*) {
                auto& o = platformerOptions();
                o.musicFrom = (o.musicFrom + 1) % 3;
                sprite->setString(kMusicFrom[o.musicFrom]);
            });
            button->setPosition({386, 46});
            button->setID("music-from");
            m_buttonMenu->addChild(button);
        }

        m_status = text(m_mainLayer, "", {20, 19}, 0.6f, "chatFont.fnt", {0, 0.5f});
        auto remove = ButtonSprite::create("Remove Level", "bigFont.fnt", "GJ_button_06.png", 0.6f);
        remove->setScale(0.5f);
        auto button = CCMenuItemSpriteExtra::create(remove, this, menu_selector(PlatformerPopup::onRemove));
        button->setPosition({368, 19});
        button->setID("remove-built");
        m_buttonMenu->addChild(button);
        this->setStatus("Click a difficulty to make a platformer level.");
        return true;
    }

    void PlatformerPopup::showKinds() {
        m_kinds->removeAllChildren();
        int const count = kindCount();
        float const gap = count > 5 ? 66.f : 79.f;
        for (int i = 0; i < count; ++i) {
            auto sprite = ButtonSprite::create(kKindInfo[i].name, 96, true, "bigFont.fnt", i == platformerOptions().kind ? "GJ_button_01.png" : "GJ_button_04.png", 28, 0.6f);
            sprite->setScale(count > 5 ? 0.6f : 0.68f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(PlatformerPopup::onKind));
            button->setTag(i);
            button->setID(fmt::format("kind-{}", kKindInfo[i].id));
            button->setPosition({(count > 5 ? 45.f : 52.f) + i * gap, 245});
            m_kinds->addChild(button);
        }
        // How many checkpoints, or only whether there are any
        if (m_checks) m_checks->removeFromParent();
        m_checksInput = nullptr;
        m_checks = CCNode::create();
        m_mainLayer->addChild(m_checks);
        auto& o = platformerOptions();
        auto const kind = kKindInfo[o.kind].kind;
        if (kind == Kind::Obby || kind == Kind::OnlyUp || kind == Kind::Tower) {
            text(m_checks, "Checkpoints", {24, 69}, 0.3f, "bigFont.fnt", {0, 0.5f})->limitLabelWidth(56, 0.3f, 0.1f);
            auto field = TextInput::create(54, "Auto", "chatFont.fnt");
            field->setCommonFilter(CommonFilter::Uint);
            field->setMaxCharCount(2);
            field->setScale(0.7f);
            field->setPosition({112, 69});
            field->setID("checkpoint-count");
            field->setString(o.howMany < 0 ? "" : std::to_string(o.howMany));
            field->setCallback([](std::string const& v) { platformerOptions().howMany = v.empty() ? -1 : std::min(std::atoi(v.c_str()), 29); });
            m_checksInput = field;
            m_checks->addChild(field);
            yfad::addSteps(m_checks, field, 1, 0, 29, 0);
        } else {
            auto toggler = Toggler::createWithStandardSprites(0.5f, [](Toggler*, bool on) { platformerOptions().checkpoints = on; });
            toggler->setAnchorPoint({0.5f, 0.5f});
            toggler->setPosition({30, 69});
            toggler->setToggled(o.checkpoints);
            toggler->setID("checkpoints");
            m_checks->addChild(toggler);
            text(m_checks, "Checkpoints", {41, 69}, 0.3f, "bigFont.fnt", {0, 0.5f});
        }
        if (hasParts(kind) && online::allowed(online::Feature::PlatformerParts)) {
            auto menu = CCMenu::create();
            menu->setPosition({0, 0});
            m_checks->addChild(menu);
            auto sprite = ButtonSprite::create("Orbs & Pads", "bigFont.fnt", "GJ_button_04.png", 0.6f);
            sprite->setScale(0.35f);
            auto const& info = kKindInfo[o.kind];
            auto button = CCMenuItemExt::createSpriteExtra(sprite, [id = info.id, name = info.name](CCMenuItemSpriteExtra*) { PartsChoice::open(id, name); });
            button->setPosition({375, 69});
            button->setID("orbs-and-pads");
            menu->addChild(button);
        }
        m_about->setString(kKindInfo[platformerOptions().kind].about);
        m_about->limitLabelWidth(390, 0.55f, 0.1f);
    }

    void PlatformerPopup::onKind(CCObject* sender) {
        if (m_busy) return;
        platformerOptions().kind = sender->getTag();
        // The menu whose button was just clicked cannot go away yet.
        queueInMainThread([self = Ref<PlatformerPopup>(this)] { self->showKinds(); });
    }

    void PlatformerPopup::setStatus(std::string const& value, ccColor3B color) {
        m_status->setString(value.c_str());
        m_status->setColor(color);
        m_status->limitLabelWidth(300, 0.6f, 0.1f);
    }

    void PlatformerPopup::onNormal(CCObject*) {
        if (m_busy) return;
        auto open = m_normal;
        this->onClose(nullptr);
        if (open) open();
    }

    void PlatformerPopup::onDifficulty(CCObject* sender) { this->build(static_cast<Difficulty>(sender->getTag())); }

    void PlatformerPopup::build(Difficulty difficulty) {
        if (m_busy) return;
        if (editor::findBuilt(m_editor).empty()) return this->start(difficulty);
        createQuickPopup("Platformer", "The level that was <cy>built before</c> and its decoration are replaced.\nA backup is made first.", "Cancel", "Build",
            [self = Ref<PlatformerPopup>(this), difficulty](auto, bool yes) { if (yes) self->start(difficulty); });
    }

    void PlatformerPopup::start(Difficulty difficulty) {
        if (m_busy) return;
        if (auto ready = editor::checkLevel(m_editor, {}, true); ready.isErr()) return this->setStatus(ready.unwrapErr(), {255, 190, 90});
        // What the field shows counts, even when its callback did not come (some phone keyboards)
        if (m_roomsInput) {
            auto const typed = m_roomsInput->getString();
            platformerOptions().rooms = std::clamp(typed.empty() ? 10 : std::atoi(std::string(typed).c_str()), 3, platformer::mostRooms(Kind::Rooms));
        }
        if (m_checksInput) {
            auto const typed = std::string(m_checksInput->getString());
            platformerOptions().howMany = typed.empty() ? -1 : std::min(std::atoi(typed.c_str()), 29);
        }
        auto const& o = platformerOptions();
        m_busy = true;
        m_stop = std::make_shared<std::atomic<bool>>(false);
        platformer::Config config;
        config.kind = kKindInfo[o.kind].kind;
        config.difficulty = difficulty;
        config.seed = o.seed ? o.seed : 1 + std::random_device {}() % 999999998;
        config.rooms = std::min(o.rooms, platformer::mostRooms(config.kind));
        bool const counted = config.kind == Kind::Obby || config.kind == Kind::OnlyUp || config.kind == Kind::Tower;
        config.checkpoints = counted || o.checkpoints;
        config.howMany = counted ? o.howMany : -1;
        config.moving = o.moving;
        config.shipRooms = online::allowed(online::Feature::RoomShip);
        if (hasParts(config.kind) && online::allowed(online::Feature::PlatformerParts)) {
            uint32_t const mask = offMask(kKindInfo[o.kind].id);
            for (size_t i = 0; i < kPlatformerParts.size(); ++i) if (mask >> i & 1) config.off.push_back(kPlatformerParts[i].id);
        }
        config.stop = m_stop;
        auto const eye = bossEye(sceneryOf(config.seed, online::allowed(online::Feature::Themes)).look.style, static_cast<uint32_t>(config.seed % 999999 + 1));
        config.eyeX = eye.x * 0.8f, config.eyeY = eye.y * 0.8f;
        this->setStatus(fmt::format("Making and testing {} ({})... Remove Level stops it.", kKindInfo[o.kind].name, kDifficultyNames[static_cast<size_t>(difficulty)]));
        this->retain();
        std::thread([this, config] {
            auto level = platformer::build(config);
            queueInMainThread([this, config, level = std::move(level)] {
                if (!config.stopped() && this->isRunning()) this->place(config, level);
                this->release();
            });
        }).detach();
    }

    void PlatformerPopup::place(platformer::Config const& config, platformer::Level const& level) {
        m_busy = false;
        m_stop = nullptr;
        auto const scenery = sceneryOf(config.seed, online::allowed(online::Feature::Themes));
        auto placed = editor::placePlatformer(m_editor, config, level, scenery.look.style, static_cast<uint32_t>(config.seed % 999999 + 1));
        if (placed.isErr()) return this->setStatus(placed.unwrapErr(), {255, 190, 90});
        auto const& o = platformerOptions();
        bool const screens = config.kind == Kind::Rooms;  // those have their own look
        std::string told = screens ? "" : fmt::format("\nTheme: {}", scenery.name);
        if (o.music) {
            auto const song = music::applyPlatformer(m_editor->m_level, scenery.look.style, static_cast<float>(config.difficulty), config.seed, online::allowed(online::Feature::NewgroundsMusic) ? o.musicFrom : 0);
            if (!song.empty()) told += fmt::format("\nSong: {}", song);
        }
        if (config.howMany >= 0) {
            auto const many = std::count_if(level.rooms.begin(), level.rooms.end(), [](auto const& r) { return r.checkpoint; });
            told += fmt::format("\nCheckpoints: {}{}", many, many < config.howMany ? " (one for every room is the most)" : "");
        }
        Notification::create(yfad::lang::tr(fmt::format("{} {} built{}\nSeed: {}", kDifficultyNames[static_cast<size_t>(config.difficulty)], kKindInfo[o.kind].name, told, config.seed)), NotificationIcon::Success, 4.f)->show();
        Ref<PlatformerPopup> keep(this);
        auto done = std::move(m_done);
        this->onClose(nullptr);
        if (done) done(o.decorate && !screens ? std::optional(scenery.look) : std::nullopt);
    }

    void PlatformerPopup::onRemove(CCObject*) {
        if (m_busy) {
            if (m_stop) *m_stop = true;
            m_stop = nullptr;
            m_busy = false;
            return this->setStatus("Stopped.", {255, 190, 90});
        }
        auto count = editor::findBuilt(m_editor).size();
        if (!count) return this->setStatus("There is no built level here.", {255, 190, 90});
        createQuickPopup("Remove Level", fmt::format("Remove the <cy>{}</c> objects that were built, and their decoration?\nYour own objects stay.", count), "Cancel", "Remove",
            [self = Ref<PlatformerPopup>(this)](auto, bool yes) {
                if (!yes) return;
                auto removed = editor::removeBuilt(self->m_editor);
                if (removed.isErr()) return self->setStatus(removed.unwrapErr(), {255, 110, 110});
                self->m_editor->m_levelSettings->m_platformerMode = false;
                self->setStatus(fmt::format("Removed {} objects.", removed.unwrap()), {130, 255, 130});
            });
    }

    void PlatformerPopup::onExit() {
        if (m_stop) *m_stop = true;
        Popup::onExit();
    }

    void PlatformerPopup::onClose(CCObject* sender) {
        if (m_busy) return;
        storeOptions();
        Popup::onClose(sender);
    }
}
