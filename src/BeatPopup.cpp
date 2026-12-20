#include "BeatPopup.hpp"
#include "Language.hpp"
#include "Beat.hpp"
#include "BuildPopup.hpp"
#include "Fit.hpp"
#include "Stepper.hpp"

using namespace geode::prelude;

namespace yfad {
    static CCLabelBMFont* label(CCNode* parent, std::string const& value, CCPoint pos, float scale, char const* font = "bigFont.fnt", CCPoint anchor = {0.5f, 0.5f}) {
        auto l = CCLabelBMFont::create(value.c_str(), font);
        l->setScale(scale);
        l->setAnchorPoint(anchor);
        l->setPosition(pos);
        parent->addChild(l);
        return l;
    }

    BeatPopup* BeatPopup::open(LevelEditorLayer* editor, std::function<void()> changed) {
        auto popup = new BeatPopup;
        if (!popup->init(editor, std::move(changed))) {
            delete popup;
            return nullptr;
        }
        popup->autorelease();
        popup->Popup::show();
        return popup;
    }

    bool BeatPopup::init(LevelEditorLayer* editor, std::function<void()> changed) {
        if (!Popup::init(330.f, 210.f)) return false;
        yfad::lang::attach(this);
        yfad::fitToScreen(this);
        m_editor = editor;
        m_changed = std::move(changed);
        this->setID("beat-popup"_spr);
        this->setTitle("Beat", "goldFont.fnt", 0.75f, 16.f);
        auto& o = buildOptions();

        m_modes = CCMenu::create();
        m_modes->setPosition({0, 0});
        m_mainLayer->addChild(m_modes);

        label(m_mainLayer, "BPM", {26, 128}, 0.35f, "bigFont.fnt", {0, 0.5f});
        m_bpm = TextInput::create(70.f, "120", "chatFont.fnt");
        m_bpm->setCommonFilter(CommonFilter::Float);
        m_bpm->setMaxCharCount(6);
        m_bpm->setScale(0.7f);
        m_bpm->setPosition({102, 128});
        m_bpm->setID("bpm");
        m_bpm->setString(fmt::format("{:g}", o.bpm));
        m_bpm->setCallback([](std::string const& v) { if (float n = static_cast<float>(std::atof(v.c_str())); n >= 20 && n <= 400) buildOptions().bpm = n; });
        m_mainLayer->addChild(m_bpm);
        yfad::addSteps(m_mainLayer, {69, 128}, {135, 128}, [this](int dir) {
            float const n = std::clamp(std::round(buildOptions().bpm) + dir, 20.f, 400.f);
            m_bpm->setString(fmt::format("{:g}", n), true);
        }, 0.34f);

        label(m_mainLayer, "First beat", {160, 128}, 0.3f, "bigFont.fnt", {0, 0.5f});
        m_first = TextInput::create(70.f, "0 s", "chatFont.fnt");
        m_first->setCommonFilter(CommonFilter::Float);
        m_first->setMaxCharCount(6);
        m_first->setScale(0.7f);
        m_first->setPosition({270, 128});
        m_first->setID("first-beat");
        if (o.firstBeat > 0) m_first->setString(fmt::format("{:g}", o.firstBeat));
        m_first->setCallback([](std::string const& v) { buildOptions().firstBeat = std::clamp(static_cast<float>(std::atof(v.c_str())), 0.f, 600.f); });
        m_mainLayer->addChild(m_first);
        yfad::addSteps(m_mainLayer, {237, 128}, {303, 128}, [this](int dir) {
            float const n = std::clamp(std::round((buildOptions().firstBeat + dir * 0.05f) * 100) / 100, 0.f, 600.f);
            m_first->setString(fmt::format("{:g}", n), true);
        }, 0.34f);

        // The tool of the game: play the song and tap along
        auto sprite = ButtonSprite::create("Find BPM", "bigFont.fnt", "GJ_button_02.png", 0.6f);
        sprite->setScale(0.5f);
        auto find = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(BeatPopup::onFind));
        find->setPosition({165, 100});
        find->setID("find-bpm");
        m_buttonMenu->addChild(find);

        m_about = label(m_mainLayer, "", {165, 56}, 0.55f, "chatFont.fnt");
        this->show(o.beatMode);
        return true;
    }

    void BeatPopup::show(int mode) {
        buildOptions().beatMode = mode;
        m_modes->removeAllChildren();
        constexpr std::array names {"Auto", "BPM", "My lines"};
        for (int i = 0; i < 3; ++i) {
            auto sprite = ButtonSprite::create(names[i], 70, true, "bigFont.fnt", i == mode ? "GJ_button_01.png" : "GJ_button_04.png", 26, 0.6f);
            sprite->setScale(0.7f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(BeatPopup::onMode));
            button->setTag(i);
            button->setID(fmt::format("mode-{}", i));
            button->setPosition({75.f + i * 90, 166});
            m_modes->addChild(button);
        }
        std::string about;
        if (mode == 0) about = "The mod listens to the song and finds the beat by itself.";
        else if (mode == 1) about = "Clicks fall on this BPM, counted from the first beat (seconds in the song).\nFind BPM: the song plays, tap along and the game counts.";
        else {
            auto const lines = guidelineTimes(m_editor->m_levelSettings->m_guidelineString.c_str());
            about = fmt::format("Clicks fall on the lines you tapped: {} lines in this level.\nMake them in the editor: Song settings, Create Lines, tap along.", lines.size());
            if (lines.size() < 4) about += "\nAt least 4 lines are needed; until then the mod finds the beat.";
        }
        m_about->setString(about.c_str());
        m_about->limitLabelWidth(300, 0.55f, 0.1f);
        for (auto input : {m_bpm, m_first}) input->setEnabled(mode == 1);
        if (m_changed) m_changed();
    }

    void BeatPopup::onMode(CCObject* sender) { this->show(sender->getTag()); }

    void BeatPopup::onFind(CCObject*) {
        int song = buildOptions().songID ? buildOptions().songID : m_editor->m_level->m_songID;
        if (song <= 0) {
            m_about->setString("Find BPM needs a song ID. Choose one in Build Level first.");
            m_about->limitLabelWidth(300, 0.55f, 0.1f);
            return;
        }
        auto finder = FindBPMLayer::create(song);
        if (!finder) return;
        finder->show();
        m_finder = finder;
        this->schedule(schedule_selector(BeatPopup::waitForFinder), 0.25f);
    }

    /// The tool of the game closed: take over what it counted.
    void BeatPopup::waitForFinder(float) {
        if (!m_finder || m_finder->getParent()) return;
        this->unschedule(schedule_selector(BeatPopup::waitForFinder));
        auto finder = static_cast<FindBPMLayer*>(m_finder.data());
        int const bpm = finder->m_beatsPerMinute;
        float const first = finder->m_startOffset;
        m_finder = nullptr;
        if (bpm < 20 || bpm > 400) return;
        m_bpm->setString(std::to_string(bpm), true);
        m_first->setString(fmt::format("{:.2f}", std::max(0.f, first)), true);
        this->show(1);
    }

    void BeatPopup::onClose(CCObject* sender) {
        this->unschedule(schedule_selector(BeatPopup::waitForFinder));
        if (m_changed) m_changed();
        Popup::onClose(sender);
    }
}
