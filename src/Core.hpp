#pragma once
// Plain data types shared by the analyzer and the generator.
// Nothing in here depends on Geode, so the logic can be unit tested without the game.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace yfad {
    constexpr float kCell = 30.f;

    struct RGB {
        uint8_t r = 255, g = 255, b = 255;
        bool operator==(RGB const&) const = default;
    };

    /// What a generated object is coloured with. Every role gets its own colour channel.
    enum class Role : int {
        // chosen by the palette
        Fill, Tile, Line, Detail, Accent, Glow, BgA, BgB,
        // derived from the palette, see roleLook()
        Far, Mid, Near, Haze, Light, Sun, SkyTop, Cloud, Shade, Shine,
        Count,
        Sky,        // the level's own background channel
        None = -1
    };
    constexpr int kPaletteRoles = 8;
    constexpr int kRoleCount = static_cast<int>(Role::Count);

    enum class ObjKind : uint8_t {
        Solid,        // full blocks, slabs and platforms
        Slope,
        Hazard,       // spikes and saws
        Interactive,  // orbs, pads, portals, coins, ...
        Decoration,
        Trigger,
        Other
    };

    /// One existing level object. Coordinates are relative to the ground (y = 0).
    struct ObjInfo {
        int id = 0;
        ObjKind kind = ObjKind::Other;
        float x = 0, y = 0, w = kCell, h = kCell;  // centre and size of the bounding box
        float rawW = kCell, rawH = kCell;          // size before rotation
        float rot = 0;                             // clockwise, in degrees
        bool flipX = false, flipY = false;
        bool foreground = false;  // decoration drawn in front of the player
        bool dynamic = false;     // moved, hidden or rotated by a trigger
        std::vector<int> moves;   // its groups that triggers use; what is put on it needs them too
        bool hidden = false;
        bool deco = false;        // a Deco Block: decoration belongs here
        int decoStyle = -1;       // style of this Deco Block, or the one of the menu
        bool modePortal = false;  // starts a new gameplay section
        float px = 0, py = 0;     // position of a spike; its hitbox is smaller than what is drawn
    };

    /// One object the generator wants to add.
    struct Placement {
        int id = 0;
        float x = 0, y = 0;
        float rot = 0, sx = 1, sy = 1;
        bool flipX = false, flipY = false;
        Role base = Role::Fill, detail = Role::None;
        int8_t zLayer = 0;      // raw values of the game's ZLayer enum
        int16_t zOrder = 0;
        bool highDetail = false;
        bool backdrop = false;  // part of the background
        int16_t follow = -1;    // moves along with something; see GenerationResult::follows
        int8_t style = -1;      // its colours: a built-in style, or the palette of the menu
        uint8_t priority = 0;   // 0 = essential, higher is dropped first at the object limit
    };

    // Raw ZLayer values
    constexpr int8_t ZB5 = -5, ZB4 = -3, ZB3 = -1, ZB2 = 1, ZB1 = 3, ZT1 = 5, ZT2 = 7;

    /// Deterministic random numbers; std:: distributions differ between compilers.
    class Rng {
        uint64_t m_state;
    public:
        explicit Rng(uint64_t seed) : m_state(seed) {}
        uint64_t next() {
            uint64_t z = (m_state += 0x9E3779B97F4A7C15ull);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            return z ^ (z >> 31);
        }
        float unit() { return static_cast<float>(next() >> 40) / 16777216.f; }  // [0, 1)
        float range(float a, float b) { return a + (b - a) * unit(); }
        int below(int n) { return n <= 1 ? 0 : static_cast<int>(next() % static_cast<uint64_t>(n)); }
        bool chance(float p) { return unit() < p; }
        /// Independent stream, so one part of the level does not influence another.
        Rng fork(uint64_t salt) const {
            Rng r(m_state ^ (salt * 0xD6E8FEB86659FD93ull + 0x632BE59BD9B4E019ull));
            r.next();
            return r;
        }
    };
}
