#pragma once
#include <atomic>
#include <memory>
#include <set>
#include "Beat.hpp"
#include "Core.hpp"

namespace yfad {
    enum class Mode : uint8_t { Cube, Ship, Ball, Ufo, Wave, Robot, Spider, Swing, Count };
    constexpr int kModeCount = static_cast<int>(Mode::Count);
    enum class Difficulty : uint8_t {
        Easy, Normal, Hard, Harder, Insane, EasyDemon, MediumDemon, HardDemon, InsaneDemon, ExtremeDemon, Count
    };
    constexpr int kDifficultyCount = static_cast<int>(Difficulty::Count);
    constexpr std::array<char const*, kDifficultyCount> kDifficultyNames {
        "Easy", "Normal", "Hard", "Harder", "Insane", "Easy Demon", "Medium Demon", "Hard Demon", "Insane Demon", "Extreme Demon"
    };

    enum class BossMode : uint8_t { None, End, Whole };
    struct BossPlan;  // see Boss.hpp

    struct BuildConfig {
        uint64_t seed = 1;
        int seconds = 60;
        Difficulty difficulty = Difficulty::Normal;
        std::array<bool, kModeCount> modes {true, true, true, true, true};  // the first builder always uses the cube
        bool speedChanges = true;
        uint32_t effects = 0;      // what triggers may do, a bit per Effect; 0 = no triggers
        bool everything = false;   // the new builder, with every orb, pad, portal and slope
        Mode startMode = Mode::Cube;  // how the level starts; only for the new builder
        int startSpeed = 0;
        bool startMini = false;
        std::set<int> off;         // orbs, pads, portals and slopes the new builder does not use
        /// The same for the parts in one form. A portal between two parts belongs to the part after it.
        std::array<std::set<int>, kModeCount> offIn;
        bool firework = true;      // orbs in the ship that are only there to look at; without it all of them are needed
        bool rising = false;       // starts a few difficulties easier and ends at this one
        float space = 1;           // room between two parts: 1 = normal for the difficulty
        BossMode boss = BossMode::None;
        int bossStyle = 0;         // theme that decides who the boss is
        uint32_t bossSeed = 0;     // another boss, that is put together from this number; 0 = the one of the theme
        bool smooth = false;       // from one form into the next in the air, without going back to the ground first
        /// Clicks that have to be right to the frame, at 60, 120 and 240 frames per second
        std::array<int, 3> perfect {};
        std::shared_ptr<std::atomic<bool>> stop;  // set from another thread to give up
        bool stopped() const { return stop && *stop; }
        bool tempo = false;        // the speed of every part goes with the tempo of the song
        BeatMap beat;  // the clicks follow it; times count from the start of the level
    };

    /// A block, spike, portal, pad or orb. Coordinates count from the ground.
    struct BuildObject {
        int id = 0;
        float x = 0, y = 0;
        bool flipY = false, flipX = false;
        float rot = 0;      // clockwise, in degrees: the way a dash orb points
        float offset = 0;   // how much higher the exit of a teleport portal is
        float tall = 1;     // stretched this much upwards and downwards
        bool look = false;  // only there to look at: nobody can touch it
        bool hidden = false;  // cannot be seen while playing
        int group = 0;        // thrown by the boss: 1 + the group in its plan
    };

    /// The button changes at the first physics step at or after x.
    struct BuildInput { float x; bool down; };

    /// A difficult way to a coin, next to the normal one
    struct Detour {
        int from = 0;             // step of the normal way where it leaves
        std::vector<char> downs;  // the button in every step from there
        float x = 0, y = 0;       // the coin
        bool joins = false;       // ends exactly on the normal way; a flying player only comes close to it
    };

    struct BuildResult {
        std::vector<BuildObject> objects;
        std::vector<BuildInput> solution;  // one way to finish the level
        float endX = 0, seconds = 0;
        int sections = 0;
        int clicks = 0;                    // in cube and ball parts
        float window = 0;                  // average time a click may be off, in seconds
        float offBeat = 0;                 // average distance from a click to a quarter beat, in seconds
        bool verified = false;             // the solution was played through in the simulator
        std::array<int, 3> perfect {};     // frame perfect clicks that were made, at 60, 120 and 240 FPS
        std::vector<Detour> detours;
        std::shared_ptr<BossPlan> boss;    // when there is a fight
        float failedAt = 0;                // where it went wrong, for the tests
    };

    /// Physics of the game at its 240 steps per second, measured in 2.2091.
    /// Stricter than the game: touching the side of a block by any amount counts as a crash.
    class Simulator {
    public:
        struct State {
            double x = 0, y = 15, v = 0;
            Mode mode = Mode::Cube;
            int speed = 0;          // 0 = normal, up to 3 = 4x, 4 = slow
            bool flipped = false, ground = true, dead = false, down = false;
            float usedPad = -1;
            std::array<float, 4> usedOrbs {-1, -1, -1, -1};
            bool mini = false, dual = false;
            bool dash = false;
            bool fast = false;      // a red or black one can go faster than the ship, UFO and swing do
            double dashSlope = 0;
            int boost = 0;          // steps the robot can still rise
            float usedPortal = -1, usedGravity = -1;
            int ramp = 0;           // slopes under the player: 0, 1 or 3 steep ones, 2 = a wide one
            double rampBase = 0;
            bool stuck = false;     // a ship does not rise before the button is let go after a spider orb
        };
        explicit Simulator(std::vector<BuildObject> const& objects);
        void step(State& s, bool down) const;
        static double stepX(int speed);
    private:
        struct Shape { float x, y, hw, hh; int id; bool flipX, flipY; float rot, offset; };
        std::vector<std::vector<Shape>> m_columns;  // per block of 30 units
        int m_first = 0;
    };

    constexpr float kFlyHeight = 300, kBallHeight = 240;

    /// Every object the builders use
    namespace part {
        constexpr int Block = 1, Plank = 40, Spike = 8, Pit = 9, SmallSpike = 39, MiniSpike = 103;
        constexpr int PadYellow = 35, PadPink = 140, PadRed = 1332, PadBlue = 67, PadSpider = 3005;
        constexpr int OrbYellow = 36, OrbPink = 141, OrbRed = 1333, OrbBlue = 84, OrbGreen = 1022, OrbBlack = 1330,
            OrbDash = 1704, OrbDashFlip = 1751, OrbSpider = 3004;
        constexpr int Slope = 289, SlopeWide = 291;
        constexpr int GravityDown = 10, GravityUp = 11, GravityFlip = 2926, Mirror = 45, MirrorEnd = 46,
            Normal = 99, Mini = 101, Dual = 286, DualEnd = 287, Teleport = 747, Coin = 1329,
            DashStop = 1829;  // the S block: ends a dash, cannot be seen while playing
        constexpr std::array<int, kModeCount> Modes {12, 13, 47, 111, 660, 745, 1331, 1933};
        constexpr std::array<int, 5> Speeds {201, 202, 203, 1334, 200};
    }
    struct PartSize { float w, h; };
    PartSize hitbox(int id);
    /// Height of the ceiling, or nothing for a cube or robot on its own.
    float ceilingOf(Mode mode, bool dual);
    constexpr bool flies(Mode mode) { return mode == Mode::Ship || mode == Mode::Ufo || mode == Mode::Wave || mode == Mode::Swing; }
    float halfOf(Mode mode, bool mini);
    float reachOf(Mode mode, bool mini = false);  // for portals, orbs and pads

    /// The speed a level should start with on this song
    int startSpeedOf(BeatMap const& beat, Difficulty difficulty);

    BuildResult buildEverything(BuildConfig const& config);

    class LevelBuilder {
    public:
        static BuildResult build(BuildConfig const& config);
    };
}
