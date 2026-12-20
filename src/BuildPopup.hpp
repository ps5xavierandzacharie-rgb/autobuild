#pragma once
#include "LevelBuilder.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/TextInput.hpp>
#include "Compat.hpp"

namespace yfad {
    struct BuildOptions {
        int seconds = 60;
        std::array<bool, kModeCount> modes {true, true, true, true, true, true, true, true};
        bool speedChanges = true;
        bool decorate = true;
        bool music = true;
        std::array<std::set<int>, kModeCount> off;  // orbs, pads and portals that are not used in every form
        bool coins = true;
        bool firework = true;          // orbs in the ship that are not needed
        bool endAtSong = false;        // as long as the song
        float songOffset = 0;          // where the song starts, in seconds; belongs to the level
        float space = 1;               // between two forms; 1 = normal
        bool smooth = true;            // changes form in the air
        std::array<int, 3> perfect {}; // frame perfect clicks at 60, 120 and 240 FPS
        int songID = 0;  // 0 = no song of your own
        bool triggers = true;          // effects with triggers, see Effects.hpp
        uint32_t effects = 0xffffffff; // which ones
        bool route = false;            // dots that show one way through the level
        bool rising = false;           // harder and harder
        int boss = 0;                  // BossMode
        bool newBoss = true;           // another boss every time instead of the one of the theme
        int bossSeed = 0;              // always this new one; 0 = a random one
        bool naming = false;           // a random name when the level has none
        int track = -1;  // song of a main level, or -1
        bool newgrounds = false;       // automatic music from Newgrounds instead of the songs of the game
        int beatMode = 0;              // 0 = found by the mod, 1 = the BPM below, 2 = the guidelines of the level
        float bpm = 120;
        float firstBeat = 0;           // in the song, in seconds
    };
    /// Kept while the game runs and saved with the mod.
    BuildOptions& buildOptions();

    /// One button for every difficulty. A click builds a level.
    class BuildPopup : public geode::Popup, public MusicDownloadDelegate, public MusicBrowserDelegate, public GJDropDownLayerDelegate {
    public:
        /// Called after a level was built; the song is empty when the music stayed the same.
        using Done = std::function<void(bool decorate, std::string const& song)>;
        static BuildPopup* open(LevelEditorLayer* layer, Done done, std::function<void()> platformer = nullptr);
        void build(Difficulty difficulty);
        void stop();
        void useSong(int id);

    protected:
        bool init(LevelEditorLayer* layer, Done done);
        void onClose(cocos2d::CCObject* sender) override;

    private:
        void onDifficulty(cocos2d::CCObject* sender);
        void onLength(cocos2d::CCObject* sender);
        void onSurprise(cocos2d::CCObject* sender);
        void onPlatformer(cocos2d::CCObject* sender);
        void onBeat(cocos2d::CCObject* sender);
        void addUseButtons(float);
        geode::Ref<GJSongBrowser> m_saved;
        void updateBeat();
        CCMenuItemSpriteExtra* m_beatButton = nullptr;
        void onParts(cocos2d::CCObject* sender);
        void onEffects(cocos2d::CCObject* sender);
        void onExtras(cocos2d::CCObject* sender);
        void onGameSong(cocos2d::CCObject* sender);
        void updateSong();
        void onAutoSource(cocos2d::CCObject* sender);
        bool newgroundsMusic() const;
        void onNCS(cocos2d::CCObject* sender);
        void onSaved(cocos2d::CCObject* sender);
        void musicBrowserClosed(MusicBrowser* browser) override;
        void dropDownLayerWillClose(GJDropDownLayer* layer) override;
        void onRemove(cocos2d::CCObject* sender);
        void start(Difficulty difficulty);
        void run(float);
        void chooseSong(float atLeast);
        void askLength(float left);
        void restoreSong();
        void work(int seconds);
        void getSong(int id);
        void waitForSong(float);
        void songFailed(std::string const& why);
        void loadSongInfoFinished(SongInfoObject* object) override;
        void loadSongInfoFailed(int id, GJSongError error) override;
        void downloadSongFailed(int id, GJSongError error) override;
        void onExit() override;
        void setStatus(std::string const& text, cocos2d::ccColor3B color = {255, 255, 255});
        void place(geode::Result<BuildConfig> const& config, BuildResult level);
        void updateLength();

        LevelEditorLayer* m_editor = nullptr;
        Done m_done;
        std::function<void()> m_platformer;  // opens the other tab
        cocos2d::CCLabelBMFont* m_length = nullptr;
        cocos2d::CCLabelBMFont* m_status = nullptr;
        std::optional<BuildOptions> m_surprise;  // random options, for one level
        Difficulty m_difficulty = Difficulty::Easy;
        geode::TextInput* m_song = nullptr;
        cocos2d::CCLabelBMFont* m_track = nullptr;
        int m_waiting = 0;        // id of the song that is being downloaded
        int m_ngSong = 0;
        void onMacro(cocos2d::CCObject*);
        std::vector<int> m_ngFailed;  // songs of Newgrounds that could not be downloaded this time
        CCMenuItemSpriteExtra* m_trackButton = nullptr;
        float m_waited = 0;
        bool m_asked = false;     // the download itself was started
        bool m_busy = false;
        std::shared_ptr<std::atomic<bool>> m_stop;  // of the level that is being built
        int m_oldTrack = 0, m_oldSong = 0;
        std::string m_songName;
        BeatMap m_beat;
        float m_oldOffset = 0;
        bool m_started = false;  // the song of the level was changed
    };
}
