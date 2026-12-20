#include "MusicSelector.hpp"
#include <ctime>
#include "Language.hpp"
#include "EditorIntegration.hpp"
#include "Online.hpp"
#include "StylePresets.hpp"
#include <random>

using namespace geode::prelude;

namespace yfad::music {
namespace {
    enum Mood { Bright = 1, Electronic = 2, Dark = 4 };
    struct Song { int track; float energy; int moods; };
    // The main levels, by how fast and heavy their music is
    constexpr std::array kSongs {
        Song {0, 0.5f, Bright},                 // Stereo Madness
        Song {1, 1.0f, Bright},                 // Back On Track
        Song {2, 1.5f, Bright | Electronic},    // Polargeist
        Song {3, 2.0f, Bright},                 // Dry Out
        Song {4, 2.5f, Electronic},             // Base After Base
        Song {5, 3.0f, Dark | Electronic},      // Can't Let Go
        Song {6, 3.0f, Bright},                 // Jumper
        Song {7, 3.5f, Electronic | Dark},      // Time Machine
        Song {8, 3.5f, Electronic | Bright},    // Cycles
        Song {9, 4.5f, Electronic},             // xStep
        Song {10, 5.0f, Electronic | Dark},     // Clutterfunk
        Song {11, 5.5f, Electronic | Bright},   // Theory of Everything
        Song {12, 5.0f, Electronic | Bright},   // Electroman Adventures
        Song {13, 7.5f, Dark},                  // Clubstep
        Song {14, 7.0f, Electronic},            // Electrodynamix
        Song {15, 6.0f, Electronic | Bright},   // Hexagon Force
        Song {16, 5.5f, Bright | Electronic},   // Blast Processing
        Song {17, 8.5f, Electronic | Dark},     // Theory of Everything 2
        Song {18, 6.5f, Electronic | Dark},     // Geometrical Dominator
        Song {19, 9.0f, Dark | Electronic},     // Deadlocked
        Song {20, 7.0f, Electronic | Bright},   // Fingerdash
    };

    // Songs of Newgrounds that the game may play; every id was looked up in the game itself.
    constexpr std::array kNewgrounds {
        Song {621134, 2.5f, Bright},                // TheFatRat - Unity
        Song {621144, 4.0f, Bright | Electronic},   // TheFatRat - Infinite Power
        Song {513064, 5.0f, Bright | Electronic},   // Envy - Uprise
        Song {223469, 5.5f, Electronic | Dark},     // ParagonX9 - HyperioxX
        Song {614535, 6.5f, Electronic},            // dexarson - Frontlines
        Song {582980, 7.0f, Bright | Electronic},   // dexarson - Years
        Song {533927, 7.5f, Dark | Electronic},     // Rukkus - Nine Circles
        Song {589289, 8.0f, Dark | Electronic},     // dexarson - Payload
        Song {579560, 8.5f, Dark | Electronic},     // Xtrullor - Corrosive
        Song {467339, 8.5f, Bright | Electronic},   // Dimrain47 - At the Speed of Light
        Song {593661, 9.0f, Bright | Electronic},   // Xtrullor - Supernova
    };

    int moodOf(int style) {
        auto const& key = builtinStyles()[std::clamp(style, 0, kBuiltinStyles - 1)].key;
        for (auto name : {"hell", "fire", "halloween", "null", "nine-circles", "castle", "toxic", "storm", "slaughter"}) if (key.starts_with(name)) return Dark;
        for (auto name : {"glow", "minimal", "ice", "nature", "aqua", "candy", "christmas", "jungle", "sakura", "cloud-kingdom", "circus", "tidal-wave"}) if (key.starts_with(name)) return Bright;
        return Electronic;
    }
}

    /// Paths are UTF-8, but the game can also give one in the code page of Windows. Never throws.
    static std::filesystem::path pathOf(std::string const& path) {
#ifndef GEODE_IS_WINDOWS
        return std::filesystem::path(path);
#else
        for (auto [page, flags] : {std::pair<UINT, DWORD> {CP_UTF8, MB_ERR_INVALID_CHARS}, {CP_ACP, 0}}) {
            int const size = MultiByteToWideChar(page, flags, path.data(), static_cast<int>(path.size()), nullptr, 0);
            if (size <= 0) continue;
            std::wstring wide(size, L'\0');
            MultiByteToWideChar(page, flags, path.data(), static_cast<int>(path.size()), wide.data(), size);
            return wide;
        }
        return {};
#endif
    }
    static bool exists(std::string const& path) {
        std::error_code error;
        return !path.empty() && std::filesystem::is_regular_file(pathOf(path), error);
    }
    /// The same file can get other contents while the game runs.
    static std::string keyOf(std::string const& path) {
        std::error_code error;
        auto time = std::filesystem::last_write_time(pathOf(path), error);
        return fmt::format("{}|{}", path, error ? 0 : time.time_since_epoch().count());
    }

    /// What is played for a level. Jukebox can have another file for a song, that starts a bit later.
    struct Source { std::string path; float skip = 0; };
    static bool followsJukebox() { return online::allowed(online::Feature::Jukebox); }
    static float jukeboxSkip(int id) {
        auto jukebox = Loader::get()->getLoadedMod("fleym.nongd");
        if (!jukebox || !followsJukebox()) return 0;
        auto data = file::readJson(jukebox->getSaveDir() / "manifest" / fmt::format("{}.json", id));
        if (data.isErr()) return 0;
        auto const& song = data.unwrap();
        auto const active = song["active"].asString().unwrapOr("");
        auto skip = [&](matjson::Value const& one) { return one["unique_id"].asString().unwrapOr("-") == active ? one["offset"].asInt().unwrapOr(0) / 1000.f : 0.f; };
        float most = skip(song["default"]);
        for (auto list : {"locals", "youtube", "hosted"}) if (song[list].isArray()) for (auto const& one : song[list]) most = std::max(most, skip(one));
        return most;
    }
    static Source sourceOf(GJGameLevel* level) {
        bool const custom = hasCustomSong(level);
        std::string path = custom ? std::string(MusicDownloadManager::sharedState()->pathForSong(level->m_songID)) : std::string(followsJukebox() ? level->getAudioFileName() : LevelTools::getAudioFileName(level->m_audioTrack));
        if (!path.empty()) path = CCFileUtils::get()->fullPathForFilename(path.c_str(), false);
        if (custom && !exists(path)) return {};
        return {path, jukeboxSkip(custom ? level->m_songID : -level->m_audioTrack - 1)};
    }
    static Source sourceOf(int track) {
        auto level = GJGameLevel::create();
        level->m_songID = 0;
        level->m_audioTrack = track;
        return sourceOf(level);
    }
    static std::string gameFile(int track) { return CCFileUtils::get()->fullPathForFilename(LevelTools::getAudioFileName(track).c_str(), false); }
    bool isReplaced(int track) { return sourceOf(track).path != gameFile(track); }
    bool isReady(int songID) {
        auto manager = MusicDownloadManager::sharedState();
        return manager->isSongDownloaded(songID) || followsJukebox() && exists(CCFileUtils::get()->fullPathForFilename(manager->pathForSong(songID).c_str(), false));
    }

    /// On Android the songs of the game are inside the app; FMOD reads them from there with this prefix.
    static std::string fmodPath(std::string const& path) {
#ifdef GEODE_IS_ANDROID
        if (path.starts_with("assets/")) return "file:///android_asset/" + path.substr(7);
#endif
        return path;
    }

    static float lengthOfFile(std::string const& name) {
        if (name.empty()) return 0;
        std::string const path = CCFileUtils::get()->fullPathForFilename(name.c_str(), false), key = keyOf(path);
        static std::map<std::string, float> known;
        if (auto it = known.find(key); it != known.end()) return it->second;
        auto system = FMODAudioEngine::sharedEngine()->m_system;
        FMOD::Sound* sound = nullptr;
        unsigned int length = 0;
        if (!system || system->createSound(fmodPath(path).c_str(), FMOD_OPENONLY | FMOD_CREATESTREAM | FMOD_ACCURATETIME, nullptr, &sound) != FMOD_OK || !sound) return 0;
        if (sound->getLength(&length, FMOD_TIMEUNIT_MS) != FMOD_OK) length = 0;
        sound->release();
        return known[key] = length / 1000.f;
    }

    float lengthOfTrack(int track) {
        auto const source = sourceOf(track);
        return std::max(0.f, lengthOfFile(source.path) - source.skip);
    }
    std::string trackTitle(int track) { return LevelTools::getAudioTitle(track); }

    float lengthOf(GJGameLevel* level) {
        auto const source = sourceOf(level);
        return std::max(0.f, lengthOfFile(source.path) - source.skip);
    }

    float longest() {
        float most = 0;
        for (auto const& song : kSongs) most = std::max(most, lengthOfTrack(song.track));
        return most;
    }

    /// With atLeast only songs of that many seconds count, or the longest one when there are none.
    int pick(int style, float energy, int current, float atLeast) {
        if (atLeast > 0) atLeast = std::min(atLeast, longest());
        int mood = moodOf(style);
        std::mt19937 random {std::random_device {}()};
        std::uniform_real_distribution<float> noise(0, 1.5f);
        int best = 0;
        float lowest = 1e9f;
        for (auto const& song : kSongs) {
            if (song.track == current && atLeast <= 0) continue;
            if (atLeast > 0 && lengthOfTrack(song.track) < atLeast - 0.01f) continue;
            float cost = std::abs(song.energy - energy) + (song.moods & mood ? 0 : 2.f) + (song.track == current ? 3.f : 0.f) + noise(random);
            if (cost < lowest) lowest = cost, best = song.track;
        }
        return best;
    }

    float energyOf(LevelEditorLayer* layer) {
        auto analysis = LevelAnalyzer::analyze(editor::readLevel(layer));
        if (analysis.empty()) return 2;
        // Built levels have about 1 spike in 10 blocks when easy and 6 in an extreme demon.
        return std::clamp(analysis.hazardCount * 16.f / std::max(60, analysis.cols), 0.f, 9.f);
    }

    bool hasCustomSong(GJGameLevel* level) { return level->m_songID > 0; }

    /// The first minutes of a song, as mono samples at kBeatRate
    static std::vector<float> decode(std::string const& path) {
        std::vector<float> out;
        auto system = FMODAudioEngine::sharedEngine()->m_system;
        FMOD::Sound* sound = nullptr;
        if (!system || system->createSound(fmodPath(path).c_str(), FMOD_OPENONLY | FMOD_CREATESTREAM | FMOD_LOOP_OFF, nullptr, &sound) != FMOD_OK || !sound) return out;
        FMOD_SOUND_FORMAT format;
        int channels = 0, bits = 0, priority = 0;
        float rate = 0;
        sound->getFormat(nullptr, &format, &channels, &bits);
        sound->getDefaults(&rate, &priority);
        bool real = format == FMOD_SOUND_FORMAT_PCMFLOAT;
        if (channels > 0 && rate >= kBeatRate && (real || format == FMOD_SOUND_FORMAT_PCM16)) {
            size_t frame = static_cast<size_t>(channels) * (real ? 4 : 2), most = kBeatRate * 240;
            std::vector<char> buffer(frame * 16384);
            double step = rate / kBeatRate, next = step, at = 0, sum = 0;
            int count = 0;
            while (out.size() < most) {
                unsigned int read = 0;
                auto result = sound->readData(buffer.data(), static_cast<unsigned int>(buffer.size()), &read);
                for (size_t i = 0; i + frame <= read; i += frame) {
                    for (int c = 0; c < channels; ++c) {
                        if (real) {
                            float v;
                            std::memcpy(&v, &buffer[i + c * 4], 4);
                            sum += v;
                        } else {
                            int16_t v;
                            std::memcpy(&v, &buffer[i + c * 2], 2);
                            sum += v / 32768.0;
                        }
                    }
                    ++count;
                    if (++at >= next) {
                        out.push_back(static_cast<float>(sum / (count * channels)));
                        next += step;
                        sum = count = 0;
                    }
                }
                if (result != FMOD_OK || !read) break;
            }
        }
        sound->release();
        return out;
    }

    BeatMap beatOf(LevelEditorLayer* layer) { return beatOf(layer->m_level, layer->m_levelSettings->m_songOffset); }

    static BeatMap beatOfFile(std::string const& path, float songOffset);
    BeatMap beatOfGame(int track) { return beatOfFile(gameFile(track), 0); }

    BeatMap beatOf(GJGameLevel* level, float songOffset) {
        auto const source = sourceOf(level);
        return beatOfFile(source.path, songOffset + source.skip);
    }

    static BeatMap beatOfFile(std::string const& path, float songOffset) {
        if (path.empty()) return {};
        auto const key = keyOf(path);
        // Measured once for every song
        static std::map<std::string, BeatMap> known;
        auto it = known.find(key);
        if (it == known.end()) {
            auto samples = decode(path);
            it = known.emplace(key, findBeat(samples.data(), samples.size())).first;
            auto const& m = it->second;
            log::info("Beat: {:.2f} bpm, first bar at {:.3f} s, confidence {:.2f}, {} samples", m.bpm(), m.offset, m.confidence, samples.size());
        }
        auto map = it->second;
        if (!map.found()) return {};
        // The level may start later in the song.
        map.startAt(songOffset);
        return map;
    }

    std::string titleOf(int songID) {
        auto info = MusicDownloadManager::sharedState()->getSongInfoObject(songID);
        std::string name = info ? std::string(info->m_songName) : "";
        return name.empty() ? fmt::format("song {}", songID) : name;
    }

    std::string apply(GJGameLevel* level, int style, float energy, float atLeast) {
        int track = pick(style, energy, hasCustomSong(level) ? -1 : level->m_audioTrack, atLeast);
        level->m_songID = 0;
        level->m_audioTrack = track;
        std::string title = LevelTools::getAudioTitle(track);
        log::info("Music: {} ({}), energy {:.1f}", title, track, energy);
        return title;
    }

    /// Downloads a song while the user goes on with the level.
    class SongGetter : public MusicDownloadDelegate {
        int m_id = 0;
        Ref<GJGameLevel> m_level;
        std::function<void(GJGameLevel*)> m_instead;
        void failed(int id) {
            if (id != m_id) return;
            m_id = 0;
            // Only when it is still the song of this level
            if (m_level && m_level->m_songID == id) m_instead(m_level);
            m_level = nullptr;
        }
    public:
        static SongGetter& get() { static SongGetter one; return one; }
        void start(int id, GJGameLevel* level, std::function<void(GJGameLevel*)> instead) {
            m_id = id, m_level = level, m_instead = std::move(instead);
            auto manager = MusicDownloadManager::sharedState();
            manager->removeMusicDownloadDelegate(this);
            manager->addMusicDownloadDelegate(this);
            if (manager->getSongInfoObject(id)) manager->downloadSong(id);
            else manager->getSongInfo(id, true);
        }
        void loadSongInfoFinished(SongInfoObject* object) override { if (m_id && object && object->m_songID == m_id) MusicDownloadManager::sharedState()->downloadSong(m_id); }
        void loadSongInfoFailed(int id, GJSongError) override { this->failed(id); }
        void downloadSongFailed(int id, GJSongError) override { this->failed(id); }
        void downloadSongFinished(int id) override {
            if (id != m_id) return;
            m_id = 0, m_level = nullptr;
            Notification::create(yfad::lang::tr(fmt::format("Song: {}", titleOf(id))), NotificationIcon::Success, 2.f)->show();
        }
    };

    int newgroundsFor(int style, float energy, uint64_t seed) {
        // The songs that fit best, and of those one that was not used the last few times
        int const mood = moodOf(style);
        auto rng = Rng(seed).fork(0x4E47);
        std::vector<std::pair<float, int>> fits;
        for (auto const& song : kNewgrounds) fits.push_back({std::abs(song.energy - energy) + (song.moods & mood ? 0 : 1.5f), song.track});
        std::sort(fits.begin(), fits.end());
        auto recent = Mod::get()->getSavedValue<std::vector<int>>("newgrounds-recent", {});
        std::vector<int> choice;
        for (auto const& [cost, track] : fits) {
            if (choice.size() >= 5) break;
            if (std::find(recent.begin(), recent.end(), track) == recent.end()) choice.push_back(track);
        }
        if (choice.empty()) choice.push_back(fits[rng.below(static_cast<int>(fits.size()))].second);
        int const pick = choice[rng.below(static_cast<int>(choice.size()))];
        recent.push_back(pick);
        if (recent.size() > 4) recent.erase(recent.begin());
        Mod::get()->setSavedValue("newgrounds-recent", recent);
        return pick;
    }

    bool isOurs(int songID) {
        for (auto const& song : kNewgrounds) if (song.track == songID) return true;
        return false;
    }
    std::vector<int> newgroundsTracks() {
        std::vector<int> out;
        for (auto const& song : kNewgrounds) out.push_back(song.track);
        return out;
    }

    std::string applyPlatformer(GJGameLevel* level, int style, float energy, uint64_t seed, int from) {
        static int s_ours = 0;  // what this picked the last time is not a choice of the user
        if (hasCustomSong(level) && level->m_songID != s_ours && !isOurs(level->m_songID)) return "";
        int const mood = moodOf(style);
        auto choose = [=](auto const& songs) {
            auto rng = Rng(seed).fork(0x50D6);
            int best = 0;
            float lowest = 1e9f;
            for (auto const& song : songs) {
                float const cost = std::abs(song.energy - energy) + (song.moods & mood ? 0 : 1.5f) + rng.range(0, 2.5f);
                if (cost < lowest) lowest = cost, best = song.track;
            }
            return best;
        };
        int const track = choose(kSongs);
        auto own = [track](GJGameLevel* l) { l->m_songID = 0, l->m_audioTrack = track; };
        s_ours = 0;
        if (from == 1 || (from == 0 && !Rng(seed).fork(0x50D7).chance(0.6f))) {
            own(level);
            return trackTitle(track);
        }
        int const id = s_ours = newgroundsFor(style, energy, seed ^ static_cast<uint64_t>(std::time(nullptr)));
        level->m_songID = id;
        if (isReady(id)) return titleOf(id);
        SongGetter::get().start(id, level, own);
        return "from Newgrounds, downloading";
    }
}
