#pragma once
#include "Platformer.hpp"
#include "StylePresets.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/TextInput.hpp>
#include "Compat.hpp"

namespace yfad {
    struct PlatformerOptions {
        int kind = 0;         // platformer::Kind
        int rooms = 10;
        int seed = 0;         // 0 = another level every time
        int howMany = -1;     // checkpoints in an Obby or Only Up; -1: what fits the difficulty
        bool checkpoints = true, moving = true, decorate = true, music = true;
        int musicFrom = 0;    // 0 = both, 1 = songs of the game, 2 = Newgrounds
    };
    /// Kept while the game runs and saved with the mod.
    PlatformerOptions& platformerOptions();

    /// The theme that goes with a seed: a mountain, a cave, a volcano, ... Never the same twice in a row.
    struct Scenery { char const* name; GenerationConfig look; };
    Scenery sceneryOf(uint64_t seed, bool newStyles);
    int sceneryCount();

    /// The platformer tab of Build Level
    class PlatformerPopup : public geode::Popup {
    public:
        /// Called after a level was built, with its theme when it has to be decorated.
        using Done = std::function<void(std::optional<GenerationConfig> look)>;
        static PlatformerPopup* open(LevelEditorLayer* layer, Done done, std::function<void()> normal);
        void build(Difficulty difficulty);

    protected:
        bool init(LevelEditorLayer* layer, Done done, std::function<void()> normal);
        void onClose(cocos2d::CCObject* sender) override;
        void onExit() override;

    private:
        void onKind(cocos2d::CCObject* sender);
        void onDifficulty(cocos2d::CCObject* sender);
        void onNormal(cocos2d::CCObject* sender);
        void onRemove(cocos2d::CCObject* sender);
        void start(Difficulty difficulty);
        void place(platformer::Config const& config, platformer::Level const& level);
        void showKinds();
        void setStatus(std::string const& text, cocos2d::ccColor3B color = {255, 255, 255});

        LevelEditorLayer* m_editor = nullptr;
        Done m_done;
        std::function<void()> m_normal;
        cocos2d::CCLabelBMFont* m_status = nullptr;
        cocos2d::CCLabelBMFont* m_about = nullptr;
        cocos2d::CCMenu* m_kinds = nullptr;
        cocos2d::CCNode* m_checks = nullptr;
        geode::TextInput* m_roomsInput = nullptr;
        geode::TextInput* m_checksInput = nullptr;
        std::shared_ptr<std::atomic<bool>> m_stop;  // of the level that is being built
        bool m_busy = false;
    };
}
