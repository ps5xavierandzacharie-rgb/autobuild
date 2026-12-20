#pragma once
#include "Beat.hpp"
#include <Geode/Geode.hpp>

namespace yfad::music {
    /// Picks one of the game's own songs for a style and an energy from 0 (easy) to 9 (extreme demon).
    /// They are always available, nothing is downloaded. Never picks the same song twice in a row.
    int pick(int style, float energy, int current, float atLeast = 0);

    /// How busy the level in the editor is, on the same scale.
    float energyOf(LevelEditorLayer* layer);

    /// Newgrounds songs the user picked are something else than the default song of a new level.
    bool hasCustomSong(GJGameLevel* level);

    /// Finds the beats of the song of a level, counted from the start of the level.
    /// Nothing is found when the song is not downloaded or has no steady beat.
    BeatMap beatOf(LevelEditorLayer* layer);
    BeatMap beatOf(GJGameLevel* level, float songOffset);

    /// The beat of a main song the way it comes with the game, the same for every player
    BeatMap beatOfGame(int track);

    /// Can this song be played? Also when Jukebox has another file for it.
    bool isReady(int songID);

    /// Name of a song with this id, as far as the game knows it
    std::string titleOf(int songID);

    /// Sets the song of the level and returns its title.
    std::string apply(GJGameLevel* level, int style, float energy, float atLeast = 0);

    /// For a platformer level: one of the game or of Newgrounds, always the same for a seed. The game downloads it when
    /// it is not there yet; a song that cannot be had becomes one of the game. Empty when the user picked a song.
    /// from: 0 = songs of the game or of Newgrounds, 1 = only the game, 2 = only Newgrounds
    std::string applyPlatformer(GJGameLevel* level, int style, float energy, uint64_t seed, int from = 0);
    /// A song of Newgrounds that suits the look and how hard the level is (energy 0 to 9)
    int newgroundsFor(int style, float energy, uint64_t seed);
    /// A song of Newgrounds that the mod picks itself: it may be replaced by another one, also after a restart.
    bool isOurs(int songID);
    std::vector<int> newgroundsTracks();

    /// Seconds the song of a level lasts, or 0 when that is not known (not downloaded).
    float lengthOf(GJGameLevel* level);
    /// The main levels, from Stereo Madness to Dash
    constexpr int kMainSongs = 22;
    float lengthOfTrack(int track);
    std::string trackTitle(int track);
    /// Does Jukebox play another file (a NONG) for this main song?
    bool isReplaced(int track);

    /// The longest song that comes with the game, in seconds
    float longest();
}
