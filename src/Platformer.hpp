#pragma once
// Builds platformer levels: rooms that are each solved by a search, so every one of them can be finished.
#include "LevelBuilder.hpp"
#include "Core.hpp"
#include <optional>

namespace yfad::platformer {
    enum class Kind : uint8_t { Obby, Rooms, OnlyUp, Boss, Tower, ShipBoss, Count };
    constexpr int kKinds = static_cast<int>(Kind::Count);

    /// Something that goes from where it is to dx, dy further and back again, for ever. All of them start together.
    struct Mover {
        float dx = 0, dy = 0;
        int half = 480;  // steps for one way
    };
    constexpr int kAlways = -1, kBody = -2;  // when something is there; kBody: for as long as the boss lives

    /// One object of the level; the ground is y = 0.
    struct Piece {
        int id = 0;
        float x = 0, y = 0;
        bool flipY = false;
        float rot = 0;
        int mover = -1;       // moves along with this one
        int group = 0;        // 1 + a group of the boss
        bool look = false;    // cannot be touched
        bool hidden = false;  // cannot be seen while playing
        int set = kAlways;
    };

    /// What a search asks on top of the game: how far to stay away from spikes, walls and the edges of a platform,
    /// and how much of a jump is left. With a side of 0 it is the game itself.
    struct Margin { double side = 0, jump = 1; };

    /// Physics of the cube and the ship in platformer mode at normal speed, at 240 steps per second. Measured in 2.2091.
    class Walker {
    public:
        struct State {
            double x = 0, y = 15, vx = 0, vy = 0;
            bool ground = true, dead = false, down = false;
            bool edge = false;  // stands on the last bit of a platform
            bool wants = false; // the button went down and nothing has used that yet, so an orb can
            bool pad = false;   // touches a pad
            int time = 0;    // steps since the level started
            int rides = -1;  // the mover it stands on
            int ramp = 0;    // steps since it let go of left and right
            int off = 0;     // steps since it last stood on something
            bool slideOnGround = false;  // let go on the ground or just after walking off it: it slows down as on the ground
            bool slides = true;   // ship: touched the floor or the ceiling since the button was last down
            double slow = 0;      // ship: how much faster it stops by now
            bool ship = false;    // went through a ship portal, and not yet through a cube portal
        };
        Walker(std::vector<Piece> const& pieces, std::vector<Mover> const& movers, bool ship = false);
        void step(State& s, int way, bool down, Margin const& margin = {}) const;
        /// How far a mover is at this time, from 0 to 1
        static double phase(Mover const& m, int time);
        bool empty() const { return m_columns.empty(); }
        /// Is there an orb to click here?
        bool orb(State const& s, Margin const& margin = {}) const { return this->bounce(s, true, margin) > 0; }
    private:
        double bounce(State const& s, bool orbs, Margin const& margin) const;  // speed upwards, as a part of a jump
        void fly(State& s, int way, bool down, Margin const& margin) const;
        struct Shape { float x, y, hw, hh; int mover; bool solid, flipY; int id; };
        std::vector<std::vector<Shape>> m_columns;
        std::vector<Shape> m_bouncers;  // orbs and pads
        std::vector<Shape> m_portals;   // to the ship and back to the cube
        std::vector<Mover> m_movers;
        int m_first = 0;
        bool m_ship = false;
    };

    /// From this step of its room on
    struct Input { int step; int8_t way; bool down; };

    struct Room {
        float x = 0, y = 0;    // where it starts, standing still
        float toX = 0, toY = 0;
        bool timed = false;    // has movers, so it has to start when they do
        std::vector<Input> inputs;
        int steps = 0;
        int jumps = 0;
        bool checkpoint = false;
        char const* name = "";
        bool ship = false;
        int set = kAlways;     // 0 while the boss is there
        bool warp = false;     // a screen of its own: a portal just past the end goes to the next one
        float midX = 0, midY = 0;  // the middle of that screen
    };

    /// Where the boss hangs in the fight with a ship
    constexpr float kFightX = 255, kFightY = 150, kFightAway = 1200;  // all of it is that much further in the level

    /// Something that kills for a while. Times are steps after the attack started, angles in radians.
    struct Hazard {
        enum Type : uint8_t { Shot, Fist, Beam } type = Shot;
        float x = 0, y = 0;       // where it starts
        float vx = 0, vy = 0;     // units a second
        float angle = 0, spin = 0;  // a beam: its direction, and how fast that turns
        float size = 0;           // length of a beam
        int from = 0, to = 0;     // when it is there
        int warn = 0;             // how long before that it can be seen coming
        int source = 0;           // 1, 2: an eye, 3, 4: a hand
        struct Now {
            double x = 0, y = 0, c = 0, s = 0, half = 0, size = 0;
            bool beam = false;
            bool hits(double px, double py, double margin) const;
        };
        Now at(int time) const;   // only while it is there
    };
    struct Attack {
        char const* name = "";
        float x = 0, y = 0;  // the crystal that starts it
        int length = 0;
        std::vector<Hazard> hazards;
    };

    struct Config {
        Kind kind = Kind::Obby;
        Difficulty difficulty = Difficulty::Easy;
        uint64_t seed = 1;
        int rooms = 12;
        bool checkpoints = true, moving = true;
        bool shipRooms = true;  // Rooms may have a part with a ship
        int howMany = -1;  // checkpoints, spread over the level; -1: as many as fit the difficulty
        float eyeX = 18, eyeY = 10;  // the eyes of the boss, from his middle
        std::vector<int> off;        // orbs and pads that may not be used
        std::shared_ptr<std::atomic<bool>> stop;
        bool stopped() const { return stop && *stop; }
    };

    struct Level {
        std::vector<Piece> pieces;
        std::vector<Mover> movers;
        std::vector<Room> rooms;
        std::vector<Attack> fight;  // with a ship
        float startX = 0, startY = 0;
        float endX = 0, endY = 0;
        float top = 0;
        int cycle = 0;         // steps in which every mover is back where it was
        bool verified = false;
        std::vector<Piece> during(Room const& room) const;  // what is there in this room
        char const* broken = "";  // the room that went wrong, for the tests
    };

    /// Inside of a screen in Rooms, in blocks
    constexpr int kScreenWide = 17, kScreenHigh = 8;
    /// The most rooms somebody can ask for
    constexpr int mostRooms(Kind kind) { return kind == Kind::Rooms ? 100 : 30; }

    /// Which way to walk to come to a stop at x; 0 when there. For between two rooms.
    int settle(Walker::State const& s, double x);

    Level build(Config const& config);
    Level shipFight(Config const& config);
    /// Plays a room from a place next to where it starts. Returns the state at the end.
    Walker::State play(Walker const& walker, Room const& room, double off = 0, Margin const& margin = {});
}
