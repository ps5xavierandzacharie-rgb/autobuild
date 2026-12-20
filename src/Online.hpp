#pragma once
#include <Geode/Geode.hpp>

// Updates, ranks and features. Everything public is read from the GitHub repository of the mod.
// Only its owner can change it: the dev menu writes through the GitHub CLI that is signed in on this
// computer, so the mod never sees or stores a token.
namespace yfad::online {
    enum class Rank : uint8_t { Player, Beta, Dev };
    char const* rankName(Rank rank);  // as shown
    char const* rankId(Rank rank);    // as stored

    // -------------------------------------------------------------- features
    /// Every feature is listed here. A new one starts without a rank, which means beta playtesters only,
    /// until it is opened for everybody in the dev menu.
    enum class Feature : uint8_t { BuildLevel, AutoMusic, BeatSync, DecoBlock, OnlyBackground, NoHitbox, DecoLayer, SongId, NewBuilder, GameSong, Triggers, Themes, Route, GetsHarder, RandomName, Jukebox, BossFight, Daily, SongBeat, SongLists, NewBoss, Platformer, Changelog, BeatTap, Tower, NewgroundsMusic, PlatformerParts, RoomShip, Macro, CommunityThemes, MoreThemes, RequestedThemes, Count };
    struct FeatureInfo { char const* id; char const* name; std::optional<Rank> start; };
    std::span<FeatureInfo const> features();
    Rank needed(Feature feature);
    bool allowed(Feature feature);

    // -------------------------------------------------------------- keys
    struct Key {
        std::string id;      // public and meaningless
        std::string hash;    // of the key, and of the player it was made for
        std::string owner;   // dev keys: hash of the key and the computer that used it
        Rank rank = Rank::Beta;
        bool enabled = true;
    };
    std::vector<Key> const& keys();
    Rank rank();
    /// Name of the signed in Geometry Dash account, or nothing.
    std::string playerName();

    using Done = geode::Function<void(geode::Result<std::string>)>;  // a message for the player

    /// Reads the features and keys again.
    void refresh(Done done);
    /// A beta key only works for the player it was made for, a dev key only on the first computer.
    void useKey(std::string key, Done done);
    void forgetKey();

    // -------------------------------------------------------------- dev menu
    /// Makes a key and gives it back; it cannot be read again later.
    void makeKey(Rank rank, std::string player, Done done);
    void setKeyEnabled(std::string id, bool enabled, Done done);
    void setFeature(Feature feature, Rank rank, Done done);
    /// The player a key was made for, as remembered on this computer.
    std::string keyLabel(std::string const& id);

    // -------------------------------------------------------------- updates
    struct Update { std::string version, url, sha256; };
    /// The newer version, or nothing when this is the newest. Beta playtesters and devs also get versions
    /// that are not for everybody yet (a pre-release on GitHub).
    void checkUpdate(geode::Function<void(geode::Result<std::optional<Update>>)> done);
    /// The newest version for everybody, or nothing when the running one is not a beta version.
    void checkNormal(geode::Function<void(geode::Result<std::optional<Update>>)> done);
    /// Downloads, checks and places it. It is used after a restart.
    void install(Update const& update, Done done);
    std::optional<Update> const& knownUpdate();
    bool restartNeeded();

    // -------------------------------------------------------------- feedback
    // Feedback is an issue in the repository, so every dev sees the same list.
    /// The name and rank are what the mod wrote below the text; without a name it is the GitHub account.
    struct Feedback { int number = 0; std::string title, body, author, date; Rank rank = Rank::Player; };
    /// The page where a player sends it. The mod itself cannot send, that would need a token in the file.
    std::string feedbackUrl(std::string const& kind, std::string const& text);
    /// That of beta playtesters comes first, then the newest.
    void readFeedback(geode::Function<void(geode::Result<std::vector<Feedback>>)> done);
    void closeFeedback(int number, Done done);
}
