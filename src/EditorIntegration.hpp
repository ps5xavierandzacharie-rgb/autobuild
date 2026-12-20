#pragma once
#include "DecorationGenerator.hpp"
#include "LevelBuilder.hpp"
#include "Platformer.hpp"
#include "Effects.hpp"
#include <Geode/Geode.hpp>

namespace yfad {
    /// Reads from and writes to the real Level Editor.
    namespace editor {
        /// Editor y coordinate of the ground; object strings and the generator count from there.
        constexpr float kGroundY = 90.f;

        /// Existing generated objects are skipped, as if they were not there.
        /// With noHitbox, square blocks without a hitbox count as real ones. Deco Blocks always do.
        std::vector<ObjInfo> readLevel(LevelEditorLayer* layer, bool noHitbox = false);
        std::vector<GameObject*> findGenerated(LevelEditorLayer* layer);
        bool isGenerated(GameObject* object);

        struct RemoveResult { size_t removed = 0; };
        /// Removes generated objects only, as one undoable action.
        RemoveResult removeGenerated(LevelEditorLayer* layer);

        /// Undoes the last generation. Fails when the user changed the level afterwards.
        geode::Result<> undoGeneration(LevelEditorLayer* layer);

        /// Objects placed by the level builder.
        std::vector<GameObject*> findBuilt(LevelEditorLayer* layer);
        /// Builds a playable level. Only in a level without gameplay of its own; a level that was built
        /// before is replaced. Makes a backup first and can be undone in the editor.
        geode::Result<BuildResult> buildLevel(LevelEditorLayer* layer, BuildConfig config);
        /// The same in three steps, because the middle one (LevelBuilder::build) may run on another thread.
        geode::Result<BuildConfig> checkLevel(LevelEditorLayer* layer, BuildConfig config, bool platformer = false);
        geode::Ref<cocos2d::CCArray> placeTriggers(LevelEditorLayer* layer, std::vector<EffectTrigger> const& list);
        geode::Result<BuildResult> placeLevel(LevelEditorLayer* layer, BuildConfig const& config, BuildResult level, bool route = false);
        /// A platformer level of Platformer.hpp. Switches the level to platformer mode.
        geode::Result<size_t> placePlatformer(LevelEditorLayer* layer, platformer::Config const& config, platformer::Level const& level, int bossStyle, uint32_t bossSeed);
        /// Gives a level that is still called "Unnamed" a name. Empty when it already had one.
        std::string nameLevel(LevelEditorLayer* layer, uint64_t seed, int difficulty);
        geode::Result<size_t> removeBuilt(LevelEditorLayer* layer);

        bool isPlaytesting(LevelEditorLayer* layer);
        /// The last level placed with placeLevel, with its solution
        std::optional<BuildResult>& lastPlaced();
        /// Its settings, and the level it was placed in
        std::optional<BuildConfig>& lastConfig();
        GJGameLevel*& lastLevel();
        /// The last platformer level placed with placePlatformer
        std::optional<platformer::Level>& lastPlatformer();
        /// Must be called when an editor opens; undo information belongs to one editor session.
        void resetSession();
    }

    struct JobResult {
        size_t placed = 0, rejected = 0, replaced = 0, dropped = 0;
        std::string error;
        bool ok() const { return error.empty(); }
    };

    /// Places a generation in the editor, spread over several frames.
    class GenerationJob : public cocos2d::CCNode {
    public:
        using Progress = std::function<void(size_t placed, size_t total)>;
        using Done = std::function<void(JobResult const&)>;

        static GenerationJob* start(LevelEditorLayer* layer, GenerationConfig const& config, Progress progress, Done done);
        static bool isBusy();
        /// Stops a running job. What it placed already stays, so it can be removed like the rest.
        static void stop();

        void update(float dt) override;
        void onExit() override;

    private:
        bool init(LevelEditorLayer* layer, GenerationConfig const& config);
        bool prepare();
        void finish();
        std::string serialize(Placement const& o) const;
        int layerOf(Placement const& o) const { return std::max(0, o.backdrop ? m_config.backgroundLayer : m_config.editorLayer); }

        LevelEditorLayer* m_layer = nullptr;
        GenerationConfig m_config;
        std::vector<Placement> m_queue;
        std::vector<std::vector<int>> m_follows;  // groups of what moves along
        size_t m_next = 0;
        geode::Ref<cocos2d::CCArray> m_created;
        std::vector<int> m_channels;      // for every role, first of the menu and then of m_styles
        std::vector<int> m_styles;        // styles of Deco Blocks
        int m_group = 0;
        bool m_prepared = false, m_finished = false;
        JobResult m_result;
        Progress m_progress;
        Done m_done;
    };
}
