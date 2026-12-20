#include "BuildPopup.hpp"
#include "MacroPlayer.hpp"
#include "Language.hpp"
#include "Fit.hpp"
#include "BeatPopup.hpp"
#include "Stepper.hpp"
#include "Boss.hpp"
#include "Textures.hpp"
#include "DecoratorPopup.hpp"
#include "EditorIntegration.hpp"
#include "MusicSelector.hpp"
#include "Online.hpp"
#include "PartsPopup.hpp"
#include "SongPopup.hpp"
#include "Effects.hpp"
#include "ExtrasPopup.hpp"
#include "EffectsPopup.hpp"
#include <random>
#include <thread>

using namespace geode::prelude;

namespace yfad {
    static int s_lastNg = 0;  // the song Newgrounds gave the last build, so it is not taken for a song of the user
    static constexpr float kWidth = 420.f, kHeight = 242.f;
    static constexpr std::array kLengths {30, 60, 90, 120, 180};

    // -------------------------------------------------------------------- saved options
    BuildOptions& buildOptions() {
        static BuildOptions options = [] {
            BuildOptions o;
            auto mod = Mod::get();
            o.seconds = static_cast<int>(mod->getSavedValue<int64_t>("build-seconds", 60));
            o.seconds = std::clamp(o.seconds, 10, 300);
            o.space = std::clamp(static_cast<float>(mod->getSavedValue<double>("build-space", 1)), 0.f, 3.f);
            for (int i = 0; i < 3; ++i) o.perfect[i] = std::clamp(static_cast<int>(mod->getSavedValue<int64_t>(fmt::format("build-perfect-{}", 60 << i), 0)), 0, 99);
            auto modes = mod->getSavedValue<int64_t>("build-modes", (1 << kModeCount) - 1);
            for (int i = 0; i < kModeCount; ++i) o.modes[i] = modes >> i & 1;
            // Saved before the robot, spider and swing were there
            if (!mod->getSavedValue<bool>("build-all-modes", false)) for (auto mode : {Mode::Robot, Mode::Spider, Mode::Swing}) o.modes[static_cast<size_t>(mode)] = true;
            o.speedChanges = mod->getSavedValue<bool>("build-speeds", true);
            o.decorate = mod->getSavedValue<bool>("build-decorate", true);
            o.music = mod->getSavedValue<bool>("build-music", true);
            for (int m = 0; m < kModeCount; ++m) {
                // Version 1.6.2 had one list for all forms.
                auto list = mod->getSavedValue<std::string>(fmt::format("build-off-{}", m), mod->getSavedValue<std::string>("build-off", ""));
                for (auto const& id : utils::string::split(list, ",")) if (int n = std::atoi(id.c_str())) o.off[m].insert(n);
            }
            o.coins = mod->getSavedValue<bool>("build-coins", true);
            o.firework = mod->getSavedValue<bool>("build-firework", true);
            o.smooth = mod->getSavedValue<bool>("build-smooth", true);
            o.route = mod->getSavedValue<bool>("build-route", false);
            o.rising = mod->getSavedValue<bool>("build-rising", false);
            o.boss = std::clamp(static_cast<int>(mod->getSavedValue<int64_t>("build-boss", 0)), 0, 2);
            o.newBoss = mod->getSavedValue<bool>("build-new-boss", true);
            o.bossSeed = std::clamp(static_cast<int>(mod->getSavedValue<int64_t>("build-boss-seed", 0)), 0, 999999);
            o.naming = mod->getSavedValue<bool>("build-naming", false);
            o.endAtSong = mod->getSavedValue<bool>("build-end-at-song", false);
            o.songID = static_cast<int>(mod->getSavedValue<int64_t>("build-song", 0));
            o.triggers = mod->getSavedValue<bool>("build-triggers", true);
            // Saved are the ones that are off, so later ones start on.
            o.effects = kAllEffects & ~static_cast<uint32_t>(mod->getSavedValue<int64_t>("build-effects-off", 0));
            o.track = std::clamp(static_cast<int>(mod->getSavedValue<int64_t>("build-track", -1)), -1, music::kMainSongs - 1);
            o.newgrounds = mod->getSavedValue<bool>("build-newgrounds", false);
            o.beatMode = std::clamp(static_cast<int>(mod->getSavedValue<int64_t>("build-beat-mode", 0)), 0, 2);
            o.bpm = std::clamp(static_cast<float>(mod->getSavedValue<double>("build-bpm", 120)), 20.f, 400.f);
            o.firstBeat = std::clamp(static_cast<float>(mod->getSavedValue<double>("build-first-beat", 0)), 0.f, 600.f);
            return o;
        }();
        return options;
    }

    /// "1:30", "90" (seconds) or "2" (minutes); 5 minutes at most
    static std::optional<int> readLength(std::string const& value) {
        auto at = value.find(':');
        int seconds = 0;
        if (at != std::string::npos) seconds = std::atoi(value.substr(0, at).c_str()) * 60 + std::atoi(value.substr(at + 1).c_str());
        else if (int n = std::atoi(value.c_str())) seconds = n <= 5 ? n * 60 : n;
        if (seconds <= 0) return std::nullopt;
        return std::clamp(seconds, 10, 300);
    }

    static void storeOptions() {
        auto const& o = buildOptions();
        auto mod = Mod::get();
        int64_t modes = 0;
        mod->setSavedValue("build-all-modes", true);
        for (int i = 0; i < kModeCount; ++i) if (o.modes[i]) modes |= int64_t {1} << i;
        mod->setSavedValue<int64_t>("build-seconds", o.seconds);
        mod->setSavedValue<int64_t>("build-modes", modes);
        mod->setSavedValue("build-speeds", o.speedChanges);
        mod->setSavedValue("build-decorate", o.decorate);
        mod->setSavedValue("build-music", o.music);
        mod->setSavedValue<double>("build-space", o.space);
        for (int i = 0; i < 3; ++i) mod->setSavedValue<int64_t>(fmt::format("build-perfect-{}", 60 << i), o.perfect[i]);
        for (int m = 0; m < kModeCount; ++m) {
            std::string off;
            for (int id : o.off[m]) off += fmt::format("{},", id);
            mod->setSavedValue(fmt::format("build-off-{}", m), off);
        }
        mod->setSavedValue("build-coins", o.coins);
        mod->setSavedValue("build-firework", o.firework);
        mod->setSavedValue("build-smooth", o.smooth);
        mod->setSavedValue("build-route", o.route);
        mod->setSavedValue("build-rising", o.rising);
        mod->setSavedValue<int64_t>("build-boss", o.boss);
        mod->setSavedValue("build-new-boss", o.newBoss);
        mod->setSavedValue<int64_t>("build-boss-seed", o.bossSeed);
        mod->setSavedValue("build-naming", o.naming);
        mod->setSavedValue<int64_t>("build-beat-mode", o.beatMode);
        mod->setSavedValue<double>("build-bpm", o.bpm);
        mod->setSavedValue<double>("build-first-beat", o.firstBeat);
        mod->setSavedValue("build-end-at-song", o.endAtSong);
        mod->setSavedValue<int64_t>("build-song", o.songID);
        mod->setSavedValue<int64_t>("build-track", o.track);
        mod->setSavedValue("build-newgrounds", o.newgrounds);
        mod->setSavedValue("build-triggers", o.triggers);
        mod->setSavedValue<int64_t>("build-effects-off", kAllEffects & ~o.effects);
    }

    static CCLabelBMFont* text(CCNode* parent, char const* value, CCPoint pos, float scale, char const* font, CCPoint anchor) {
        auto label = CCLabelBMFont::create(value, font);
        label->setScale(scale);
        label->setAnchorPoint(anchor);
        label->setPosition(pos);
        parent->addChild(label);
        return label;
    }

    // -------------------------------------------------------------------- menu
    BuildPopup* BuildPopup::open(LevelEditorLayer* layer, Done done, std::function<void()> platformer) {
        auto popup = new BuildPopup;
        popup->m_platformer = std::move(platformer);
        if (!popup->init(layer, std::move(done))) {
            delete popup;
            return nullptr;
        }
        popup->autorelease();
        popup->show();
        return popup;
    }

    bool BuildPopup::init(LevelEditorLayer* layer, Done done) {
        // One more row at the bottom for the song
        bool chooseSong = online::allowed(online::Feature::SongId);
        bool everything = online::allowed(online::Feature::NewBuilder);
        float up = (chooseSong ? 32.f : 0.f) + (everything ? 24.f : 0.f);
        if (!Popup::init(kWidth, kHeight + up)) return false;
        yfad::lang::attach(this);
        yfad::fitToScreen(this);
        m_editor = layer;
        m_done = std::move(done);
        this->setID("build-popup"_spr);
        this->setTitle("Build Level", "goldFont.fnt", 0.7f, 16.f);

        auto panel = [&](CCRect area) {
            auto bg = NineSlice::create("square02b_001.png");
            bg->setScale(0.5f);
            bg->setContentSize(area.size * 2.f);
            bg->setColor({0, 0, 0});
            bg->setOpacity(75);
            bg->setPosition({area.getMidX(), area.getMidY()});
            m_mainLayer->addChild(bg, -1);
        };
        panel({14, 100 + up, 392, 112});
        panel({14, 34, 392, 60 + up});

        // The faces of the game, in the order of the difficulties
        constexpr std::array frames {1, 2, 3, 4, 5, 7, 8, 6, 9, 10};
        for (int i = 0; i < kDifficultyCount; ++i) {
            auto card = CCSprite::create();
            card->setContentSize({74, 52});
            auto face = yfad::textures::frame(fmt::format("difficulty_{:02}_btn_001.png", frames[i]).c_str());
            if (face) {
                auto size = face->getContentSize();
                face->setScale(std::min(36.f / size.height, 54.f / size.width));
                face->setPosition({37, 32});
                card->addChild(face);
            }
            // The normal faces already have their name below them; all demons just say "demon".
            if (i >= static_cast<int>(Difficulty::EasyDemon)) {
                text(card, kDifficultyNames[i], {37, 8}, 0.32f, "bigFont.fnt", {0.5f, 0.5f})->limitLabelWidth(70, 0.32f, 0.1f);
            }
            auto button = CCMenuItemSpriteExtra::create(card, this, menu_selector(BuildPopup::onDifficulty));
            button->setTag(i);
            button->setID(fmt::format("difficulty-{}", i));
            button->setPosition({54.f + (i % 5) * 78, 184.f + up - (i / 5) * 54});
            button->m_scaleMultiplier = 1.1f;
            m_buttonMenu->addChild(button);
        }

        // Options
        auto toggle = [&](char const* name, CCPoint pos, bool& value, char const* id) {
            auto toggler = Toggler::createWithStandardSprites(0.5f, [&value](Toggler*, bool on) { value = on; });
            toggler->setAnchorPoint({0.5f, 0.5f});
            toggler->setPosition(pos);
            toggler->setToggled(value);
            toggler->setID(id);
            m_mainLayer->addChild(toggler);
            text(m_mainLayer, name, {pos.x + 11, pos.y}, 0.3f, "bigFont.fnt", {0, 0.5f})->limitLabelWidth(112, 0.3f, 0.1f);
        };
        auto& o = buildOptions();
        bool const triggers = everything && online::allowed(online::Feature::Triggers);
        bool const extras = everything && ExtrasPopup::any();
        float const top = triggers || extras ? 84.f : 80.f, row = triggers || extras ? 23.f : 26.f;
        if (everything) {
            constexpr std::array names {"Cube", "Ship", "Ball", "UFO", "Wave", "Robot", "Spider", "Swing"};
            for (int i = 0; i < kModeCount; ++i) {
                std::string id = names[i];
                for (auto& c : id) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                toggle(names[i], {30.f + (i % 4) * 60, (i < 4 ? top : top - row) + up}, o.modes[i], id.c_str());
            }
        } else {
            toggle("Ship", {30, 78 + up}, o.modes[static_cast<int>(Mode::Ship)], "ship");
            toggle("Ball", {88, 78 + up}, o.modes[static_cast<int>(Mode::Ball)], "ball");
            toggle("UFO", {146, 78 + up}, o.modes[static_cast<int>(Mode::Ufo)], "ufo");
            toggle("Wave", {202, 78 + up}, o.modes[static_cast<int>(Mode::Wave)], "wave");
        }
        float const options = everything ? top - 2 * row + up : 50 + up;
        toggle("Speed changes", {30, options}, o.speedChanges, "speeds");
        toggle("Decorate", {140, options}, o.decorate, "decorate");
        toggle("Music", {216, options}, o.music, "music");
        if (triggers) {
            toggle("Use triggers", {30, top - 3 * row + up}, o.triggers, "triggers");
            auto sprite = ButtonSprite::create("Trigger Effects", "bigFont.fnt", "GJ_button_05.png", 0.6f);
            sprite->setScale(0.4f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(BuildPopup::onEffects));
            button->setPosition({168, top - 3 * row + up});
            button->setID("effects");
            m_buttonMenu->addChild(button);
        }
        if (extras) {
            auto sprite = ButtonSprite::create("Extras", "bigFont.fnt", "GJ_button_03.png", 0.6f);
            sprite->setScale(0.4f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(BuildPopup::onExtras));
            button->setPosition({triggers ? 240.f : 54.f, top - 3 * row + up});
            button->setID("extras");
            m_buttonMenu->addChild(button);
        }

        if (everything) {
            text(m_mainLayer, "Length", {270, 88 + up}, 0.28f, "bigFont.fnt", {0, 0.5f});
            auto length = TextInput::create(62.f, "1:30", "chatFont.fnt");
            length->setFilter("0123456789:");
            length->setMaxCharCount(4);
            length->setScale(0.75f);
            length->setPosition({336, 88 + up});
            length->setScale(0.7f);
            length->setID("length");
            length->setString(fmt::format("{}:{:02}", o.seconds / 60, o.seconds % 60));
            length->setCallback([this](std::string const& value) {
                if (auto seconds = readLength(value)) buildOptions().seconds = *seconds;
                this->updateLength();
            });
            m_mainLayer->addChild(length);
            yfad::addSteps(m_mainLayer, {309, 88 + up}, {364, 88 + up}, [length](int dir) {
                int const seconds = std::clamp(buildOptions().seconds + dir * 10, 10, 300);
                length->setString(fmt::format("{}:{:02}", seconds / 60, seconds % 60), true);
            }, 0.34f);
            m_length = text(m_mainLayer, "", {372, 88 + up}, 0.35f, "goldFont.fnt", {0, 0.5f});

            // The song
            o.songOffset = layer->m_levelSettings->m_songOffset;
            toggle("End at song", {278, 72 + up}, o.endAtSong, "end-at-song");
            auto offset = TextInput::create(62.f, "Start 0 s", "chatFont.fnt");
            offset->setCommonFilter(CommonFilter::Float);
            offset->setMaxCharCount(5);
            offset->setScale(0.7f);
            offset->setPosition({380, 72 + up});
            offset->setID("song-offset");
            if (o.songOffset > 0) offset->setString(fmt::format("{:g}", o.songOffset));
            offset->setCallback([](std::string const& value) { buildOptions().songOffset = std::clamp(static_cast<float>(std::atof(value.c_str())), 0.f, 600.f); });
            m_mainLayer->addChild(offset);

            text(m_mainLayer, "Space", {272, 57 + up}, 0.3f, "bigFont.fnt", {0, 0.5f});
            auto percent = text(m_mainLayer, "", {404, 57 + up}, 0.28f, "bigFont.fnt", {1, 0.5f});
            std::function<void(float)> space = [percent](float value) {
                buildOptions().space = value / 100;
                percent->setString(fmt::format("{:.0f}%", value).c_str());
            };
            auto slider = SliderNode::create([space](SliderNode*, float value) { space(value); });
            slider->setMin(0);
            slider->setMax(300);
            slider->setSnapStep(10);
            slider->setContentSize({44, 10});
            slider->setAnchorPoint({0.5f, 0.5f});
            slider->setPosition({344, 57 + up});
            slider->setID("space");
            slider->setValue(o.space * 100);
            percent->setString(fmt::format("{:.0f}%", o.space * 100).c_str());
            m_mainLayer->addChild(slider);
            yfad::addSteps(m_mainLayer, slider, 10, space, 8);

            toggle("Smooth gamemode changes", {278, 44 + up}, o.smooth, "smooth");

            text(m_mainLayer, "Frame perfects at 60 / 120 / 240 FPS", {334, 32 + up}, 0.5f, "chatFont.fnt", {0.5f, 0.5f})->limitLabelWidth(128, 0.5f, 0.1f);
            for (int i = 0; i < 3; ++i) {
                auto input = TextInput::create(50.f, "0", "chatFont.fnt");
                input->setCommonFilter(CommonFilter::Uint);
                input->setMaxCharCount(2);
                input->setScale(0.6f);
                input->setPosition({292.f + i * 42, 22 + up});
                input->setID(fmt::format("perfect-{}", 60 << i));
                if (o.perfect[i]) input->setString(std::to_string(o.perfect[i]));
                input->setCallback([i](std::string const& value) { buildOptions().perfect[i] = std::clamp(std::atoi(value.c_str()), 0, 99); });
                m_mainLayer->addChild(input);
            }

            auto sprite = ButtonSprite::create("Orbs & Portals", "bigFont.fnt", "GJ_button_05.png", 0.6f);
            sprite->setScale(0.4f);
            auto parts = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(BuildPopup::onParts));
            parts->setPosition({334, 8 + up});
            parts->setID("parts");
            m_buttonMenu->addChild(parts);
        } else {
            text(m_mainLayer, "Length", {330, 82 + up}, 0.35f, "bigFont.fnt", {0.5f, 0.5f});
            m_length = text(m_mainLayer, "", {330, 60 + up}, 0.5f, "goldFont.fnt", {0.5f, 0.5f});
            for (int dir : {-1, 1}) {
                auto arrow = yfad::textures::frame("GJ_arrow_03_001.png");
                arrow->setScale(0.55f);
                arrow->setFlipX(dir > 0);
                auto button = CCMenuItemSpriteExtra::create(arrow, this, menu_selector(BuildPopup::onLength));
                button->setTag(dir);
                button->setID(dir < 0 ? "shorter" : "longer");
                button->setPosition({330.f + dir * 45, 60 + up});
                m_buttonMenu->addChild(button);
            }
        }
        if (everything) {
            auto sprite = ButtonSprite::create("Surprise Me", "bigFont.fnt", "GJ_button_03.png", 0.6f);
            sprite->setScale(0.45f);
            auto surprise = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(BuildPopup::onSurprise));
            surprise->setPosition({364, kHeight + up - 17});
            surprise->setID("surprise");
            m_buttonMenu->addChild(surprise);
        }
        if (everything && online::allowed(online::Feature::BeatTap)) {
            m_beatButton = CCMenuItemSpriteExtra::create(CCNode::create(), this, menu_selector(BuildPopup::onBeat));
            m_beatButton->setPosition({298, kHeight + up - 17});
            m_beatButton->setID("beat");
            m_buttonMenu->addChild(m_beatButton);
            this->updateBeat();
        }
        if (m_platformer && online::allowed(online::Feature::Platformer)) {
            auto sprite = ButtonSprite::create("Platformer", "bigFont.fnt", "GJ_button_02.png", 0.6f);
            sprite->setScale(0.45f);
            auto tab = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(BuildPopup::onPlatformer));
            tab->setPosition({72, kHeight + up - 17});
            tab->setID("platformer");
            m_buttonMenu->addChild(tab);
        }
        this->updateLength();
        if (chooseSong) {
            text(m_mainLayer, "Song ID", {24, 46}, 0.35f, "bigFont.fnt", {0, 0.5f});
            m_song = TextInput::create(online::allowed(online::Feature::SongLists) ? 84.f : 120.f, "Song ID", "chatFont.fnt");
            m_song->setCommonFilter(CommonFilter::Uint);
            m_song->setMaxCharCount(9);
            m_song->setScale(0.8f);
            m_song->setPosition({136, 46});
            m_song->setID("song-id");
            if (o.songID) m_song->setString(std::to_string(o.songID));
            m_song->setCallback([this](std::string const& value) {
                buildOptions().songID = std::atoi(value.c_str());
                if (buildOptions().songID) buildOptions().track = -1;
                this->updateSong();
            });
            m_mainLayer->addChild(m_song);
        }
        // The same lists as in the song menu of the game
        bool const lists = chooseSong && online::allowed(online::Feature::SongLists);
        if (lists) {
            m_song->setPosition({116, 46});
            auto add = [&](char const* label, char const* background, float x, SEL_MenuHandler callback, char const* id) {
                auto sprite = ButtonSprite::create(label, "bigFont.fnt", background, 0.6f);
                sprite->setScale(0.4f);
                auto button = CCMenuItemSpriteExtra::create(sprite, this, callback);
                button->setPosition({x, 46});
                button->setID(id);
                m_buttonMenu->addChild(button);
            };
            add("NCS", "GJ_button_02.png", 172, menu_selector(BuildPopup::onNCS), "ncs");
            add("Saved", "GJ_button_01.png", 209, menu_selector(BuildPopup::onSaved), "saved-songs");
        }
        if (chooseSong && online::allowed(online::Feature::GameSong)) {
            auto sprite = ButtonSprite::create("Main Game Song", "bigFont.fnt", "GJ_button_04.png", 0.6f);
            sprite->setScale(0.4f);
            auto songs = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(BuildPopup::onGameSong));
            songs->setPosition({lists ? 272.f : 240.f, 46});
            songs->setID("game-song");
            m_buttonMenu->addChild(songs);
            if (online::allowed(online::Feature::NewgroundsMusic)) {
                // Tapping "Automatic" switches between the songs of the game and songs of Newgrounds.
                m_track = CCLabelBMFont::create("", "goldFont.fnt");
                m_trackButton = CCMenuItemSpriteExtra::create(m_track, this, menu_selector(BuildPopup::onAutoSource));
                m_trackButton->setID("auto-music-source");
                m_trackButton->setTag(lists ? 320 : 292);
                m_buttonMenu->addChild(m_trackButton);
            } else {
                m_track = text(m_mainLayer, "", {lists ? 320.f : 292.f, 46}, 0.35f, "goldFont.fnt", {0, 0.5f});
            }
            this->updateSong();
        } else if (chooseSong) {
            text(m_mainLayer, "The level follows the beat of this song. Empty = automatic.", {192, 46}, 0.5f, "chatFont.fnt", {0, 0.5f})->limitLabelWidth(208, 0.5f, 0.1f);
        }

        m_status = text(m_mainLayer, "", {20, 19}, 0.6f, "chatFont.fnt", {0, 0.5f});
        auto remove = ButtonSprite::create("Remove Level", "bigFont.fnt", "GJ_button_06.png", 0.6f);
        remove->setScale(0.5f);
        auto button = CCMenuItemSpriteExtra::create(remove, this, menu_selector(BuildPopup::onRemove));
        button->setPosition({368, 19});
        button->setID("remove-built");
        if (online::allowed(online::Feature::Macro)) {
            auto sprite = ButtonSprite::create("Macro", "bigFont.fnt", "GJ_button_02.png", 0.6f);
            sprite->setScale(0.5f);
            auto macro = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(BuildPopup::onMacro));
            macro->setPosition({288, 19});
            macro->setID("macro");
            m_buttonMenu->addChild(macro);
        }
        m_buttonMenu->addChild(button);
        this->setStatus("Click a difficulty to build a level.");
        return true;
    }

    void BuildPopup::setStatus(std::string const& value, ccColor3B color) {
        m_status->setString(value.c_str());
        m_status->setColor(color);
        m_status->limitLabelWidth(online::allowed(online::Feature::Macro) ? 225.f : 300.f, 0.6f, 0.1f);
    }

    void BuildPopup::updateLength() {
        int s = buildOptions().seconds;
        m_length->setString(fmt::format("{}:{:02}", s / 60, s % 60).c_str());
    }

    void BuildPopup::onLength(CCObject* sender) {
        int at = 0, count = static_cast<int>(kLengths.size());
        while (at + 1 < count && kLengths[at] != buildOptions().seconds) ++at;
        buildOptions().seconds = kLengths[(at + sender->getTag() + count) % count];
        this->updateLength();
    }

    /// Everything random. The options in the menu stay the way they are.
    void BuildPopup::onSurprise(CCObject*) {
        if (m_busy) return;
        std::random_device device;
        auto roll = [&](int n) { return static_cast<int>(device() % static_cast<unsigned>(n)); };
        auto o = buildOptions();
        o.seconds = 30 + roll(10) * 10;
        o.space = roll(16) / 10.f;
        o.speedChanges = roll(5) > 0;
        o.perfect = {};
        do for (auto& mode : o.modes) mode = roll(5) < 3; while (std::none_of(o.modes.begin(), o.modes.end(), [](bool on) { return on; }));
        auto difficulty = static_cast<Difficulty>(roll(kDifficultyCount));
        this->build(difficulty);
        m_surprise = std::move(o);
    }

    void BuildPopup::onPlatformer(CCObject*) {
        if (m_busy) return;
        auto open = m_platformer;
        this->onClose(nullptr);
        open();
    }

    void BuildPopup::onDifficulty(CCObject* sender) { this->build(static_cast<Difficulty>(sender->getTag())); }

    void BuildPopup::build(Difficulty difficulty) {
        if (m_busy) return;
        m_surprise.reset();
        auto count = editor::findBuilt(m_editor).size();
        if (!count) return this->start(difficulty);
        createQuickPopup("Build Level", "The level that was <cy>built before</c> and its decoration are replaced.\nA backup is made first.", "Cancel", "Build",
            [self = Ref<BuildPopup>(this), difficulty](auto, bool yes) { if (yes) self->start(difficulty); });
    }

    void BuildPopup::start(Difficulty difficulty) {
        if (m_busy) return;
        m_busy = true;
        m_difficulty = difficulty;
        int id = online::allowed(online::Feature::SongId) ? buildOptions().songID : 0;
        if (id > 0 && !music::isReady(id)) return this->getSong(id);
        // A song of Newgrounds has to be there before the level can follow its beat.
        if (this->newgroundsMusic() && m_ngSong >= 0) {
            for (int i = 0; i < 8 && (!m_ngSong || std::find(m_ngFailed.begin(), m_ngFailed.end(), m_ngSong) != m_ngFailed.end()); ++i) {
                m_ngSong = music::newgroundsFor(currentConfig().style, static_cast<float>(difficulty), std::random_device {}());
            }
            log::info("Newgrounds song: {}", m_ngSong);
            if (!music::isReady(m_ngSong)) return this->getSong(m_ngSong);
        }
        this->setStatus(fmt::format("Building and testing a level ({})... Remove Level stops it.", kDifficultyNames[static_cast<size_t>(difficulty)]));
        // The text has to be drawn first.
        this->scheduleOnce(schedule_selector(BuildPopup::run), 0.05f);
    }

    // Downloading goes through the game itself, the same as its own song menu.
    void BuildPopup::getSong(int id) {
        m_waiting = id;
        m_waited = 0;
        m_asked = false;
        this->setStatus(fmt::format("Looking up song {}...", id));
        auto manager = MusicDownloadManager::sharedState();
        manager->addMusicDownloadDelegate(this);
        this->schedule(schedule_selector(BuildPopup::waitForSong), 0.2f);
        if (manager->getSongInfoObject(id)) {
            m_asked = true;
            manager->downloadSong(id);
        } else manager->getSongInfo(id, true);
    }

    void BuildPopup::loadSongInfoFinished(SongInfoObject* object) {
        if (!m_waiting || !object || object->m_songID != m_waiting || std::exchange(m_asked, true)) return;
        MusicDownloadManager::sharedState()->downloadSong(m_waiting);
    }
    void BuildPopup::loadSongInfoFailed(int id, GJSongError) { if (id == m_waiting) this->songFailed("was not found, or may not be used in Geometry Dash."); }
    void BuildPopup::downloadSongFailed(int id, GJSongError) { if (id == m_waiting) this->songFailed("could not be downloaded."); }

    void BuildPopup::songFailed(std::string const& why) {
        if (!m_waiting) return;
        int id = std::exchange(m_waiting, 0);
        this->unschedule(schedule_selector(BuildPopup::waitForSong));
        m_busy = false;
        // Only a song the mod chose itself: then a song of the game will do.
        if (id == m_ngSong) {
            // Another song of Newgrounds first, then a song of the game
            m_ngFailed.push_back(id);
            m_ngSong = m_ngFailed.size() < 3 ? 0 : -1;
            return this->start(m_difficulty);
        }
        this->setStatus(fmt::format("Song {} {}", id, why), {255, 110, 110});
    }

    void BuildPopup::waitForSong(float dt) {
        auto manager = MusicDownloadManager::sharedState();
        m_waited += dt;
        if (manager->isSongDownloaded(m_waiting)) {
            m_waiting = 0;
            this->unschedule(schedule_selector(BuildPopup::waitForSong));
            m_busy = false;
            return this->start(m_difficulty);
        }
        if (m_waited > 90) return this->songFailed("takes too long to download. Try again.");
        if (m_asked) this->setStatus(fmt::format("Downloading {}... {}%", music::titleOf(m_waiting), std::clamp(manager->getDownloadProgress(m_waiting), 0, 100)));
    }

    void BuildPopup::onExit() {
        if (m_stop) *m_stop = true;
        m_waiting = 0;
        MusicDownloadManager::sharedState()->removeMusicDownloadDelegate(this);
        Popup::onExit();
    }

    /// The song comes first, because the level is built on its beat. A song the user picked stays.
    void BuildPopup::chooseSong(float atLeast) {
        auto const& o = m_surprise ? *m_surprise : buildOptions();
        auto level = m_editor->m_level;
        int ownSong = online::allowed(online::Feature::SongId) ? o.songID : 0;
        int const ownTrack = online::allowed(online::Feature::GameSong) ? o.track : -1;
        bool const other = atLeast > 0;  // the one of the user is too short
        m_songName.clear();
        m_beat = {};
        if (ownSong > 0 && !other) {
            level->m_songID = ownSong;
            m_songName = music::titleOf(ownSong);
            m_beat = music::beatOf(m_editor);
        } else if (ownTrack >= 0 && !other) {
            level->m_songID = 0;
            level->m_audioTrack = ownTrack;
            m_songName = music::trackTitle(ownTrack);
            if (online::allowed(online::Feature::BeatSync)) m_beat = music::beatOf(m_editor);
        } else if (!other && m_ngSong > 0 && music::isReady(m_ngSong) && this->newgroundsMusic()) {
            level->m_songID = m_ngSong;
            m_songName = music::titleOf(m_ngSong);
            if (online::allowed(online::Feature::BeatSync)) m_beat = music::beatOf(m_editor);
        } else if (other || (o.music && online::allowed(online::Feature::AutoMusic))) {
            if (level->m_songID > 0 && (level->m_songID == s_lastNg || music::isOurs(level->m_songID))) level->m_songID = 0;  // ours from before, not one of the user
            float const seconds = other ? atLeast : o.endAtSong ? 0.f : o.seconds + m_editor->m_levelSettings->m_songOffset;
            if (other || !music::hasCustomSong(level)) m_songName = music::apply(level, currentConfig().style, static_cast<float>(m_difficulty), online::allowed(online::Feature::NewBuilder) ? seconds : 0);
            if (online::allowed(online::Feature::BeatSync)) m_beat = music::beatOf(m_editor);
        }
    }

    void BuildPopup::run(float) {
        auto const& o = m_surprise ? *m_surprise : buildOptions();
        auto level = m_editor->m_level;
        auto settings = m_editor->m_levelSettings;
        m_oldTrack = level->m_audioTrack;
        m_oldSong = level->m_songID;
        m_oldOffset = settings->m_songOffset;
        m_started = true;
        bool const everything = online::allowed(online::Feature::NewBuilder);
        if (everything) settings->m_songOffset = buildOptions().songOffset;
        this->chooseSong(0);
        float const length = everything ? music::lengthOf(level) : 0;
        if (length <= 0) return this->work(o.seconds);  // not known
        // The level itself goes on for a moment after the last part.
        float const left = length - settings->m_songOffset - 3;
        if (left < 10) {
            this->restoreSong();
            m_busy = m_started = false;
            return this->setStatus(fmt::format("The song is only {:.0f} seconds long. Let it start earlier.", length), {255, 190, 90});
        }
        if (o.endAtSong) return this->work(static_cast<int>(std::min(left, 300.f)));
        if (o.seconds > left + 2) {
            if (m_surprise) return this->work(static_cast<int>(left));  // a surprise asks nothing
            return this->askLength(left);
        }
        this->work(o.seconds);
    }

    /// The level would go on when the song is over.
    void BuildPopup::askLength(float left) {
        auto const& o = m_surprise ? *m_surprise : buildOptions();
        float const needed = o.seconds + m_editor->m_levelSettings->m_songOffset + 3;
        bool const others = music::longest() >= needed;
        auto time = [](float s) { return fmt::format("{}:{:02}", static_cast<int>(s) / 60, static_cast<int>(s) % 60); };
        auto message = fmt::format("The level would be <cy>{}</c>, but the song only lasts <cy>{}</c>.", time(static_cast<float>(o.seconds)), time(left));
        if (!others) message += "\nNo song of the game is that long. Use <cg>Song ID</c> for a longer one.";
        createQuickPopup("Song too short", message, "Shorter", others ? "Other song" : "Cancel", [self = Ref<BuildPopup>(this), left, needed, others](auto, bool second) {
            if (!self->m_busy) return;
            if (!second) return self->work(static_cast<int>(left));
            if (!others) return self->stop();
            self->chooseSong(needed);
            self->work((self->m_surprise ? *self->m_surprise : buildOptions()).seconds);
        });
    }

    void BuildPopup::restoreSong() {
        m_editor->m_level->m_audioTrack = m_oldTrack;
        m_editor->m_level->m_songID = m_oldSong;
        m_editor->m_levelSettings->m_songOffset = m_oldOffset;
    }

    void BuildPopup::work(int seconds) {
        auto const& o = m_surprise ? *m_surprise : buildOptions();
        BuildConfig config;
        config.seed = std::random_device {}();
        config.seconds = seconds;
        config.difficulty = m_difficulty;
        config.modes = o.modes;
        config.speedChanges = o.speedChanges;
        config.beat = m_beat;
        if (!online::allowed(online::Feature::SongBeat)) config.beat.hits.clear(), config.beat.change.clear(), config.beat.shift.clear(), config.beat.swing = BeatMap {}.swing;
        // A beat of your own: a BPM, or the lines you tapped in the song settings of the game
        if (online::allowed(online::Feature::NewBuilder) && online::allowed(online::Feature::BeatTap) && o.beatMode) {
            BeatMap own;
            if (o.beatMode == 1) {
                own = beatFromBpm(o.bpm, o.firstBeat);
                own.startAt(m_editor->m_levelSettings->m_songOffset);
            } else {
                own = beatFromTaps(guidelineTimes(m_editor->m_levelSettings->m_guidelineString.c_str()));
            }
            if (own.found()) {
                // How loud every part is still comes from the song, bar by bar at the time of the new bars
                if (m_beat.found() && !m_beat.energy.empty()) {
                    for (int bar = 0; bar < 2000; ++bar) {
                        double const time = own.offset + bar * own.period * 4;
                        int const old = static_cast<int>(std::floor((time - m_beat.offset) / (m_beat.period * 4)));
                        if (old >= static_cast<int>(m_beat.energy.size())) break;
                        own.energy.push_back(m_beat.energy[static_cast<size_t>(std::max(0, old))]);
                    }
                }
                config.beat = std::move(own);
            }
        }
        config.everything = online::allowed(online::Feature::NewBuilder);
        if (!config.everything) {
            config.modes[static_cast<size_t>(Mode::Cube)] = true;
            for (auto mode : {Mode::Robot, Mode::Spider, Mode::Swing}) config.modes[static_cast<size_t>(mode)] = false;
        } else {
            config.space = o.space;
            config.smooth = o.smooth;
            config.perfect = o.perfect;
            config.offIn = o.off;
            config.firework = o.firework;
            if (o.triggers && online::allowed(online::Feature::Triggers)) config.effects = o.effects & kAllEffects;
            config.rising = o.rising && online::allowed(online::Feature::GetsHarder);
            if (online::allowed(online::Feature::BossFight)) config.boss = static_cast<BossMode>(o.boss), config.bossStyle = currentConfig().style;
            if (o.newBoss && online::allowed(online::Feature::NewBoss)) config.bossSeed = o.bossSeed ? o.bossSeed : 1 + std::random_device {}() % 999999;
            if (!o.coins) config.off.insert(part::Coin);
        }
        auto ready = editor::checkLevel(m_editor, config);
        if (ready.isErr()) return this->place(ready, {});
        // A long level takes a while, so the game goes on in the meantime.
        m_stop = std::make_shared<std::atomic<bool>>(false);
        auto job = std::move(ready).unwrap();
        // A level at normal speed starts at the speed of the song. Another one was chosen by the player.
        static int s_ours = 0;
        if (job.everything && job.speedChanges && job.beat.found() && online::allowed(online::Feature::SongBeat)) {
            job.tempo = true;
            if (job.startSpeed == 0 || job.startSpeed == s_ours) job.startSpeed = s_ours = startSpeedOf(job.beat, job.difficulty);
        }
        job.stop = m_stop;
        this->retain();
        std::thread([this, job = std::move(job)]() mutable {
            auto level = buildWithBoss(job);
            queueInMainThread([this, job = std::move(job), level = std::move(level)]() mutable {
                if (!job.stopped() && this->isRunning()) this->place(Ok(std::move(job)), std::move(level));
                this->release();
            });
        }).detach();
    }

    void BuildPopup::place(Result<BuildConfig> const& ready, BuildResult built) {
        auto const& o = buildOptions();
        if (m_ngSong > 0) s_lastNg = m_ngSong;
        m_ngSong = 0;
        m_ngFailed.clear();
        m_busy = false;
        m_started = false;
        m_stop = nullptr;
        Result<BuildResult> result = ready.isErr() ? Result<BuildResult>(Err(ready.unwrapErr())) : editor::placeLevel(m_editor, ready.unwrap(), std::move(built), o.route && ready.unwrap().everything && online::allowed(online::Feature::Route));
        if (result.isErr()) {
            this->restoreSong();
            return this->setStatus(result.unwrapErr(), {255, 190, 90});
        }
        auto const& config = ready.unwrap();
        auto song = m_songName;
        bool musicAllowed = o.music && online::allowed(online::Feature::AutoMusic);
        int ownSong = online::allowed(online::Feature::SongId) ? o.songID : 0;
        if (config.beat.found()) song = fmt::format("{} ({:.0f} BPM, clicks on the beat)", song.empty() ? "your song" : song, config.beat.bpm());
        else if (ownSong > 0 || (o.track >= 0 && !song.empty())) song += ", but it has no steady beat to follow";
        else if (musicAllowed && online::allowed(online::Feature::BeatSync)) song = song.empty() ? "your song, but its beat was not found (is it downloaded?)" : song;
        auto message = fmt::format("{} level built", kDifficultyNames[static_cast<size_t>(m_difficulty)]);
        if (auto const& made = result.unwrap().perfect; config.perfect != std::array<int, 3> {}) {
            message += fmt::format("\nFrame perfects: {} at 60, {} at 120, {} at 240 FPS", made[0], made[1], made[2]);
            if (made != config.perfect) message += "\n(there was no room for more)";
        }
        if (auto const& boss = result.unwrap().boss) message += fmt::format("\nBoss: {} ({} lasers, {} blocks)", boss->name, boss->lasers, boss->blocks) + (config.bossSeed ? fmt::format("\nBoss seed: {}", config.bossSeed) : "");
        if (o.naming && online::allowed(online::Feature::RandomName)) {
            if (auto name = editor::nameLevel(m_editor, config.seed, static_cast<int>(m_difficulty)); !name.empty()) message += fmt::format("\nName: {}", name);
        }
        Notification::create(yfad::lang::tr(message), NotificationIcon::Success, 4.f)->show();
        Ref<BuildPopup> keep(this);
        auto done = std::move(m_done);
        this->onClose(nullptr);
        if (done) done(o.decorate, song);
    }

    /// Gives up the level that is being built or the song that is being downloaded.
    void BuildPopup::stop() {
        if (!m_busy) return;
        if (m_stop) {
            *m_stop = true;
            m_stop = nullptr;
        }
        if (!m_waiting && m_started) this->restoreSong();
        m_started = false;
        m_waiting = 0;
        m_ngSong = 0;
        m_ngFailed.clear();
        this->unscheduleAllSelectors();
        m_busy = false;
        this->setStatus("Stopped.", {255, 190, 90});
    }

    void BuildPopup::onExtras(CCObject*) { if (!m_busy) ExtrasPopup::open(); }
    void BuildPopup::onEffects(CCObject*) { if (!m_busy) EffectsPopup::open(); }

    void BuildPopup::onGameSong(CCObject*) {
        if (m_busy) return;
        SongPopup::open(buildOptions().track, [self = Ref<BuildPopup>(this)](int track) {
            auto& o = buildOptions();
            o.track = track;
            if (track >= 0) {
                o.songID = 0;
                self->m_song->setString("");
            }
            self->updateSong();
        });
    }

    // The lists belong to the game. They tell which song was chosen when they close.
    void BuildPopup::onNCS(CCObject*) {
        if (m_busy) return;
        auto browser = MusicBrowser::create(0, GJSongType::NCS);
        if (!browser) return;
        browser->m_delegate = this;
        browser->show();
    }

    void BuildPopup::musicBrowserClosed(MusicBrowser* browser) { if (browser->m_selectedCell) this->useSong(browser->m_songID); }

    void BuildPopup::onSaved(CCObject*) {
        if (m_busy) return;
        auto browser = GJSongBrowser::create();
        if (!browser) return;
        browser->m_delegate = this;
        CCScene::get()->addChild(browser, CCScene::get()->getHighestChildZ() + 1);
        browser->showLayer(false);
        m_saved = browser;
        this->schedule(schedule_selector(BuildPopup::addUseButtons), 0.1f);
    }

    /// Opened from here, the list of the game shows no USE button. Every song gets one, below the play button.
    void BuildPopup::addUseButtons(float) {
        if (!m_saved || !m_saved->getParent()) {
            m_saved = nullptr;
            return this->unschedule(schedule_selector(BuildPopup::addUseButtons));
        }
        std::vector<CustomSongWidget*> widgets;
        std::function<void(CCNode*)> look = [&](CCNode* node) {
            if (auto widget = typeinfo_cast<CustomSongWidget*>(node)) return widgets.push_back(widget);
            for (auto child : CCArrayExt<CCNode*>(node->getChildren())) look(child);
        };
        look(m_saved);
        for (auto widget : widgets) {
            auto menu = widget->m_buttonMenu;
            auto song = widget->m_songInfoObject;
            if (!menu || !song || menu->getChildByID("use"_spr)) continue;
            if (widget->m_selectSongBtn && widget->m_selectSongBtn->isVisible()) continue;
            auto del = widget->m_deleteBtn;
            if (!del || !del->isVisible()) continue;
            auto sprite = CCSprite::createWithSpriteFrameName("GJ_selectSongBtn_001.png");
            if (!sprite) continue;
            int const id = song->m_songID;
            auto use = CCMenuItemExt::createSpriteExtra(sprite, [self = Ref<BuildPopup>(this), id](CCMenuItemSpriteExtra*) {
                if (!self->m_saved) return;
                self->m_saved->m_songID = id;
                self->m_saved->m_selected = true;
                self->m_saved->exitLayer(nullptr);
            });
            use->setID("use"_spr);
            // Where the trash can was; the trash can gets small, next to it
            auto at = del->getPosition();
            sprite->setScale(del->getScaledContentSize().height / sprite->getContentSize().height);
            use->setContentSize(sprite->getScaledContentSize());
            sprite->setPosition(use->getContentSize() / 2);
            use->setPosition(at);
            menu->addChild(use);
            del->setScale(del->getScale() * 0.6f);
            del->m_baseScale = del->getScale();
            del->setPosition({at.x - use->getContentSize().width * 0.5f - del->getScaledContentSize().width * 0.5f - 6, at.y - use->getContentSize().height * 0.25f});
        }
    }

    void BuildPopup::dropDownLayerWillClose(GJDropDownLayer* layer) {
        if (auto browser = typeinfo_cast<GJSongBrowser*>(layer); browser && browser->m_selected) this->useSong(browser->m_songID);
    }

    void BuildPopup::useSong(int id) {
        if (id <= 0) return;
        buildOptions().songID = id;
        buildOptions().track = -1;
        m_song->setString(std::to_string(id));
        this->updateSong();
        this->setStatus(fmt::format("Song: {}", music::titleOf(id)));
    }

    void BuildPopup::updateSong() {
        if (!m_track) return;
        auto const& o = buildOptions();
        bool const ng = online::allowed(online::Feature::NewgroundsMusic);
        std::string const automatic = !ng ? "Automatic" : o.newgrounds ? "Auto: Newgrounds" : "Auto: Game songs";
        m_track->setString((o.track >= 0 ? music::trackTitle(o.track) : o.songID ? (music::isReady(o.songID) ? music::titleOf(o.songID) : std::string("Song ID")) : automatic).c_str());
        if (!m_trackButton) return m_track->limitLabelWidth(400 - m_track->getPositionX(), 0.35f, 0.05f);
        float const left = static_cast<float>(m_trackButton->getTag());
        m_track->limitLabelWidth(400 - left, 0.35f, 0.05f);
        auto const size = m_track->getScaledContentSize();
        m_trackButton->setContentSize(size);
        m_track->setPosition(size / 2);
        m_trackButton->setPosition({left + size.width / 2, 46});
    }

    void BuildPopup::onAutoSource(CCObject*) {
        if (m_busy) return;
        auto& o = buildOptions();
        // A song of your own goes first: tapping goes back to automatic.
        if (o.track >= 0 || o.songID) {
            o.track = -1, o.songID = 0;
            if (m_song) m_song->setString("");
        } else {
            o.newgrounds = !o.newgrounds;
        }
        this->updateSong();
        this->setStatus(o.newgrounds ? "Automatic music from Newgrounds: downloaded before the level is built." : "Automatic music from the songs of the game.");
    }

    bool BuildPopup::newgroundsMusic() const {
        auto const& o = m_surprise ? *m_surprise : buildOptions();
        bool const own = (online::allowed(online::Feature::SongId) && o.songID > 0) || (online::allowed(online::Feature::GameSong) && o.track >= 0);
        return !own && o.music && buildOptions().newgrounds && online::allowed(online::Feature::AutoMusic) && online::allowed(online::Feature::NewgroundsMusic);
    }

    void BuildPopup::onParts(CCObject*) { if (!m_busy) PartsPopup::open(); }

    void BuildPopup::onBeat(CCObject*) {
        if (m_busy) return;
        BeatPopup::open(m_editor, [self = Ref<BuildPopup>(this)] { self->updateBeat(); });
    }

    /// The button says which beat is used.
    void BuildPopup::updateBeat() {
        if (!m_beatButton) return;
        auto const& o = buildOptions();
        auto name = o.beatMode == 1 ? fmt::format("Beat: {:g} BPM", o.bpm) : o.beatMode == 2 ? std::string("Beat: My lines") : std::string("Beat: Auto");
        auto sprite = ButtonSprite::create(name.c_str(), "bigFont.fnt", o.beatMode ? "GJ_button_01.png" : "GJ_button_04.png", 0.6f);
        sprite->setScale(0.4f);
        m_beatButton->setNormalImage(sprite);
        m_beatButton->setContentSize(sprite->getScaledContentSize());
    }

    /// A .gdr file of the level that was built last, named after the level, for bots such as xdBot
    void BuildPopup::onMacro(CCObject*) {
        if (m_busy) return;
        Ref<BuildPopup> self = this;
        macro::MacroPopup::open(m_editor, [self](std::string const& text, ccColor3B color) { self->setStatus(text, color); });
    }

    void BuildPopup::onRemove(CCObject*) {
        this->stop();
        auto count = editor::findBuilt(m_editor).size();
        if (!count) return this->setStatus("There is no built level here.", {255, 190, 90});
        createQuickPopup("Remove Level", fmt::format("Remove the <cy>{}</c> blocks, spikes and portals that were built, and their decoration?\nYour own objects stay.", count), "Cancel", "Remove",
            [self = Ref<BuildPopup>(this)](auto, bool yes) {
                if (!yes) return;
                auto removed = editor::removeBuilt(self->m_editor);
                if (removed.isErr()) return self->setStatus(removed.unwrapErr(), {255, 110, 110});
                self->setStatus(fmt::format("Removed {} objects.", removed.unwrap()), {130, 255, 130});
            });
    }

    void BuildPopup::onClose(CCObject* sender) {
        if (m_busy) return;
        storeOptions();
        Popup::onClose(sender);
    }
}
