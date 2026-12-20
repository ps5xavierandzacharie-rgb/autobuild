#include "DailyPopup.hpp"
#include "Language.hpp"
#include "Fit.hpp"
#include "Boss.hpp"
#include "EditorIntegration.hpp"
#include "MusicSelector.hpp"
#include "Textures.hpp"
#include <thread>

using namespace geode::prelude;

namespace yfad {
namespace {
    constexpr std::array kFaces {1, 2, 3, 4, 5, 7, 8, 6, 9, 10};

    CCLabelBMFont* text(CCNode* parent, std::string const& value, CCPoint pos, float scale, char const* font = "bigFont.fnt", CCPoint anchor = {0.5f, 0.5f}) {
        auto label = CCLabelBMFont::create(value.c_str(), font);
        label->setScale(scale);
        label->setAnchorPoint(anchor);
        label->setPosition(pos);
        parent->addChild(label);
        return label;
    }

    /// Stays over the editor while the level is put in it, so nothing can be clicked.
    class Cover : public Popup {
        CCLabelBMFont* m_text = nullptr;
        bool init() override {
            if (!Popup::init(260.f, 90.f)) return false;
            yfad::lang::attach(this);
        yfad::fitToScreen(this);
            this->setTitle("Daily Challenge", "goldFont.fnt", 0.65f, 18.f);
            m_closeBtn->setVisible(false);
            m_text = text(m_mainLayer, "Putting the level together...", {130, 38}, 0.6f, "chatFont.fnt");
            return true;
        }
        void onClose(CCObject*) override {}
    public:
        static Cover* open() {
            auto popup = new Cover;
            if (!popup->init()) {
                delete popup;
                return nullptr;
            }
            popup->autorelease();
            popup->show();
            return popup;
        }
        void say(std::string const& value) { m_text->setString(value.c_str()); }
    };

    /// Puts the finished level in a new one, through the editor of the game.
    class Maker : public CCNode {
        daily::Plan m_plan;
        BuildConfig m_config;
        BuildResult m_built;
        Ref<GJGameLevel> m_level;
        Ref<Cover> m_cover;
        LevelEditorLayer* m_editor = nullptr;
        int m_waited = 0;

        void later(SEL_SCHEDULE what, float time) { CCScheduler::get()->scheduleSelector(what, this, time, 0, 0.f, false); }
        void finish() { m_level = nullptr, m_cover = nullptr, m_editor = nullptr, m_built = {}; }
        void fail(std::string const& why) {
            if (m_cover) m_cover->removeFromParent();
            FLAlertLayer::create("Daily Challenge", "The level could not be made:\n" + why, "OK")->show();
            this->finish();
        }
        void place(float) {
            m_editor = LevelEditorLayer::get();
            if (!m_editor || !CCScene::get()->getChildByType<LevelEditorLayer>(0)) {  // still opening
                if (++m_waited < 60) return;  // comes back
                CCScheduler::get()->unscheduleSelector(schedule_selector(Maker::place), this);
                return this->finish();
            }
            CCScheduler::get()->unscheduleSelector(schedule_selector(Maker::place), this);
            m_cover = Cover::open();
            auto placed = editor::placeLevel(m_editor, m_config, std::move(m_built));
            if (placed.isErr()) return this->fail(placed.unwrapErr());
            auto look = GenerationConfig::forStyle(m_plan.style);
            look.seed = m_plan.seed;
            bool const started = GenerationJob::start(m_editor, look, [this](size_t done, size_t total) {
                if (m_cover) m_cover->say(fmt::format("Decorating... {}%", done * 100 / std::max<size_t>(total, 1)));
            }, [this](JobResult const& result) {
                if (!result.ok()) return this->fail(result.error);
                this->later(schedule_selector(Maker::save), 0.1f);
            });
            if (!started) this->fail("the decoration did not start.");
        }
        void save(float) {
            if (LevelEditorLayer::get() != m_editor) return this->finish();
            m_level->m_levelName = m_plan.levelName();
            m_level->m_levelDesc = "";
            auto pause = EditorPauseLayer::create(m_editor);
            pause->saveLevel();
            auto level = m_level;
            this->finish();
            if (DailyPopup::s_ready) return DailyPopup::s_ready(level);
            FMODAudioEngine::sharedEngine()->stopAllMusic(true);
            CCDirector::get()->replaceScene(CCTransitionFade::create(0.5f, EditLevelLayer::scene(level)));
        }
    public:
        static Maker* get() {
            static auto maker = [] { auto m = new Maker; m->init(); return m; }();
            return maker;
        }
        void start(daily::Plan const& plan, BuildConfig config, BuildResult built) {
            m_plan = plan, m_config = std::move(config), m_built = std::move(built), m_waited = 0;
            m_level = GameLevelManager::get()->createNewLevel();
            m_level->m_songID = 0;
            m_level->m_audioTrack = plan.track;
            CCDirector::get()->replaceScene(CCTransitionFade::create(0.3f, LevelEditorLayer::scene(m_level, false)));
            CCScheduler::get()->scheduleSelector(schedule_selector(Maker::place), this, 0.1f, kCCRepeatForever, 0.8f, false);
        }
    };
}

    DailyPopup* DailyPopup::open() {
        auto popup = new DailyPopup;
        if (!popup->init()) {
            delete popup;
            return nullptr;
        }
        popup->autorelease();
        popup->show();
        return popup;
    }

    GJGameLevel* DailyPopup::levelOf(daily::Plan const& plan) {
        auto const name = plan.levelName();
        for (auto level : CCArrayExt<GJGameLevel*>(LocalLevelManager::get()->m_localLevels)) if (std::string(level->m_levelName) == name) return level;
        return nullptr;
    }

    /// Days in a row that were finished. Today counts as soon as it is done.
    int DailyPopup::streak() {
        std::map<std::string, int> best;
        for (auto level : CCArrayExt<GJGameLevel*>(LocalLevelManager::get()->m_localLevels)) {
            std::string const name = level->m_levelName;
            if (name.starts_with("Daily ")) best[name] = std::max(best[name], level->m_normalPercent.value());
        }
        auto done = [&](int day) {
            auto it = best.find(daily::planOf(day).levelName());
            return it != best.end() && it->second >= 100;
        };
        int day = daily::today(), count = 0;
        if (!done(day)) --day;
        while (done(day)) --day, ++count;
        return count;
    }

    bool DailyPopup::init() {
        if (!Popup::init(340.f, 220.f)) return false;
        yfad::lang::attach(this);
        yfad::fitToScreen(this);
        m_plan = daily::planOf(daily::today());
        this->setID("daily-popup"_spr);
        this->setTitle("Daily Challenge", "goldFont.fnt", 0.75f, 18.f);
        auto back = NineSlice::create("square02b_001.png");
        back->setScale(0.5f);
        back->setContentSize({620, 196});
        back->setColor({0, 0, 0});
        back->setOpacity(75);
        back->setPosition({170, 132});
        m_mainLayer->addChild(back);

        size_t const difficulty = static_cast<size_t>(m_plan.difficulty);
        if (auto face = textures::frame(fmt::format("difficulty_{:02}_btn_001.png", kFaces[difficulty]).c_str())) {
            auto size = face->getContentSize();
            face->setScale(std::min(52.f / size.height, 66.f / size.width));
            face->setPosition({62, 140});
            m_mainLayer->addChild(face);
        }
        // The normal faces already have their name below them.
        if (m_plan.difficulty >= Difficulty::EasyDemon) text(m_mainLayer, kDifficultyNames[difficulty], {62, 97}, 0.35f)->limitLabelWidth(80, 0.35f, 0.1f);
        auto line = [&, y = 169.f](char const* name, std::string const& value, ccColor3B color = {255, 255, 255}) mutable {
            text(m_mainLayer, name, {112, y}, 0.4f, "goldFont.fnt", {0, 0.5f});
            auto label = text(m_mainLayer, value, {166, y}, 0.36f, "bigFont.fnt", {0, 0.5f});
            label->limitLabelWidth(152, 0.36f, 0.05f);
            label->setColor(color);
            y -= 15;
        };
        auto level = levelOf(m_plan);
        int const best = level ? level->m_normalPercent.value() : 0, days = streak();
        line("Date", m_plan.date);
        line("Theme", builtinStyles()[static_cast<size_t>(m_plan.style)].name);
        line("Song", music::trackTitle(m_plan.track));
        line("Boss", m_plan.boss == BossMode::None ? "None" : bossName(m_plan.style, m_plan.bossSeed) + (m_plan.boss == BossMode::End ? " (end)" : ""));
        line("Best", fmt::format("{}%", best), best >= 100 ? ccColor3B {130, 255, 130} : ccColor3B {255, 255, 255});
        line("Streak", fmt::format("{} day{}", days, days == 1 ? "" : "s"));

        auto sprite = ButtonSprite::create(level ? "Play" : "Make & Play", "goldFont.fnt", "GJ_button_01.png", 0.8f);
        sprite->setScale(0.8f);
        m_play = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(DailyPopup::onPlay));
        m_play->setPosition({170, 56});
        m_play->setID("play");
        m_buttonMenu->addChild(m_play);
        m_status = text(m_mainLayer, "Everybody with the mod gets this same level today.", {170, 30}, 0.55f, "chatFont.fnt");
        m_next = text(m_mainLayer, "", {170, 15}, 0.5f, "chatFont.fnt");
        m_next->setOpacity(170);
        this->tick(0);
        this->schedule(schedule_selector(DailyPopup::tick), 1.f);
        return true;
    }

    void DailyPopup::tick(float) {
        auto const left = 86400 - daily::secondsNow() % 86400;
        m_next->setString(fmt::format("Next one in {}:{:02}:{:02}", left / 3600, left / 60 % 60, left % 60).c_str());
    }

    void DailyPopup::onPlay(CCObject*) {
        if (m_busy) return;
        if (auto level = levelOf(m_plan)) CCDirector::get()->replaceScene(CCTransitionFade::create(0.5f, EditLevelLayer::scene(level)));
        else this->make();
    }

    void DailyPopup::make() {
        if (m_busy) return;
        m_busy = true;
        m_play->setVisible(false);
        m_status->setString("Listening to the song...");
        this->scheduleOnce(schedule_selector(DailyPopup::listen), 0.05f);  // the text has to be drawn first
    }

    void DailyPopup::listen(float) {
        auto config = daily::configOf(m_plan, music::beatOfGame(m_plan.track));
        m_stop = std::make_shared<std::atomic<bool>>(false);
        config.stop = m_stop;
        m_status->setString("Building and testing the level of today...");
        this->retain();
        std::thread([this, config = std::move(config)]() mutable {
            auto built = buildWithBoss(config);
            queueInMainThread([this, config = std::move(config), built = std::move(built)]() mutable {
                if (!config.stopped()) {
                    if (built.verified) Maker::get()->start(m_plan, std::move(config), std::move(built));
                    else m_status->setString("Something went wrong. Please try again."), m_play->setVisible(true), m_busy = false;
                }
                this->release();
            });
        }).detach();
    }

    void DailyPopup::onClose(CCObject* sender) {
        if (m_stop) *m_stop = true;
        Popup::onClose(sender);
    }
}
