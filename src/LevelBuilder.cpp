#include "LevelBuilder.hpp"
#include <set>

// Every obstacle is built around a path that was really played in the simulator. Cube and ball
// obstacles also leave room for clicks that are a little too early or too late.
namespace yfad {
namespace {
    constexpr int kBlockId = 1, kSpike = 8, kPad = 35, kOrb = 36, kSlope = 289;
    constexpr auto& kModePortals = part::Modes;
    constexpr auto& kSpeedPortals = part::Speeds;
    constexpr int kSpeeds = 4;  // the first builder does not use the slow one
    constexpr std::array<double, 5> kStepX {1.29825, 1.61425, 1.95, 2.40002, 1.04651};
    constexpr std::array<double, 5> kJump {11.18, 11.42, 11.23, 11.23, 10.62}, kGravity {0.216, 0.215, 0.2162, 0.216, 0.212};
    // Speed with which a cube leaves the top of one steep slope, a wide one, or three steep ones
    constexpr std::array<std::array<double, 5>, 3> kRampSpeed {{
        {7.621, 7.505, 8.095, 7.631, 6.181}, {4.215, 5.187, 6.222, 7.608, 3.435}, {7.621, 9.423, 11.339, 13.906, 6.181},
    }};
    constexpr std::array<double, 5> kTurn {1.9164, 1.9144, 1.9224, 1.9224, 1.8804};
    constexpr double kMove = 0.225;  // distance per step for a vertical speed of 1

    constexpr bool isSolid(int id) { return id == part::Block || id == part::Plank; }
    constexpr bool isHazard(int id) { return id == part::Spike || id == part::Pit || id == part::SmallSpike || id == part::MiniSpike; }
    constexpr bool isSlope(int id) { return id == part::Slope || id == part::SlopeWide; }
    // Measured in the game, in the order of Mode: cube, ship, ball, UFO, wave, robot, spider, swing
    struct Throw { int id; std::array<double, kModeCount> power; };
    /// Speed after an orb, as a part of a jump of the cube. Black is a speed.
    constexpr std::array<Throw, 6> kOrbs {{
        {part::OrbYellow, {1, 1, 0.7, 1, 0, 0.9, 0.7, 0.6}},
        {part::OrbPink, {0.72, 0.37, 0.539, 0.42, 0, 0.72, 0.504, 0.432}},
        {part::OrbRed, {1.38, 1, 0.938, 1.02, 0, 1.28, 0.938, 0.828}},
        {part::OrbBlue, {0.4, 0.4, 0.28, 0.4, 0, 0.4, 0.28, 0.24}},
        {part::OrbGreen, {1, 0.7, 0.7, 1, 0, 1, 0.7, 0.6}},
        {part::OrbBlack, {15, 14, 15, 11.2, 0, 15, 15, 14}},
    }};
    constexpr std::array<Throw, 4> kPads {{
        {part::PadYellow, {16, 16, 9.6, 16, 0, 16, 9.6, 9.6}},
        {part::PadPink, {10.4, 5.6, 6.72, 6.4, 0, 10.4, 6.72, 6.24}},
        {part::PadRed, {20, 10.08, 12, 9.6, 0, 20, 12, 12}},
        {part::PadBlue, {6.4, 6.4, 3.84, 6.4, 0, 6.4, 3.84, 3.84}},
    }};
    double powerOf(auto const& list, int id, Mode mode) {
        for (auto const& t : list) if (t.id == id) return t.power[static_cast<size_t>(mode)];
        return 0;
    }
    constexpr bool isOrb(int id) {
        for (auto const& t : kOrbs) if (t.id == id) return true;
        return id == part::OrbDash || id == part::OrbDashFlip || id == part::OrbSpider;
    }
    constexpr bool isPad(int id) {
        for (auto const& t : kPads) if (t.id == id) return true;
        return id == part::PadSpider;
    }
}

    PartSize hitbox(int id) {
        switch (id) {
            case part::Plank: return {30, 14};
            case part::Spike: return {6, 12};
            case part::Pit: return {9, 10.8f};
            case part::SmallSpike: return {6, 5.6f};
            case part::MiniSpike: return {4, 7.6f};
            case part::PadYellow: return {25, 4};
            case part::PadPink: return {25, 5};
            case part::PadRed: return {29, 7};
            case part::PadBlue: return {25, 6};
            case part::PadSpider: return {28.5f, 11};
            case part::OrbYellow: case part::OrbPink: case part::OrbRed: case part::OrbBlue: case part::OrbGreen:
            case part::OrbBlack: case part::OrbDash: case part::OrbDashFlip: case part::OrbSpider: return {36, 36};
            case part::SlopeWide: return {60, 30};
            case part::GravityDown: case part::GravityUp: return {25, 75};
            case part::GravityFlip: return {23.75f, 75.5f};
            case part::Mirror: case part::MirrorEnd: return {44, 92};
            case part::Normal: case part::Mini: return {31, 90};
            case part::Dual: case part::DualEnd: return {41, 91};
            case part::Teleport: return {25, 90};
            case 200: return {35, 44};
            case 201: return {33, 56};
            case 202: return {51, 56};
            case 203: return {65, 56};
            case 1334: return {69, 56};
            case 1933: return {33.5f, 85};
            case 12: case 13: case 47: case 111: case 660: case 745: case 1331: return {34, 86};
            default: return {30, 30};
        }
    }
    float halfOf(Mode mode, bool mini) {
        float half = mode == Mode::Wave ? 10.f : mode == Mode::Spider ? 13.5f : 15.f;
        return mini ? half * 0.6f : half;
    }
    float reachOf(Mode mode, bool mini) { return halfOf(mode, mini) * (mode == Mode::Wave ? 0.5f : 1.f); }
    float ceilingOf(Mode mode, bool dual) {
        switch (mode) {
            case Mode::Cube: case Mode::Robot: return dual ? 270.f : 0.f;
            case Mode::Ball: return dual ? 270.f : kBallHeight;
            case Mode::Spider: return 270;
            default: return kFlyHeight;
        }
    }

    // -------------------------------------------------------------------- simulator
    double Simulator::stepX(int speed) { return kStepX[speed]; }

    Simulator::Simulator(std::vector<BuildObject> const& objects) {
        if (objects.empty()) return;
        auto column = [](float x) { return static_cast<int>(std::floor(x / kCell)); };
        float low = 1e9f, high = -1e9f;
        for (auto const& o : objects) low = std::min(low, o.x), high = std::max(high, o.x);
        m_first = column(low) - 4;
        m_columns.resize(column(high) + 5 - m_first);
        for (auto const& o : objects) {
            if (o.look) continue;
            auto size = hitbox(o.id);
            Shape s {o.x, o.y, size.w / 2, size.h / 2 * o.tall, o.id, o.flipX, o.flipY, o.rot, o.offset};
            // The game rounds; what only just misses here can be a hit there.
            if (isHazard(o.id)) s.hw += 0.3, s.hh += 0.3;
            for (int c = column(o.x - s.hw); c <= column(o.x + s.hw); ++c) m_columns[c - m_first].push_back(s);
        }
    }

    void Simulator::step(State& s, bool down) const {
        if (s.dead) return;
        bool pressed = down && !s.down;
        s.down = down;
        double half = halfOf(s.mode, s.mini), top = ceilingOf(s.mode, s.dual), previous = s.y;
        int gravity = s.flipped ? -1 : 1;
        bool const jumper = s.mode == Mode::Cube || s.mode == Mode::Robot;
        double const size = s.mini ? 0.8 : 1, jumpSpeed = kJump[s.speed] * size;
        double const pull = s.mode == Mode::Cube ? kGravity[s.speed] : s.mode == Mode::Robot ? kTurn[s.speed] / 2 * kMove * 0.9 : 0.129;

        // Everything near the player
        std::array<std::vector<Shape> const*, 5> near {};
        int middle = static_cast<int>(std::floor(s.x / kCell)) - m_first;
        for (int i = 0; i < 5; ++i) {
            int c = middle - 2 + i;
            if (c >= 0 && c < static_cast<int>(m_columns.size())) near[i] = &m_columns[c];
        }
        auto each = [&](auto&& visit) { for (auto list : near) if (list) for (auto const& o : *list) visit(o); };
        // A wave is only half as big for portals, orbs and pads.
        double const reach = reachOf(s.mode, s.mini);
        auto touches = [&](Shape const& o) {
            double const own = isHazard(o.id) || isSlope(o.id) ? half : reach;
            return std::abs(o.x - s.x) < o.hw + own && std::abs(o.y - s.y) < o.hh + own;
        };
        // The spider, its orb and its pad: straight to the surface on the other side
        auto teleport = [&](int way, double x) {  // 1 = up
            s.flipped = way > 0;
            gravity = -way;
            double target = gravity > 0 ? half : top > 0 ? top - half : 1e9;
            each([&](Shape const& o) {
                if (!isSolid(o.id) || std::abs(o.x - x) >= o.hw + half) return;
                double at = o.y + gravity * (o.hh + half);
                if (gravity > 0 ? at <= s.y + 0.01 && at > target : at >= s.y - 0.01 && at < target) target = at;
            });
            if (target > 1e8) s.dead = true;
            each([&](Shape const& o) {
                if (!isHazard(o.id) || std::abs(o.x - x) >= o.hw + half) return;
                if (o.y + o.hh > std::min(s.y, target) - half && o.y - o.hh < std::max(s.y, target) + half) s.dead = true;
            });
            s.y = previous = target;
            s.v = 0;
            s.ground = true;
        };

        // Vertical speed
        bool wasGround = s.ground, leaving = false;
        if (s.dash && !down) s.dash = false, s.v = 0;
        bool const walks = jumper || s.mode == Mode::Ball || s.mode == Mode::Spider;
        int orb = 0;
        bool orbUp = true;
        // On the ground these jump or turn instead.
        if (pressed && !s.dash && !(walks && s.ground)) each([&](Shape const& o) {
            if (orb || !isOrb(o.id) || !touches(o) || std::find(s.usedOrbs.begin(), s.usedOrbs.end(), o.x) != s.usedOrbs.end()) return;
            orb = o.id;
            orbUp = std::abs(o.rot) < 90;
            s.dashSlope = std::tan(-o.rot * 3.14159265358979 / 180);
            std::rotate(s.usedOrbs.begin(), s.usedOrbs.end() - 1, s.usedOrbs.end());
            s.usedOrbs[0] = o.x;
        });
        if (orb) {
            pressed = false;
            s.ground = false;
            s.boost = s.ramp = 0;
            s.fast = orb == part::OrbRed || orb == part::OrbBlack;
            if (orb == part::OrbSpider) teleport(orbUp ? 1 : -1, s.x + kStepX[s.speed]);  // the game looks one step further for this one
            if (orb == part::OrbBlue || orb == part::OrbGreen || orb == (s.mode == Mode::Swing ? part::OrbDash : part::OrbDashFlip)) s.flipped = !s.flipped, gravity = -gravity;
            if (orb == part::OrbDash || orb == part::OrbDashFlip) s.dash = true;
            double power = powerOf(kOrbs, orb, s.mode);
            if (orb == part::OrbRed && s.mini) power = s.mode == Mode::Ship ? 1.4 : s.mode == Mode::Ufo ? 1.36 : power;
            if (orb == part::OrbBlack) s.v = -power * gravity;
            else if (power > 0) s.v = (orb == part::OrbBlue ? -1 : 1) * gravity * jumpSpeed * power;
        }
        // From this speed on a ship or UFO falls slower. The game looks at the real direction, and with two players at both alike.
        double const turned = kTurn[s.speed] * (s.flipped || s.dual ? -1 : 1);
        if (!down) s.stuck = false;
        else if (orb == part::OrbSpider) s.stuck = true;
        if (!s.dash && orb != part::OrbSpider) switch (s.mode) {
            case Mode::Cube: {
                if (down && s.ground) s.v = gravity * jumpSpeed, s.ground = false, s.ramp = 0;
                if (!s.ground) s.v -= gravity * pull;
                break;
            }
            case Mode::Robot:
                if (pressed && s.ground) {
                    s.v = gravity * jumpSpeed / 2;
                    s.boost = 67;
                    s.ground = false;
                }
                if (!down) s.boost = 0;
                if (s.boost > 0) --s.boost;
                else if (!s.ground) s.v -= gravity * pull;
                break;
            case Mode::Ball:
                if (pressed && s.ground) {
                    s.flipped = !s.flipped;
                    gravity = -gravity;
                    s.v = -gravity * jumpSpeed * 0.3;
                    s.ground = false;
                }
                if (!s.ground) s.v -= gravity * 0.129;
                break;
            case Mode::Spider:
                if (pressed && s.ground) teleport(gravity, s.x);
                else if (!s.ground) s.v -= gravity * 0.129;
                break;
            case Mode::Ship: {
                bool const down = s.down && !s.stuck;
                double const slow = turned;
                double v = s.v * gravity, cap = s.mini ? 0.85 : 1;
                double const limit = 6.4 / cap;
                cap = 8 / cap;
                if (s.fast && v <= cap && v >= -limit) s.fast = false;
                if (s.fast && v > cap) v -= down ? (s.mini ? 0.081 : 0.069) : (s.mini ? 0.122 : 0.103);
                else if (s.fast) v += down ? (s.mini ? 0.127 : 0.108) : (s.mini ? 0.101 : 0.086);
                else if (down) v += v > slow ? (s.mini ? 0.101 : 0.086) : (s.mini ? 0.127 : 0.108);
                else v -= v > slow ? (s.mini ? 0.122 : 0.103) : (s.mini ? 0.081 : 0.069);
                s.v = (s.fast ? v : std::clamp(v, -limit, cap)) * gravity;
                if (s.v != 0) s.ground = false;
                break;
            }
            case Mode::Ufo: {
                double const slow = turned;
                double v = s.v * gravity, cap = s.mini ? 0.85 : 1;
                if (pressed) v = std::max(v, s.mini ? 6.8 : 7.0), s.ground = false;  // never slower than it already goes
                v -= v > slow ? (s.mini ? 0.152 : 0.129) : (s.mini ? 0.101 : 0.086);
                if (s.fast && v <= 8 / cap && v >= -6.4 / cap) s.fast = false;
                s.v = (s.fast ? v : std::clamp(v, -6.4 / cap, 8 / cap)) * gravity;
                break;
            }
            case Mode::Swing:
                if (pressed) s.flipped = !s.flipped, gravity = -gravity, s.v *= 0.8, s.ground = false;
                s.v -= gravity * (s.mini ? 0.129 : 0.086);
                if (std::abs(s.v) <= (s.mini ? 8 / 0.85 : 8)) s.fast = false;
                if (!s.fast) s.v = std::clamp(s.v, -8.0, 8.0);
                break;
            default:
                s.v = (down ? gravity : -gravity) * kStepX[s.speed] * 4;
                s.ground = false;
        }
        if (jumper || s.mode == Mode::Ball || s.mode == Mode::Spider) s.v = gravity * std::max(gravity * s.v, -15.0);
        bool falling = gravity * s.v <= 0;

        s.x += kStepX[s.speed];
        if (s.dash) s.v = 0, s.y += kStepX[s.speed] * s.dashSlope;
        else s.y += s.v * (s.mode != Mode::Wave ? kMove : s.mini ? 0.5 : 0.25);
        s.ground = false;

        // Riding up a slope; it throws the cube off at the top.
        int const ridden = s.ramp;
        if (s.mode == Mode::Cube && !s.mini && !s.flipped && !s.dash && wasGround) {
            double best = -1;
            int kind = 0;
            each([&](Shape const& o) {
                if (!isSlope(o.id) || o.flipX || o.flipY) return;
                double steep = o.hh / o.hw, base = o.y - o.hh, line = base + (s.x - (o.x - o.hw)) * steep + 15 * std::sqrt(1 + steep * steep);
                if (line <= base + 15 || s.x > o.x + o.hw || (!ridden && std::abs(previous - (base + 15)) > 0.5)) return;
                if (ridden && (line < previous - 0.5 || line > previous + 4)) return;
                double y = std::min(line, o.y + o.hh + 15.0);
                if (y > best) best = y, kind = o.id == part::SlopeWide ? 2 : 1;
                if (y > 0 && base - s.rampBase > 45 && o.id == part::Slope && ridden) kind = 3;
                if (!ridden) s.rampBase = base;
            });
            if (best > previous + 0.0001) {
                s.y = best;
                s.v = 0;
                s.ground = true;
                s.ramp = std::max(kind, ridden);
            } else if (ridden) {
                s.v = kRampSpeed[ridden - 1][s.speed] - pull;
                s.y = previous - pull * kMove;
                s.ramp = 0;
                leaving = true;
            }
        } else {
            s.ramp = 0;
        }

        // Who walks falls a bit in every step, until the ground or a block stops it.
        bool const standing = wasGround && s.mode == Mode::Ball && s.v == 0;
        if (wasGround && walks && !s.ramp && !leaving && !s.ground && !s.dash && s.v == 0 && orb != part::OrbSpider) {
            s.v = -gravity * pull;
            s.y += s.v * kMove;
        }

        // The ground, and the ceiling every mode but the cube and robot has
        if (s.y <= half) {
            s.y = half;
            if (jumper && s.flipped && !s.dash) s.dead = true;
            if (s.v <= 0) s.v = 0, s.ground = !s.flipped;
        }
        if (top > 0 && s.y >= top - half) {
            s.y = top - half;
            if (jumper && !s.flipped && !s.dash) s.dead = true;
            if (s.v >= 0) s.v = 0, s.ground = s.flipped;
        }

        if (s.y > 800) s.dead = true;  // an upside down cube that falls out of the level

        // Portals come before the blocks, so a player who stands on one already has the speed of falling.
        each([&](Shape const& o) {
            if (s.dead || isSolid(o.id) || isHazard(o.id) || !touches(o)) return;
            // The game uses up a gravity portal at the first touch, also when it changes nothing then.
            bool const portal = o.id == part::GravityDown || o.id == part::GravityUp || o.id == part::GravityFlip;
            bool const turn = portal && s.usedGravity != o.x && (o.id == part::GravityFlip || s.flipped == (o.id == part::GravityDown));
            if (portal) s.usedGravity = o.x;
            if (turn) {
                if (standing) s.v = 0, s.y = previous;  // a ball does not fall before it has left the block
                s.flipped = !s.flipped;
                gravity = -gravity;
                s.v /= 2;
                s.ground = false;
                s.boost = std::min(s.boost, 1);  // a robot stops going up
            }
            if (o.id == part::Mini) s.mini = true;
            if (o.id == part::Normal) s.mini = false;
            if (o.id == part::Dual) s.dual = true;
            if (o.id == part::DualEnd) s.dual = false;
            if (o.id == part::Teleport && s.usedPortal != o.x && std::abs(o.x - s.x) < half) s.usedPortal = o.x, s.y = o.y + o.offset, s.ground = false;
            for (int i = 0; i < static_cast<int>(kSpeedPortals.size()); ++i) if (o.id == kSpeedPortals[i]) s.speed = i;
            for (int i = 0; i < kModeCount; ++i) {
                if (o.id != kModePortals[i] || s.mode == static_cast<Mode>(i)) continue;
                // Out of a form that flies and into one halves the speed, each once.
                if (flies(s.mode)) s.v /= 2;
                s.mode = static_cast<Mode>(i);
                if (flies(s.mode)) s.v /= 2;
                s.boost = 0;
                s.dash = false;
            }
        });
        falling = gravity * s.v <= 0;

        each([&](Shape const& o) {
            if (s.dead || !isSolid(o.id)) return;
            if (std::abs(o.x - s.x) >= o.hw + half) return;
            double edge = o.y + gravity * o.hh;  // the side the player can stand on
            double feet = s.y - gravity * half, old = previous - gravity * half;
            if (s.ramp && o.y < s.y) return;  // inside the hill
            bool above = gravity * (old - edge) >= -0.01;
            if (above && falling && !leaving && gravity * (feet - edge) <= 0.01 && s.mode != Mode::Wave) {
                s.y = edge + gravity * half;
                s.v = 0;
                s.ground = true;
            } else if (leaving && above) {
                return;
            } else if (std::abs(o.y - s.y) < o.hh + half - 0.06) {
                s.dead = true;
            }
        });
        each([&](Shape const& o) {
            if (s.dead || isSolid(o.id) || !touches(o)) return;
            // A cube that walks to the foot of a slope goes up it.
            bool const foot = s.mode == Mode::Cube && !s.mini && s.ground && !s.flipped && !o.flipX && !o.flipY && std::abs(s.y - 15 - (o.y - o.hh)) < 0.5 && s.x < o.x - o.hw;
            if (isSlope(o.id) && !s.ramp && !leaving && !foot) {
                // The corner of the player that is deepest in the filled half
                double px = o.flipX ? std::max(s.x - half, double(o.x) - o.hw) : std::min(s.x + half, double(o.x) + o.hw);
                double py = o.flipY ? std::min(s.y + half, double(o.y) + o.hh) : std::max(s.y - half, double(o.y) - o.hh);
                double along = o.flipX ? o.x + o.hw - px : px - (o.x - o.hw), height = o.flipY ? o.y + o.hh - py : py - (o.y - o.hh);
                if (height * o.hw < along * o.hh) s.dead = true;
            }
            if (isHazard(o.id)) s.dead = true;
            else if (isPad(o.id) && s.usedPad != o.x) {
                s.usedPad = o.x;
                s.ramp = 0;
                if (o.id == part::PadSpider) return teleport(o.flipY ? -1 : 1, s.x);
                if (o.id == part::PadBlue) s.flipped = !s.flipped;
                s.fast = o.id == part::PadRed;
                s.boost = 0;
                if (s.mode != Mode::Wave) s.v = gravity * (o.id == part::PadRed && s.mini && s.mode == Mode::Ship ? 15.2 : o.id == part::PadRed && s.mini && s.mode == Mode::Ufo ? 15.68 : powerOf(kPads, o.id, s.mode)) * size;  // a blue one throws to the other side
                gravity = s.flipped ? -1 : 1;
                s.ground = false;
            }
        });
        s.v = std::round(s.v * 1000) / 1000;  // the game does this too
    }

    // -------------------------------------------------------------------- builder
namespace {
    struct Tuning {
        float slip;        // seconds every click may be too early or too late
        int unit;          // clicks fall on every so many quarters of a beat
        int skip;          // most extra moments to wait before a jump
        float tail;        // most beats of rest at the end of a phrase
        int levels;        // highest platform, in blocks
        float orbs, pads;  // chance of one more
        float plain;       // how often the floor just goes on, with spikes to jump over
        int spikes;        // most spikes next to each other
        float hug;         // room between the path and the obstacles
        float roof;        // how often a part has a roof
        float ship, ufo;   // free space above and below the path
        int width;         // of one step of a tunnel, in blocks
        bool tunnel;       // closed from start to end, otherwise loose gates
        int waveBelow, waveAbove, waveUnit;
        std::array<int, kSpeeds> speeds;  // chances
    };
    constexpr std::array<Tuning, kDifficultyCount> kTuning {{
        {0.070f, 4, 1, 4.0f, 2, 0.00f, 0.15f, 0.50f, 1, 40, 0.0f, 78, 88, 2, false, 2, 2, 4, {1, 0, 0, 0}},
        {0.055f, 4, 1, 3.5f, 3, 0.10f, 0.15f, 0.45f, 2, 30, 0.0f, 66, 76, 2, false, 2, 2, 4, {3, 1, 0, 0}},
        {0.045f, 2, 1, 3.0f, 4, 0.20f, 0.12f, 0.55f, 2, 24, 0.2f, 57, 67, 2, false, 2, 2, 4, {2, 2, 0, 0}},
        {0.036f, 2, 1, 2.5f, 5, 0.30f, 0.12f, 0.50f, 3, 18, 0.3f, 50, 59, 2, false, 2, 2, 4, {2, 3, 1, 0}},
        {0.030f, 2, 1, 2.5f, 5, 0.40f, 0.10f, 0.45f, 3, 14, 0.5f, 44, 52, 4, true,  2, 1, 2, {1, 3, 2, 0}},
        {0.025f, 2, 0, 2.2f, 6, 0.55f, 0.08f, 0.40f, 3, 11, 0.6f, 34, 40, 3, true,  1, 1, 2, {0, 2, 3, 0}},
        {0.021f, 1, 0, 2.0f, 6, 0.62f, 0.08f, 0.35f, 4, 8,  0.7f, 29, 34, 3, true,  1, 1, 2, {0, 2, 3, 1}},
        {0.017f, 1, 0, 1.8f, 6, 0.70f, 0.06f, 0.30f, 4, 6,  0.8f, 24, 29, 2, true,  1, 1, 2, {0, 1, 3, 2}},
        {0.014f, 1, 0, 1.6f, 6, 0.76f, 0.05f, 0.25f, 5, 4,  0.9f, 20, 24, 2, true,  1, 1, 2, {0, 1, 3, 3}},
        {0.011f, 1, 0, 1.5f, 6, 0.82f, 0.04f, 0.20f, 5, 2,  1.0f, 17, 20, 2, true,  1, 1, 1, {0, 0, 2, 4}},
    }};

    // A level is made like a song. Parts of 4 or 8 bars have one way of playing and end in a bar of rest with
    // a portal on the first beat of the next part. A part is made of phrases that come back: A A B A.
    // Clicks are on the beat; the obstacles are built around the path that follows from them.
    class Builder {
    public:
        Builder(BuildConfig const& config) : m_config(config), m_tune(kTuning[static_cast<size_t>(config.difficulty)]), m_rng(config.seed) {}

        BuildResult run() {
            int total = std::clamp(m_config.seconds, 10, 300) * 240;
            int bar = 0;
            while (barStep(bar) < 300) ++bar;
            double barSteps = m_config.beat.period * 4 * 240;
            int last = bar + std::max(3, static_cast<int>((total - barStep(bar)) / barSteps));
            bool large = barSteps * 8 < 11 * 240 || (m_config.seconds >= 60 && barSteps * 8 < 15 * 240);
            Mode mode = gate(Mode::Cube, bar, true);
            while (true) {
                int length = large ? 8 : 4;
                if (last - bar - length < 4) length = last - bar;
                bool final = bar + length >= last;
                // A bar of rest before the portal, half a bar when it has to be hard
                section(mode, bar, bar + length - (final ? 0 : 1), final || m_config.difficulty < Difficulty::EasyDemon ? 0 : beats(2));
                ++m_result.sections;
                bar += length;
                if (final) break;
                mode = gate(mode, bar, false);
            }
            rest(12);
            m_result.endX = m_cursor * kCell;
            m_result.seconds = m_steps / 240.f;
            m_result.window /= std::max(1, m_result.clicks);
            verify();
            return std::move(m_result);
        }

    private:
        using Objects = std::vector<BuildObject>;

        BuildConfig m_config;
        Tuning m_tune;
        Rng m_rng;
        BuildResult m_result;
        Simulator::State m_state;
        int m_steps = 0;      // physics steps since the start
        int m_cursor = 0;     // in blocks; everything before it is finished
        Mode m_last = Mode::Cube;
        bool m_roof = false;  // this part has a roof
        float m_best = 0;
        std::set<uint64_t> m_known;  // phrases that were used
        int m_depth = 0;      // how much deeper the pits of this part are

        // ---------------------------------------------------------------- time
        /// The step at a number of quarter beats after the first bar of the song.
        int tickStep(int quarters) const {
            return static_cast<int>(std::lround((m_config.beat.offset + quarters * m_config.beat.period / 4) * 240));
        }
        int barStep(int bar) const { return tickStep(bar * 16); }
        /// The first moment for a click at or after a step.
        int nextTick(int step, int unit) const {
            int n = static_cast<int>(std::floor((step / 240.0 - m_config.beat.offset) / (m_config.beat.period / 4 * unit))) * unit;
            while (tickStep(n) < step) n += unit;
            return n;
        }
        int beats(float count) const { return static_cast<int>(count * m_config.beat.period * 240); }
        double dx() const { return Simulator::stepX(m_state.speed); }
        double xAt(int step) const { return m_state.x + (step - m_steps) * dx(); }

        // ---------------------------------------------------------------- helpers
        static void put(Objects& out, int id, int column, float y, bool flipY = false, bool flipX = false) {
            out.push_back({id, (column + 0.5f) * kCell, y, flipY, flipX});
        }
        void commit(Objects const& objects) { m_result.objects.insert(m_result.objects.end(), objects.begin(), objects.end()); }

        Simulator world(Objects const& extra) const {
            Objects all = extra;
            for (size_t i = m_result.objects.size(); i-- > 0;) {
                auto const& o = m_result.objects[i];
                if (o.x > m_cursor * kCell - 150) all.push_back(o);
                else if (o.x < m_cursor * kCell - 3000) break;
            }
            return Simulator(all);
        }

        /// The button is held for a moment at every click.
        static bool held(std::vector<float> const& clicks, double x) {
            for (size_t i = clicks.size(); i-- > 0;) {
                if (x >= clicks[i] - 0.01) return x < clicks[i] + 11.99;
            }
            return false;
        }

        /// Plays up to a column and records the clicks and the time.
        bool advance(Objects const& extra, int toColumn, std::vector<float> const& clicks = {}) {
            auto sim = world(extra);
            auto s = m_state;
            int steps = 0;
            std::vector<BuildInput> inputs;
            while (s.x < toColumn * kCell) {
                bool down = held(clicks, s.x);
                if (down != s.down) inputs.push_back({static_cast<float>(s.x), down});
                sim.step(s, down);
                ++steps;
                if (s.dead) return false;
            }
            if (!s.ground) return false;
            m_state = s;
            m_steps += steps;
            m_cursor = toColumn;
            m_result.solution.insert(m_result.solution.end(), inputs.begin(), inputs.end());
            return true;
        }
        void rest(int columns) { if (columns > 0) advance({}, m_cursor + columns); }

        // ---------------------------------------------------------------- parts
        void section(Mode mode, int from, int to, int extra) {
            m_roof = m_rng.chance(m_tune.roof);
            m_depth = m_rng.below(2);
            std::array<uint64_t, 2> themes {m_rng.next(), m_rng.next()};
            if (mode == Mode::Cube || mode == Mode::Ball) {
                int size = to - from >= 6 ? 2 : 1;
                constexpr std::array order {0, 0, 1, 0};
                for (int i = 0; from < to; ++i) {
                    int end = std::min(from + size, to);
                    phrase(themes[order[i % 4]], barStep(end) + (end == to ? extra : 0));
                    from = end;
                }
            } else if (mode == Mode::Wave) {
                wave(barStep(from), barStep(to) + extra, themes);
            } else {
                fly(barStep(from), barStep(to) + extra, themes);
            }
        }

        /// Plays a phrase again when it was used before, otherwise looks for a new one.
        void phrase(uint64_t& theme, int until) {
            if (tryPhrase(theme, until, &m_best)) {
                if (m_known.contains(theme)) { tryPhrase(theme, until); return; }
            } else {
                m_best = -1;
            }
            // Demons take the busiest and tightest of many phrases.
            int wanted = m_config.difficulty < Difficulty::Insane ? 1 : 6 * (static_cast<int>(m_config.difficulty) - 3);
            uint64_t chosen = theme;
            int found = m_best >= 0;
            for (int attempt = 0; attempt < (found ? 250 : 400) && found < wanted; ++attempt) {
                uint64_t next = m_rng.next();
                float score = 0;
                if (!tryPhrase(next, until, &score)) continue;
                ++found;
                if (score > m_best) m_best = score, chosen = next;
            }
            if (found) {
                theme = chosen;
                m_known.insert(theme);
                tryPhrase(theme, until);
                return;
            }
            // Very rare: one half at a time
            int middle = m_steps + (until - m_steps) / 2;
            for (int end : {middle, until}) {
                bool done = false;
                for (int attempt = 0; attempt < 60 && !done; ++attempt) done = tryPhrase(m_rng.next(), end);
            }
            rest(static_cast<int>((xAt(until) - 8) / kCell) - m_cursor);
        }

        // ---------------------------------------------------------------- cube and ball
        /// Part of a floor, or of a ceiling for the ball
        struct Ledge { int from, to, level; bool top, plain; };
        enum class Kind : uint8_t { Jump, Pad, Orb };

        /// With a score the phrase is only tried, not built.
        bool tryPhrase(uint64_t theme, int until, float* score = nullptr) {
            Rng rng(theme);
            bool const ball = m_state.mode == Mode::Ball;
            double const dx = this->dx();
            int const slip = std::max(2, static_cast<int>(std::round(m_tune.slip * 240)));
            float const late = static_cast<float>(slip * dx);
            // Half the player may hang over an edge. Hard levels count on that.
            float const edge = m_config.difficulty >= Difficulty::Insane ? 13.f : 0.f;
            constexpr int rows = static_cast<int>(kBallHeight / kCell);
            // The next phrase can click on its first beat.
            int const end = static_cast<int>((xAt(until - slip - 3)) / kCell);
            if (end - m_cursor < 4) return false;

            Objects out;
            std::vector<float> clicks;
            std::vector<uint8_t> needed;
            std::vector<Ledge> ledges;
            auto s = m_state;
            int now = m_steps;
            auto sim = world(out);
            auto run = [&](int steps) {
                for (int i = 0; i < steps && !s.dead; ++i, ++now) sim.step(s, held(clicks, s.x));
                return !s.dead;
            };
            auto click = [&](Kind kind) {
                clicks.push_back(static_cast<float>(s.x));
                needed.push_back(kind != Kind::Orb);
                return run(1);
            };
            auto fill = [&](int column, int level, bool top) {
                for (int row = top ? level : 0; row < (top ? rows : level); ++row) put(out, kBlockId, column, (row + 0.5f) * kCell);
            };

            // First the route
            Ledge next {m_cursor, 0, 0, false, false};
            double landing = s.x, expected = s.x;
            bool first = true;
            while (true) {
                if (!first) {
                    // How long the platform gets is only known after the landing.
                    size_t mark = out.size();
                    for (int c = next.from; c <= static_cast<int>(expected / kCell) + 1; ++c) fill(c, next.level, next.top);
                    sim = world(out);
                    for (int i = 0; i < 300 && !s.ground; ++i) if (!run(1)) return false;
                    out.resize(mark);
                    landing = s.x;
                }
                double feet = s.y + (s.flipped ? 15 : -15);
                if (!s.ground || std::abs(feet - next.level * kCell) > 0.5) return false;
                bool home = !next.top && next.level == 0;
                int at = nextTick(now + slip + 1, m_tune.unit);
                if (m_tune.skip && rng.chance(0.35f)) at += m_tune.unit * (1 + rng.below(m_tune.skip));
                int jump = tickStep(at);
                bool last = home && !first && until - now <= beats(m_tune.tail);
                if (!last && until - jump < 75) {
                    if (!home || first) return false;
                    last = true;
                }
                bool pad = !last && !ball && rng.chance(m_tune.pads);
                double x = s.x + (jump - now) * dx;
                next.to = last ? end : static_cast<int>((x + (pad ? 42 : late - edge)) / kCell) + 1;
                if (last && (landing + late) / kCell + 1 > end) return false;
                for (auto const& other : ledges) if (other.top == next.top && other.to > next.from) return false;
                if (!first) for (int c = next.from; c < next.to; ++c) fill(c, next.level, next.top);
                ledges.push_back(next);
                // The player touches a pad exactly on the beat.
                if (pad) out.push_back({kPad, static_cast<float>(x + 26.5), next.level * kCell + 2.f});
                sim = world(out);
                first = false;
                if (last) break;
                if (!run(jump - now) || !s.ground) return false;
                if (pad) {
                    if (!run(3) || s.v < 10) return false;
                } else if (!click(Kind::Jump) || s.ground) {
                    return false;
                }

                bool orb = false;
                for (int n = 0; !ball && n < 6 && rng.chance(m_tune.orbs); ++n) {
                    int moment = nextTick(now + std::max(static_cast<int>(70 / dx), 30), m_tune.unit) + m_tune.unit * rng.below(m_tune.unit == 1 ? 3 : 2);
                    if (until - tickStep(moment) < 110) break;
                    auto before = s;
                    int then = now;
                    if (!run(tickStep(moment) - now)) return false;
                    if (s.ground || s.y < 60 || s.y > 225) {
                        s = before;
                        now = then;
                        break;
                    }
                    out.push_back({kOrb, static_cast<float>(s.x) + 4, static_cast<float>(s.y)});
                    sim = world(out);
                    if (!click(Kind::Orb) || s.v < 5) return false;
                    orb = true;
                }

                // Every height the path still passes on its way down is a possible platform.
                struct Option { int level; double x; };
                std::vector<Option> options;
                auto t = s;
                int since = 1, time = now;
                for (int i = 0; i < 320 && !t.dead; ++i, ++since, ++time) {
                    double before = t.y;
                    sim.step(t, held(clicks, t.x));
                    int side = t.flipped ? 1 : -1, natural = t.flipped ? rows : 0;
                    double a = before + side * 15, b = t.y + side * 15;
                    for (int level = t.flipped ? 5 : 0; level <= (t.flipped ? rows : ball ? 3 : m_tune.levels); ++level) {
                        double height = level * kCell, margin = level == natural ? 0.01 : 0;
                        bool crossed = t.flipped ? a < height && b >= height - margin : a > height && b <= height + margin;
                        if (!crossed || since < 26) continue;
                        // Soon the phrase has to be back where it started.
                        if (until - time < beats(m_tune.tail) && (level != 0 || t.flipped) && !(ball && t.flipped && until - time > 150)) continue;
                        options.push_back({level, t.x});
                    }
                    if (t.ground) break;
                }
                if (options.empty()) return false;
                auto pick = options[rng.below(static_cast<int>(options.size()))];
                bool plain = false;
                if (ball) {
                    // Mostly the real floor and ceiling
                    if (rng.chance(0.6f)) pick = options.back();
                } else if (!orb && !pad && rng.chance(m_tune.plain)) {
                    for (auto const& o : options) if (o.level == ledges.back().level) pick = o, plain = true;
                }
                expected = pick.x;
                next = {static_cast<int>((pick.x - late + edge) / kCell), 0, pick.level, s.flipped, plain};
            }

            // The lowest and highest the player gets in every column, also with one click too early or too late
            int count = end - m_cursor + 2;
            std::vector<float> low(count, 1e9f), high(count, -1e9f);
            auto play = [&](Simulator const& world, std::vector<float> const& route) {
                auto t = m_state;
                while (t.x < end * kCell) {
                    world.step(t, held(route, t.x));
                    if (t.dead) return false;
                    float y = static_cast<float>(t.y);
                    for (int c = static_cast<int>((t.x - 15) / kCell); c <= static_cast<int>((t.x + 15) / kCell); ++c) {
                        int i = c - m_cursor;
                        if (i >= 0 && i < count) low[i] = std::min(low[i], y), high[i] = std::max(high[i], y);
                    }
                }
                return t.ground && !t.flipped && t.y < 15.5;
            };
            auto shifted = [&](Simulator const& world, size_t i, float shift) {
                float exact = clicks[i];
                clicks[i] += shift;
                bool fine = play(world, clicks);
                clicks[i] = exact;
                return fine;
            };
            auto everyRoute = [&](Simulator const& world) {
                if (!play(world, clicks)) return false;
                for (size_t i = 0; i < clicks.size(); ++i) if (!shifted(world, i, -late) || !shifted(world, i, late)) return false;
                return true;
            };
            if (!everyRoute(sim)) return false;

            // Then the obstacles. Room between the path and a surface at a height, in a column:
            auto room = [&](int c, float height, bool top) {
                int i = c - m_cursor;
                if (i < 0 || i >= count || low[i] > high[i]) return 0.f;
                return top ? height - high[i] - 15 : low[i] - 15 - height;
            };
            constexpr float tip = 22;  // a spike needs this much
            auto spike = [&](int c, int level, bool top) { put(out, kSpike, c, level * kCell + (top ? -15 : 15), top); };
            for (bool top : {false, true}) {
                if (top && !ball) break;
                int const ground = top ? rows : 0, way = top ? -1 : 1;
                Ledge const* previous = nullptr;
                auto gap = [&](int from, int to, int a, int b, bool plain) {
                    if (from >= to) return false;
                    if (plain && a == b) {
                        // The floor goes on, with a group of spikes in the middle of the jump.
                        for (int c = from; c < to; ++c) fill(c, a, top);
                        int most = 0, start = 0;
                        for (int c = from, length = 0; c < to; ++c) {
                            length = room(c, a * kCell, top) >= tip ? length + 1 : 0;
                            if (length > most) most = length, start = c - length + 1;
                        }
                        // Demons get as many spikes as the jump allows.
                        int n = m_config.difficulty >= Difficulty::HardDemon ? most : std::min(most, m_tune.spikes);
                        if (n > 1 && m_config.difficulty < Difficulty::EasyDemon) n = 1 + rng.below(n);
                        for (int i = 0; i < n; ++i) spike(start + (most - n) / 2 + i, a, top);
                        return n > 0;
                    }
                    // A pit with one flat bottom full of spikes
                    int level = (top ? std::max(a, b) : std::min(a, b)) - way * (1 + m_depth);
                    level = top ? std::min(level, rows) : std::max(level, 0);
                    auto fits = [&] {
                        for (int c = from; c < to; ++c) if (room(c, level * kCell, top) < tip) return false;
                        return true;
                    };
                    while (level != ground && !fits()) level -= way;
                    int spikes = 0, most = ball && m_config.difficulty < Difficulty::Insane ? 2 + static_cast<int>(m_config.difficulty) : 999;
                    for (int c = from; c < to; ++c) {
                        if (level != ground) fill(c, level, top);
                        if (spikes < most && room(c, level * kCell, top) >= tip) spike(c, level, top), ++spikes;
                    }
                    return spikes > 0;
                };
                for (auto const& l : ledges) {
                    if (l.top != top) continue;
                    if (previous) {
                        bool wall = !top && l.level > previous->level && l.from == previous->to;
                        if (!gap(previous->to, l.from, previous->level, l.level, l.plain) && !wall) return false;
                    } else if (ball && l.from > m_cursor + 2 && m_config.difficulty >= Difficulty::Harder) {
                        gap(std::max(m_cursor, l.from - (m_config.difficulty >= Difficulty::EasyDemon ? 99 : 6)), l.from, ground, l.level, false);
                    }
                    previous = &l;
                }
                if (ball && previous && previous->to < end) gap(previous->to, std::min(end, previous->to + (m_config.difficulty >= Difficulty::EasyDemon ? 99 : 8)), previous->level, ground, false);
            }
            // The roof follows the path in long steps.
            if (!ball && m_roof) {
                for (size_t i = 0; i < ledges.size();) {
                    int from = ledges[i].from, to = from;
                    while (i < ledges.size() && to - from < 6) to = ++i < ledges.size() ? ledges[i].from : end;
                    float top = -1;
                    for (int c = from - 1; c <= to; ++c) if (c >= m_cursor && c - m_cursor < count) top = std::max(top, high[c - m_cursor]);
                    int row = static_cast<int>(std::ceil((top + 15 + m_tune.hug) / kCell));
                    if (row <= 9) for (int c = from; c < to; ++c) for (int r = row; r < row + 2; ++r) put(out, kBlockId, c, (r + 0.5f) * kCell);
                }
            }
            auto final = world(out);
            if (!everyRoute(final)) return false;
            // A jump nobody needs is not an obstacle.
            for (size_t i = 0; i < clicks.size(); ++i) {
                if (!needed[i]) continue;
                auto without = clicks;
                without.erase(without.begin() + i);
                if (play(final, without)) return false;
            }
            float space = 0;
            int const stride = score ? 4 : 1;  // a rough measure is enough to compare
            for (size_t i = 0; i < clicks.size(); ++i) {
                int side[2] {slip, slip};
                for (int d : {0, 1}) while (side[d] < 48 && shifted(final, i, static_cast<float>((d ? 1 : -1) * (side[d] + stride) * dx))) side[d] += stride;
                space += (side[0] + side[1]) / 480.f;
            }
            if (score) {
                float n = static_cast<float>(clicks.size());
                float tight = 0.015f + space / std::max(1.f, n);
                *score = n * n / (tight * tight);
                return true;
            }
            if (!advance(out, end, clicks)) return false;
            commit(out);
            m_result.clicks += static_cast<int>(clicks.size());
            m_result.window += space;
            return true;
        }

        // ---------------------------------------------------------------- ship and UFO
        struct Sample { float x, y; };

        /// Flies without obstacles first and returns the path. The button is pressed on the beat.
        std::vector<Sample> pilot(int start, int until, float clear, std::array<uint64_t, 2> const& themes) {
            std::vector<Sample> path;
            Simulator open {Objects {}};
            auto& s = m_state;
            bool const ship = s.mode == Mode::Ship;
            auto step = [&](bool down) {
                if (down != s.down) m_result.solution.push_back({static_cast<float>(s.x), down});
                open.step(s, down);
                ++m_steps;
                path.push_back({static_cast<float>(s.x), static_cast<float>(s.y)});
            };
            float const low = clear * 0.6f + 20, high = kFlyHeight - low;
            // One height for every two beats, in phrases of two bars
            std::array<std::array<float, 4>, 2> heights;
            for (int i = 0; i < 2; ++i) {
                Rng rng(themes[i]);
                float h = kFlyHeight / 2;
                for (auto& v : heights[i]) {
                    float move = rng.range(45, 100) * (rng.chance(0.5f) ? 1 : -1);
                    if (h + move < low || h + move > high) move = -move;
                    v = h = std::clamp(h + move, low, high);
                }
            }
            auto target = [&](int at) {
                int beat = std::max(0, static_cast<int>((at - start) / (m_config.beat.period * 240)));
                constexpr std::array order {0, 0, 1, 0};
                return heights[order[beat / 8 % 4]][beat / 2 % 4];
            };
            int const landing = until - 190, unit = std::max(2, m_tune.unit);
            // Looks a few beats ahead and takes the best way to hold or tap the button.
            std::array<float, 8> const holds {0, 0.12f, 0.25f, 0.4f, 0.55f, 0.7f, 0.85f, 1};
            int const choices = ship ? 8 : 2, deep = ship ? 2 : 3;
            auto holdSteps = [&](int choice, int length) {
                if (!ship) return choice ? 10 : 0;
                return std::min(length - 4, static_cast<int>(length * holds[choice]));
            };
            auto plan = [&](auto&& self, Simulator::State const& from, int tick, int depth) -> std::pair<float, int> {
                std::pair<float, int> best {1e18f, 0};
                int at = tickStep(tick), length = tickStep(tick + unit) - at;
                for (int choice = 0; choice < choices; ++choice) {
                    auto t = from;
                    int hold = holdSteps(choice, length);
                    float cost = 0, goal = target(at + length / 2);
                    for (int i = 0; i < length; ++i) {
                        open.step(t, i < hold);
                        float off = static_cast<float>(t.y) - goal;
                        cost += off * off / length;
                        if (t.y < low - 15 || t.y > high + 15) cost += 400;
                    }
                    cost += static_cast<float>(t.v * t.v) * (ship ? 60 : 4);
                    if (depth > 1) cost += self(self, t, tick + unit, depth - 1).first;
                    if (cost < best.first) best = {cost, choice};
                }
                return best;
            };
            while (m_steps < landing) {
                int tick = nextTick(m_steps, unit);
                while (m_steps < tickStep(tick)) step(false);
                if (m_steps >= landing) break;
                int length = tickStep(tick + unit) - m_steps, hold = holdSteps(plan(plan, s, tick, deep).second, length);
                for (int i = 0; i < length; ++i) step(i < hold);
            }
            // The last part leads back to the floor, through the next portal.
            while (m_steps < until || !s.ground) step(false);
            return path;
        }

        void fly(int start, int until, std::array<uint64_t, 2> const& themes) {
            float const clear = m_state.mode == Mode::Ship ? m_tune.ship : m_tune.ufo;
            int const first = m_cursor + 8;
            double const startX = m_state.x, speed = dx();
            int const startStep = m_steps;
            auto path = pilot(start, until, clear, themes);
            m_cursor = static_cast<int>(std::ceil(m_state.x / kCell));
            while (m_state.x < m_cursor * kCell) {
                Simulator(Objects {}).step(m_state, false);
                ++m_steps;
            }
            int const last = static_cast<int>((startX + (until - 120 - startStep) * speed) / kCell);

            Objects out;
            // Closes everything the path does not need in a number of columns.
            auto close = [&](int from, int to, bool tips) {
                float a = from * kCell - 16, b = to * kCell + 16, lo = 1e9f, hi = -1e9f;
                auto it = std::lower_bound(path.begin(), path.end(), a, [](Sample const& p, float x) { return p.x < x; });
                for (; it != path.end() && it->x <= b; ++it) lo = std::min(lo, it->y), hi = std::max(hi, it->y);
                if (lo > hi) return;
                int rows = static_cast<int>(kFlyHeight / kCell);
                for (bool up : {false, true}) {
                    float room = up ? kFlyHeight - hi - clear : lo - clear;
                    int n = std::clamp(static_cast<int>(std::floor(room / kCell)), 0, rows);
                    for (int c = from; c < to; ++c) for (int r = 0; r < n; ++r) {
                        bool tip = tips && r == n - 1;
                        float y = (r + 0.5f) * kCell;
                        put(out, tip ? kSpike : kBlockId, c, up ? kFlyHeight - y : y, up && tip);
                    }
                }
            };
            auto columnAt = [&](int step) { return static_cast<int>((startX + (step - startStep) * speed) / kCell); };
            if (m_tune.tunnel) {
                // One step with spikes in every bar, always at the same moment
                int c = first;
                for (int tick = nextTick(startStep, 4); c < last; tick += 4) {
                    int to = std::min(last, columnAt(tickStep(tick)));
                    while (c < to) {
                        int e = to - c < m_tune.width * 2 ? to : c + m_tune.width;
                        close(c, e, (tick / 4) % 4 == 0 && e == to);
                        c = e;
                    }
                }
            } else {
                int every = m_config.difficulty >= Difficulty::Hard ? 4 : 8;
                bool tips = m_rng.chance(0.5f);
                for (int tick = nextTick(startStep, every);; tick += every) {
                    int c = columnAt(tickStep(tick));
                    if (c + m_tune.width > last) break;
                    if (c >= first) close(c, c + m_tune.width, tips);
                }
            }
            commit(out);
        }

        // ---------------------------------------------------------------- wave
        /// Zigzags exactly over the corners of the grid, so the tunnel can be made of slopes.
        /// Every turn is at the corner closest to a beat.
        void wave(int start, int until, std::array<uint64_t, 2> const& themes) {
            Simulator open {Objects {}};
            auto& s = m_state;
            double const startX = s.x, speed = dx(), half = speed / 2;
            int const startStep = m_steps;
            auto hold = [&](bool down) {
                if (down != s.down) m_result.solution.push_back({static_cast<float>(s.x), down});
                open.step(s, down);
                ++m_steps;
            };
            auto columnAt = [&](int step) { return static_cast<int>(std::lround((startX + (step - startStep) * speed) / kCell)); };
            int tick = nextTick(std::max(start, m_steps + 40), 4);
            int at = std::max(m_cursor + 2, columnAt(tickStep(tick))), height = 0, first = at;
            std::vector<int> corners;  // height of the path at every column from `first`
            // The path comes off the ground 10 high, so it starts a third of a block past a corner.
            while (s.x < at * kCell + 10 - half) hold(false);
            corners.push_back(0);
            bool rising = true;
            std::array<Rng, 2> rngs {Rng(themes[0]), Rng(themes[1])};
            int phrase = -1;
            Rng rng(0);
            while (m_steps < until - 260 || !rising) {
                int now = std::max(0, static_cast<int>((m_steps - start) / (m_config.beat.period * 240 * 8) + 0.02));
                if (now != phrase) {
                    constexpr std::array order {0, 0, 1, 0};
                    phrase = now;
                    rng = rngs[order[phrase % 4]];
                }
                int const most = rising ? 9 - height : std::max(1, height - 1), least = rising && height == 0 ? 2 : 1;
                struct Option { int tick, length; };
                std::vector<Option> options;
                for (int t = tick + m_tune.waveUnit; t <= tick + 12; t += m_tune.waveUnit) {
                    int length = columnAt(tickStep(t)) - at;
                    if (length >= least && length <= most) options.push_back({t, length});
                }
                int length;
                if (options.empty()) {
                    length = std::clamp(columnAt(tickStep(tick + m_tune.waveUnit)) - at, least, std::max(least, most));
                    tick = nextTick(startStep + static_cast<int>(((at + length) * kCell - startX) / speed) - 4, 1);
                } else {
                    auto pick = options[rng.below(std::min<int>(options.size(), 3))];
                    length = pick.length;
                    tick = pick.tick;
                }
                for (int i = 0; i < length; ++i) corners.push_back(corners.back() + (rising ? 1 : -1));
                height = corners.back();
                at += length;
                // Turn at the step closest to the corner, measured across the path so errors do not add up.
                double corner = rising ? at + height : height - at;
                while ((rising ? s.x + s.y : s.y - s.x) * (rising ? 1 : -1) < corner * kCell * (rising ? 1 : -1) - half * 2) hold(rising);
                rising = !rising;
            }
            int last = at;
            while (m_steps < until || !s.ground) hold(false);
            m_cursor = static_cast<int>(std::ceil(s.x / kCell));
            while (s.x < m_cursor * kCell) hold(false);

            Objects out;
            int rows = static_cast<int>(kFlyHeight / kCell);
            for (int c = first; c < last; ++c) {
                int a = corners[c - first], b = corners[c - first + 1], low = std::min(a, b), high = std::max(a, b);
                int floor = low - m_tune.waveBelow, ceiling = high + m_tune.waveAbove;
                for (int row = 0; row < floor; ++row) put(out, kBlockId, c, (row + 0.5f) * kCell);
                if (floor >= 0) put(out, kSlope, c, (floor + 0.5f) * kCell, false, b < a);
                if (c < first + 3) continue;
                for (int row = ceiling; row < rows; ++row) put(out, kBlockId, c, (row + 0.5f) * kCell);
                if (ceiling <= rows) put(out, kSlope, c, (ceiling - 0.5f) * kCell, true, b > a);
            }
            commit(out);
        }

        // ---------------------------------------------------------------- portals
        /// Starts the next part on the first beat of a bar.
        Mode gate(Mode current, int bar, bool start) {
            Mode next = current;
            if (!start) {
                std::vector<Mode> options;
                for (int i = 0; i < kModeCount; ++i) {
                    auto mode = static_cast<Mode>(i);
                    if (mode == current || (mode != Mode::Cube && !m_config.modes[i])) continue;
                    options.push_back(mode);
                    if (mode != m_last) options.push_back(mode);  // less often straight back
                }
                m_last = current;
                if (!options.empty()) next = options[m_rng.below(static_cast<int>(options.size()))];
            }

            int speed = m_state.speed;
            if (m_config.speedChanges) {
                int total = 0;
                for (int chance : m_tune.speeds) total += chance;
                auto draw = [&] {
                    int pick = m_rng.below(total), out = 0;
                    while (pick >= m_tune.speeds[out]) pick -= m_tune.speeds[out++];
                    return out;
                };
                speed = draw();
                // Loud parts of the song are faster than quiet ones.
                auto const& energy = m_config.beat.energy;
                if (bar < static_cast<int>(energy.size())) {
                    float mean = 0, here = 0;
                    int n = std::min<int>(4, energy.size() - bar);
                    for (float e : energy) mean += e / energy.size();
                    for (int i = 0; i < n; ++i) here += energy[bar + i] / n;
                    if (here > mean * 1.05f) speed = std::max(speed, draw());
                    if (here < mean * 0.9f) speed = std::min(speed, draw());
                }
                // One step at a time, so the next part does not come as a surprise
                if (!start) speed = std::clamp(speed, m_state.speed - 1, m_state.speed + 1);
            }
            Objects out;
            double before = speed != m_state.speed && next != current ? 90 : 0;
            double way = (barStep(bar) - m_steps - before / Simulator::stepX(speed)) * dx() + before + 32;
            int at = static_cast<int>(std::lround((m_state.x + std::max(way, 150.0)) / kCell - 0.5));
            if (speed != m_state.speed) put(out, kSpeedPortals[speed], before > 0 ? at - 3 : at, 30);
            if (next != current) {
                put(out, kModePortals[static_cast<size_t>(next)], at, 45);
                // A wall above the portal, so it cannot be missed
                for (int c = at; c <= at + 1; ++c) for (int r = 3; r < 10; ++r) put(out, kBlockId, c, (r + 0.5f) * kCell);
            }
            advance(out, at + 2);
            commit(out);
            return next;
        }

        /// Plays the finished level from the start with the recorded clicks.
        void verify() {
            Simulator sim(m_result.objects);
            Simulator::State s;
            size_t next = 0;
            auto const& plan = m_result.solution;
            double off = 0;
            int steps = 0, presses = 0;
            while (s.x < m_result.endX && !s.dead) {
                bool down = s.down;
                while (next < plan.size() && plan[next].x <= s.x + 0.01f) down = plan[next++].down;
                if (down && !s.down) {
                    int tick = nextTick(steps, 1);
                    off += std::min(tickStep(tick) - steps, steps - tickStep(tick - 1)) / 240.0;
                    ++presses;
                }
                sim.step(s, down);
                ++steps;
            }
            m_result.offBeat = static_cast<float>(off / std::max(1, presses));
            m_result.verified = !s.dead;
        }
    };
}

    BuildResult LevelBuilder::build(BuildConfig const& config) {
        if (config.everything) return buildEverything(config);
        // Some seeds do not work out; the same seed still always gives the same level.
        BuildResult result;
        for (uint64_t i = 0; i < 8; ++i) {
            auto next = config;
            next.seed = Rng(config.seed).fork(i).next();
            result = Builder(next).run();
            if (result.verified) break;
        }
        return result;
    }
}
