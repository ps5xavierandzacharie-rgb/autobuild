#include <cstdio>
#include <chrono>
#include "Platformer.hpp"
#include "Core.hpp"
#include <atomic>
#include <queue>
#include <thread>
#include <set>
#include <unordered_map>

namespace yfad::platformer {
    // -------------------------------------------------------------------- physics
    namespace {
        constexpr double kMove = 0.225, kMax = 5.77, kGain = 0.125, kTurn = 0.1875, kOver = 0.98875, kPull = 0.216, kJump = 11.18, kHalf = 15, kEdge = 2.6;

        constexpr bool isSpike(int id) { return id == part::Spike || id == part::Pit || id == part::SmallSpike || id == part::MiniSpike; }
        constexpr bool isSolid(int id) { return id == part::Block || id == part::Plank; }
        /// What an orb or a pad gives, as a part of the speed of a jump
        constexpr double strength(int id) {
            switch (id) {
                case part::OrbYellow: return 1;
                case part::OrbPink: return 0.72;
                case part::OrbRed: return 1.38;
                case part::PadYellow: return 16 / kJump;
                case part::PadPink: return 10.4 / kJump;
                case part::PadRed: return 20 / kJump;
            }
            return 0;
        }
        constexpr bool isOrb(int id) { return id == part::OrbYellow || id == part::OrbPink || id == part::OrbRed; }
        int columnOf(double x) { return static_cast<int>(std::floor(x / kCell)); }
        constexpr int kCubePortal = 12, kShipPortal = 13;
    }

    Walker::Walker(std::vector<Piece> const& pieces, std::vector<Mover> const& movers, bool ship) : m_movers(movers), m_ship(ship) {
        float low = 1e9f, high = -1e9f;
        for (auto const& p : pieces) if (strength(p.id) > 0 && !p.look) {
            auto const size = hitbox(p.id);
            m_bouncers.push_back({p.x, p.y, size.w / 2, size.h / 2, -1, false, false, p.id});
        }
        for (auto const& p : pieces) if (!p.look && (p.id == kCubePortal || p.id == kShipPortal)) m_portals.push_back({p.x, p.y, 12, 37, -1, false, false, p.id});
        for (auto const& p : pieces) {
            if (p.look || (!isSolid(p.id) && !isSpike(p.id))) continue;
            float const away = p.mover >= 0 ? movers[p.mover].dx : 0;
            low = std::min({low, p.x, p.x + away}), high = std::max({high, p.x, p.x + away});
        }
        if (low > high) return;
        m_first = columnOf(low) - 4;
        m_columns.resize(columnOf(high) + 5 - m_first);
        for (auto const& p : pieces) {
            if (p.look || (!isSolid(p.id) && !isSpike(p.id))) continue;
            auto const size = hitbox(p.id);
            Shape s {p.x, p.y, size.w / 2, size.h / 2, p.mover, isSolid(p.id), p.flipY, p.id};
            float const away = p.mover >= 0 ? movers[p.mover].dx : 0;
            for (int c = columnOf(p.x - s.hw + std::min(0.f, away)); c <= columnOf(p.x + s.hw + std::max(0.f, away)); ++c) m_columns[c - m_first].push_back(s);
        }
    }

    double Walker::bounce(State const& s, bool orbs, Margin const& margin) const {
        double const less = margin.side * 0.5;
        for (auto const& o : m_bouncers) if (isOrb(o.id) == orbs && std::abs(s.x - o.x) < o.hw + kHalf - less && std::abs(s.y - o.y) < o.hh + kHalf - (orbs ? less : 0)) return strength(o.id);
        return 0;
    }

    double Walker::phase(Mover const& m, int time) {
        int const t = ((time % (2 * m.half)) + 2 * m.half) % (2 * m.half);
        double const f = static_cast<double>(t < m.half ? t : t - m.half) / m.half;
        double const eased = f < 0.5 ? 2 * f * f : 1 - 2 * (1 - f) * (1 - f);
        return t < m.half ? eased : 1 - eased;
    }

    void Walker::step(State& s, int way, bool down, Margin const& margin) const {
        if (s.dead) return;
        // A portal changes the form. Measured: the game keeps the speed, and halves the speed up or down.
        for (auto const& o : m_portals) {
            bool const toShip = o.id == kShipPortal;
            if (toShip == s.ship || std::abs(s.x - o.x) >= o.hw + kHalf || std::abs(s.y - o.y) >= o.hh + kHalf) continue;
            s.ship = toShip, s.vy *= 0.5, s.rides = -1, s.slides = true, s.slow = 0, s.ramp = 0;
            s.vx = toShip ? s.vx * 0.9 : s.vx / 0.9;
        }
        if (m_ship || s.ship) return this->fly(s, way, down, margin);
        bool const pressed = down && !s.down;
        s.down = down;
        s.wants = down && (pressed || s.wants);
        ++s.time;

        // To the side
        if (way) {
            s.ramp = 0;
            if (s.vx * way < 0) s.vx += way * kTurn;
            else if (std::abs(s.vx) < kMax) s.vx += way * kGain;
            if (std::abs(s.vx) > kMax) s.vx *= kOver;
        } else if (s.vx != 0) {
            // The game still counts the first steps after walking off an edge as on the ground (measured in a tower).
            if (s.ramp == 0) s.slideOnGround = s.ground || s.off <= 6;
            s.vx *= s.ground || s.slideOnGround ? std::max(0.78, 0.955 - 0.0105 * s.ramp) : std::max(0.85, 0.955 - 0.0024 * s.ramp);
            ++s.ramp;
            if (std::abs(s.vx) < 0.01) s.vx = 0;
        }
        // A platform takes along who stands on it.
        if (s.rides >= 0) {
            auto const& m = m_movers[s.rides];
            double const moved = phase(m, s.time) - phase(m, s.time - 1);
            s.x += m.dx * moved, s.y += m.dy * moved;
        }
        // Up and down. Who keeps the button down jumps again in the step of landing, before gravity.
        double const bottom = s.y - kHalf, head = s.y + kHalf;
        bool const before = s.ground;
        if (margin.side > 0 && down && s.ground && s.edge) return void(s.dead = true);  // too late
        double const orb = s.wants && !s.ground ? this->bounce(s, true, margin) : 0;
        if (down && s.ground) s.vy = (pressed ? kJump - kPull : kJump) * margin.jump, s.wants = false;
        else if (orb > 0) s.vy = (kJump * orb - kPull) * margin.jump, s.wants = false;
        else s.vy = std::max(s.vy - kPull, -15.0);
        bool const standing = s.ground && !down;
        s.off = down && s.ground || orb > 0 ? 1000 : s.ground ? 0 : std::min(s.off + 1, 1000);  // a jump is not walking off
        s.ground = s.edge = false;
        s.x += s.vx * kMove;
        s.y += s.vy * kMove;
        if (s.x < -30) s.x = -30, s.vx = 0;  // the level ends there
        if (s.y <= kHalf) s.y = kHalf, s.vy = 0, s.ground = true;

        int const middle = columnOf(s.x) - m_first;
        bool const strict = margin.side > 0;
        int const rode = s.rides;
        bool firm = s.ground;  // stands on more than the last bit of a platform
        s.rides = -1;
        for (int c = std::max(0, middle - 1); c <= middle + 1 && c < static_cast<int>(m_columns.size()); ++c) for (auto const& o : m_columns[c]) {
            double ox = o.x, oy = o.y;
            if (o.mover >= 0) {
                auto const& m = m_movers[o.mover];
                double const at = phase(m, s.time);
                ox += m.dx * at, oy += m.dy * at;
            }
            double const dx = s.x - ox, dy = s.y - oy, wide = o.hw + kHalf, tall = o.hh + kHalf;
            if (!o.solid) {
                double const more = strict ? margin.side * 0.6 : 0.3;
                if (std::abs(dx) < wide + more && std::abs(dy) < tall + more) return void(s.dead = true);
                continue;
            }
            double const px = wide - std::abs(dx), py = tall - std::abs(dy);
            if (px <= -margin.side || py <= -margin.side) continue;
            // A mover comes up to somebody who stands on it.
            double const give = o.mover >= 0 ? 14 : 10;
            bool const above = s.vy <= 0 && bottom >= oy + o.hh - give;
            if (py <= 0 && !(above && o.mover >= 0 && o.mover == rode && py > -3)) {
                // Near, but not in it. Beside it is fine, and so is standing on the block next to it.
                if (strict && !above && s.vy > 0 && px > 0 && px < 8 && dy < 0) return void(s.dead = true);
                continue;
            }
            if (strict) {
                // Not too close past a corner either
                if (px <= 0) {
                    if (!above && py < 12 && px > -std::min(margin.side, std::max(2.2, 0.35 * margin.side))) return void(s.dead = true);
                    continue;
                }
                // Only right under something, not at its corner
                if (s.vy > 0 && px >= 8 && head <= oy - o.hh + 10) { s.y = oy - tall, s.vy = 0; continue; }
                if (!above && py > 12) { s.x = ox + (dx < 0 ? -wide : wide), s.vx = 0; continue; }  // against a wall
                if (!above) return void(s.dead = true);
                s.y = oy + tall, s.vy = 0, s.ground = true, s.rides = o.mover;
                firm = firm || px >= margin.side;
                continue;
            }
            if (px <= 0) continue;
            // The very edge of a block does not hold anybody.
            if (px > kEdge || standing) {
                if (above) { s.y = oy + tall, s.vy = 0, s.ground = true, s.rides = o.mover; continue; }
                if (s.vy > 0 && head <= oy - o.hh + 10) { s.y = oy - tall, s.vy = 0, s.ground = before && s.y <= bottom + kHalf + 0.01; continue; }
            }
            if (px > 0.35 && py > 0.35) s.x = ox + (dx < 0 ? -wide : wide), s.vx = 0;
        }
        double const pad = m_bouncers.empty() ? 0 : this->bounce(s, false, margin);
        if (pad > 0 && !s.pad) s.vy = kJump * pad * margin.jump, s.ground = false, s.rides = -1;
        s.pad = pad > 0;
        if (s.wants && !s.ground) if (double const late = this->bounce(s, true, margin); late > 0) s.vy = kJump * late * margin.jump, s.wants = false;
        s.edge = strict && s.ground && !firm;
        if (s.edge && !before) s.dead = true;  // landed on the very edge
    }

    void Walker::fly(State& s, int way, bool down, Margin const& margin) const {
        constexpr double most = kMax * 0.9, top = 300;
        s.down = down;
        ++s.time;
        if (down) s.slides = false;
        if (way) {
            s.slow = 0;
            if (s.vx * way < 0) s.vx += way * kTurn * 0.9;
            else if (std::abs(s.vx) < most) s.vx += way * kGain * 0.9;
            if (std::abs(s.vx) > most) s.vx *= kOver;
        } else {
            s.vx *= std::max(0.775, 0.955 - 0.225 * s.slow);
            s.slow += s.slides ? 0.045 : 0.0045;
            if (std::abs(s.vx) < 0.01) s.vx = 0;
        }
        if (down) s.vy += s.vy > 1.9155 ? 0.086 : 0.108;
        else s.vy -= s.vy > 1.9155 ? 0.083 : 0.055;
        s.vy = std::clamp(s.vy, -6.4, 8.0);
        s.ground = false;
        double const bottom = s.y - kHalf, head = s.y + kHalf;
        s.x += s.vx * kMove / 0.9, s.y += s.vy * kMove;
        if (s.x < -30) s.x = -30, s.vx = 0;
        if (m_ship) {  // the room of the fight
            if (s.y <= kHalf) s.y = kHalf, s.vy = 0, s.ground = s.slides = true;
            if (s.y >= top - kHalf) s.y = top - kHalf, s.vy = 0, s.slides = true;
        }

        int const middle = columnOf(s.x) - m_first;
        for (int c = std::max(0, middle - 1); c <= middle + 1 && c < static_cast<int>(m_columns.size()); ++c) for (auto const& o : m_columns[c]) {
            double ox = o.x, oy = o.y;
            if (o.mover >= 0) {
                auto const& m = m_movers[o.mover];
                double const at = phase(m, s.time);
                ox += m.dx * at, oy += m.dy * at;
            }
            double const dx = s.x - ox, dy = s.y - oy, px = o.hw + kHalf - std::abs(dx), py = o.hh + kHalf - std::abs(dy);
            if (!o.solid) {
                double const more = std::max(0.3, margin.side);
                if (px > -more && py > -more) return void(s.dead = true);
                continue;
            }
            if (px <= 0 || py <= 0) continue;
            if (px > kEdge && s.vy <= 0 && bottom >= oy + o.hh - 10) s.y = oy + o.hh + kHalf, s.vy = 0, s.ground = s.slides = true;
            else if (px > kEdge && s.vy > 0 && head <= oy - o.hh + 10) s.y = oy - o.hh - kHalf, s.vy = 0, s.slides = true;
            else if (py > 0.35 || m_ship) s.x = ox + (dx < 0 ? -1 : 1) * (o.hw + kHalf), s.vx = 0;  // slides over a seam, as in the game
        }
    }

    std::vector<Piece> Level::during(Room const& room) const {
        std::vector<Piece> out;
        for (auto const& p : pieces) if (p.set == kAlways || p.set == room.set || (p.set == kBody && room.set >= 0)) out.push_back(p);
        return out;
    }

    int settle(Walker::State const& s, double x) {
        // Letting go takes a few steps to stop, and turning is faster.
        double const ahead = s.x + s.vx * kMove * (std::abs(s.vx) > 3 ? 14 : 8), away = x - ahead;
        if (std::abs(x - s.x) < 1 && std::abs(s.vx) < 1) return 0;
        if (std::abs(away) < 0.7) return 0;
        return away > 0 ? 1 : -1;
    }

    Walker::State play(Walker const& walker, Room const& room, double off, Margin const& margin) {
        Walker::State s;
        s.x = room.x + off, s.y = room.y;
        int way = 0;
        bool down = false;
        size_t next = 0;
        for (int i = 0; i < room.steps && !s.dead; ++i) {
            while (next < room.inputs.size() && room.inputs[next].step <= i) way = room.inputs[next].way, down = room.inputs[next].down, ++next;
            walker.step(s, way, down, margin);
        }
        return s;
    }

    // -------------------------------------------------------------------- search
    namespace {
        struct Box { float x0, y0, x1, y1; };

        /// Looks for the fastest way from the start of a room to its end. Empty when there is none, or it takes too long to find.
        // Which draft this thread is working on, and the first one that is fine: after that one nothing is needed any more.
        thread_local std::atomic<int> const* t_best = nullptr;
        thread_local int t_index = 0;
        bool needless() { return t_best && *t_best < t_index; }

#ifdef YFAD_TESTS
        std::atomic<long long> g_calls, g_nodes, g_fails, g_failNodes, g_timedFails, g_fullFails;
#endif
        bool solve(Walker const& walker, Room& room, Box const& box, Margin const& margin, int cycle, int grain, int most, Config const& config, Walker::State* state = nullptr) {
            struct Node { Walker::State s; int parent, steps; int8_t way; bool jump, hold = false; };
            double const greed = room.timed ? 3 : 2;
            // Kept for the next search: asking for this memory again every time costs more than the search.
            static thread_local std::vector<Node> nodes;
            static thread_local std::vector<std::pair<uint64_t, int>> seen;  // by place, how many steps it took; an open hash table
            static thread_local std::vector<uint32_t> used;
            nodes.clear();
            if (seen.empty()) seen.assign(1 << 18, {~0ull, 0});
            for (auto i : used) seen[i].first = ~0ull;
            used.clear();
            auto place = [&](uint64_t k) {
                uint32_t i = static_cast<uint32_t>((k * 0x9E3779B97F4A7C15ull) >> 46);
                while (seen[i].first != ~0ull && seen[i].first != k) i = (i + 1) & ((1 << 18) - 1);
                return i;
            };
            auto key = [&](Walker::State const& s) {
                auto part = [](double v, double size) { return static_cast<uint64_t>(static_cast<int64_t>(std::floor(v / size)) & 0xfff); };
                return part(s.x, room.timed ? 7 : 4) | part(s.y, 5) << 12 | part(s.vy, room.timed ? 2.4 : 1.8) << 24 | part(s.vx, room.timed ? 2.4 : 1.5) << 36 | (room.timed ? part(s.time % cycle, 48) : 0) << 48 | static_cast<uint64_t>(s.ground) << 60 | static_cast<uint64_t>(s.ship) << 61;
            };
            auto left = [&](Walker::State const& s) {
                double const dx = std::max(0.0, std::abs(room.toX - s.x) - 10), dy = room.toY - s.y;
                return std::max(dx / (kMax * kMove), dy > 0 ? dy / 1.1 : -dy / 3);
            };
            using Entry = std::pair<double, int>;
            std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
            Node first;
            if (state) first.s = *state;
            else first.s.x = room.x, first.s.y = room.y;
            first.parent = -1, first.steps = 0, first.way = 0, first.jump = false;
            nodes.push_back(first);
            open.push({left(first.s), 0});
            int end = -1;
            for (int tries = 0; !open.empty() && end < 0 && static_cast<int>(nodes.size()) < most; ++tries) {
                if ((tries & 255) == 0 && (config.stopped() || needless())) return false;
                int const at = open.top().second;
                open.pop();
                bool const ground = nodes[at].s.ground, flying = nodes[at].s.ship;
                for (int jump = 0; jump <= (ground || flying || walker.orb(nodes[at].s, margin) ? 1 : 0) && end < 0; ++jump) for (int way = -1; way <= 1 && end < 0; ++way) {
                    // A ship holds the button as long as it wants; a cube only taps it.
                    Node n {nodes[at].s, at, nodes[at].steps + grain, static_cast<int8_t>(way), jump == 1, jump == 1 && flying};
                    bool done = false;
                    for (int i = 0; i < grain && !n.s.dead; ++i) {
                        walker.step(n.s, way, jump && (n.hold || i < 4), margin);
                        if (n.s.x < box.x0 || n.s.x > box.x1 || n.s.y < box.y0 || n.s.y > box.y1) n.s.dead = true;
                        done = n.s.ground && !n.s.edge && !n.s.ship && std::abs(n.s.x - room.toX) < 14 && std::abs(n.s.y - room.toY) < 1;
                    }
                    if (n.s.dead) continue;
                    auto const k = key(n.s);
                    auto const slot = place(k);
                    auto* const it = &seen[slot];
                    bool const fresh = it->first != k;
                    if (fresh) *it = {k, n.steps}, used.push_back(slot);
                    // Starting to walk is so slow that it stays in the same place for a while.
                    auto const& old = nodes[at].s;
                    // And so does waiting for something that moves.
                    bool const waits = room.timed && way == 0 && n.s.ground && std::abs(n.s.vx) < 0.01;
                    bool const same = !fresh && k == key(old) && (waits || std::abs(n.s.x - old.x) > 0.05 || std::abs(n.s.vx - old.vx) > 0.05 || std::abs(n.s.y - old.y) > 0.05);
                    if (!fresh && !same) {
                        if (it->second <= n.steps && !done) continue;
                        it->second = n.steps;
                    }
                    nodes.push_back(n);
                    int const id = static_cast<int>(nodes.size()) - 1;
                    if (done) end = id;
                    else open.push({n.steps + greed * left(n.s), id});
                }
            }
#ifdef YFAD_TESTS
            g_calls++, g_nodes += nodes.size(), g_fails += end < 0, g_failNodes += end < 0 ? nodes.size() : 0, g_timedFails += end < 0 && room.timed, g_fullFails += end < 0 && static_cast<int>(nodes.size()) >= most;
#endif
            if (end < 0) return false;
            std::vector<int> way;
            for (int i = end; nodes[i].parent >= 0; i = nodes[i].parent) way.push_back(i);
            std::reverse(way.begin(), way.end());
            room.inputs.clear();
            room.jumps = 0;
            Input last {-1, 0, false};
            auto input = [&](int step, int8_t w, bool down) {
                if (last.step >= 0 && last.way == w && last.down == down) return;
                last = {step, w, down};
                room.inputs.push_back(last);
            };
            int at = 0;
            for (int i : way) {
                input(at, nodes[i].way, nodes[i].jump);
                if (nodes[i].hold) ++room.jumps;
                else if (nodes[i].jump) ++room.jumps, input(at + 4, nodes[i].way, false);
                at = nodes[i].steps;
            }
            room.steps = at;
            if (state) *state = nodes[end].s;
            return true;
        }

        struct Stop { double x, y; };
        /// The same for a room with places in between that are known to be reachable from each other
        bool solve(Walker const& walker, Room& room, std::vector<Stop> const& stops, Box const& box, Margin const& margin, int cycle, int grain, int most, Config const& config) {
            if (stops.size() < 2) return solve(walker, room, box, margin, cycle, grain, most, config);
            Walker::State s;
            s.x = room.x, s.y = room.y;
            Room all = room;
            all.inputs.clear();
            all.steps = all.jumps = 0;
            for (auto const& stop : stops) {
                Room part = room;
                part.toX = static_cast<float>(stop.x), part.toY = static_cast<float>(stop.y);
                if (!solve(walker, part, box, margin, cycle, grain, std::min(most, room.timed ? 24000 : 4000), config, &s)) return false;
                for (auto i : part.inputs) i.step += all.steps, all.inputs.push_back(i);
                all.steps += part.steps, all.jumps += part.jumps;
            }
            room = all;
            return true;
        }

        // ---------------------------------------------------------------- rooms
        struct Tune {
            double side, jump;  // what is left over when it is played well
            float gap;          // between two platforms, in blocks
            int width;          // widest platform
            float spikes;       // chance
            float movers;
            int parts;          // obstacles in one room
            int half;           // steps a mover takes for one way
        };
        constexpr std::array<Tune, kDifficultyCount> kTunes {{
            {9.0, 0.915, 2.2f, 4, 0.05f, 0.20f, 2, 600},
            {8.0, 0.925, 2.6f, 4, 0.12f, 0.25f, 2, 600},
            {7.0, 0.935, 3.0f, 3, 0.22f, 0.30f, 3, 540},
            {6.5, 0.945, 3.3f, 3, 0.32f, 0.35f, 3, 540},
            {6.0, 0.955, 3.6f, 3, 0.42f, 0.40f, 3, 480},
            {5.0, 0.965, 3.9f, 2, 0.52f, 0.45f, 4, 480},
            {4.5, 0.975, 4.2f, 2, 0.60f, 0.50f, 4, 420},
            {4.0, 0.980, 4.4f, 2, 0.68f, 0.50f, 4, 420},
            {3.5, 0.985, 4.6f, 1, 0.76f, 0.55f, 5, 360},
            {3.0, 0.990, 4.8f, 1, 0.84f, 0.60f, 5, 360},
        }};

        struct Draft {
            std::vector<Piece> pieces;
            std::vector<Mover> movers;  // of this room only
            Room room;
            Box box {};
            std::vector<Stop> stops;  // places to stand on the way, in order
            std::vector<Room> hops;   // how to get from each to the next
            bool easy = false;        // can be done a lot worse than it has to be
            struct { float at = 0, top = 0; int way = 1; } next;  // where the room after it starts, for Only Up
        };

        class Maker {
        public:
            explicit Maker(Config const& config) : m_config(config), m_rng(config.seed * 0x9E3779B97F4A7C15ull + static_cast<uint64_t>(config.kind)), m_hard(static_cast<int>(config.difficulty)), m_tune(kTunes[m_hard]) {}
            Level make() {
                m_level.cycle = 2 * m_tune.half;
                switch (m_config.kind) {
                    case Kind::Tower: this->tower(); break;
                    case Kind::OnlyUp: this->onlyUp(); break;
                    case Kind::Rooms: this->rooms(); break;
                    default: this->obby();
                }
                return std::move(m_level);
            }
        private:
            Config const& m_config;
            Rng m_rng;
            int m_hard;
            Tune m_tune;
            Level m_level;
            decltype(Draft::next) m_next;
            static thread_local Rng* t_rng;  // of the draft this thread is making
            Rng& rng() { return t_rng ? *t_rng : m_rng; }
            std::array<int, 16> m_used {};  // how often every kind of room was made

            static float cell(float c) { return (c + 0.5f) * kCell; }
            /// Blocks from column c on, with their top at `top`
            static void floor(Draft& d, float c, int wide, float top, int mover = -1, bool thin = false) {
                for (int i = 0; i < wide; ++i) d.pieces.push_back({thin ? part::Plank : part::Block, cell(c + i), top - (thin ? 7 : 15), false, 0, mover});
            }
            static void spike(Draft& d, float c, float top, bool hangs = false, int mover = -1, int id = part::Spike) {
                d.pieces.push_back({id, cell(c), hangs ? top - 15 : top + 15, hangs, 0, mover});
            }
            /// An orb or a pad; y is its middle, or what a pad lies on
            static void orb(Draft& d, float c, float y, int id) { d.pieces.push_back({id, cell(c), y}); }
            static void pad(Draft& d, float c, float top, int id) { d.pieces.push_back({id, cell(c), top + hitbox(id).h / 2}); }
            static int mover(Draft& d, float dx, float dy, int half) {
                d.movers.push_back({dx, dy, half});
                return static_cast<int>(d.movers.size()) - 1;
            }
            float roll(float a, float b) { return rng().range(a, b); }
            bool anyOrb() const { return allowed(part::OrbYellow) || allowed(part::OrbPink) || allowed(part::OrbRed); }
            bool anyPad() const { return allowed(part::PadYellow) || allowed(part::PadPink) || allowed(part::PadRed); }
            bool allowed(int id) const { return std::find(m_config.off.begin(), m_config.off.end(), id) == m_config.off.end(); }
            /// One of these that may be used, by weight; 0 when none may
            int pick(std::initializer_list<std::pair<int, float>> options) {
                float all = 0;
                for (auto [id, w] : options) if (allowed(id)) all += w;
                if (all <= 0) return 0;
                float r = roll(0, all);
                for (auto [id, w] : options) if (allowed(id) && (r -= w) <= 0) return id;
                for (auto [id, w] : options) if (allowed(id)) return id;
                return 0;
            }
            bool chance(float p) { return rng().chance(p); }
            bool moving() { return m_config.moving && chance(m_tune.movers); }

            /// Pieces of the level that are near enough to matter
            std::vector<Piece> near(Box const& box) const {
                std::vector<Piece> out;
                for (auto const& p : m_level.pieces) {
                    auto const& m = p.mover >= 0 ? m_level.movers[p.mover] : Mover {};
                    if (std::max(p.x, p.x + m.dx) > box.x0 - 60 && std::min(p.x, p.x + m.dx) < box.x1 + 60 && std::max(p.y, p.y + m.dy) > box.y0 - 60 && std::min(p.y, p.y + m.dy) < box.y1 + 60) out.push_back(p);
                }
                return out;
            }
            /// How long to look for a way past something that moves. A tower tries many platforms, so it gives up sooner on one.
            int timedHop() const { return m_config.kind == Kind::Tower ? 4000 : 16000; }
            /// Can somebody get from one place in a draft to another?
            bool hop(Draft& d, double x, double y, double toX, double toY) {
                int const first = static_cast<int>(m_level.movers.size());
                auto pieces = this->near(d.box);
                for (auto p : d.pieces) {
                    if (p.mover >= 0) p.mover += first;
                    pieces.push_back(p);
                }
                auto movers = m_level.movers;
                movers.insert(movers.end(), d.movers.begin(), d.movers.end());
                Room room;
                room.x = static_cast<float>(x), room.y = static_cast<float>(y), room.toX = static_cast<float>(toX), room.toY = static_cast<float>(toY), room.name = "hop";
                // Movers further away do not matter.
                double const x0 = std::min(x, toX) - 100, x1 = std::max(x, toX) + 100, y0 = std::min(y, toY) - 60, y1 = std::max(y, toY) + 100;
                room.timed = std::any_of(pieces.begin(), pieces.end(), [&](Piece const& p) {
                    if (p.mover < 0) return false;
                    auto const& m = movers[p.mover];
                    return std::max(p.x, p.x + m.dx) > x0 && std::min(p.x, p.x + m.dx) < x1 && std::max(p.y, p.y + m.dy) > y0 && std::min(p.y, p.y + m.dy) < y1;
                });
                Walker const walker(pieces, movers);
                Margin const margin {m_tune.side, m_tune.jump};
                // What was added may be in the way of what was already there.
                int const grain = m_hard >= 7 ? 6 : 8;
                for (auto& before : d.hops) {
                    before.timed |= room.timed;
                    auto const s = play(walker, before, 0, margin);
                    if (!s.dead && s.ground && std::abs(s.y - before.toY) < 1) continue;
                    if (!solve(walker, before, d.box, margin, m_level.cycle, grain, before.timed ? timedHop() : 1500, m_config)) return false;
                }
                if (!solve(walker, room, d.box, margin, m_level.cycle, grain, room.timed ? timedHop() : 1500, m_config)) return false;
                d.hops.push_back(room);
                d.stops.push_back({toX, toY});
                return true;
            }
            /// Adds something to a draft when it can be reached. draw gives where to stand, and where that is.
            template <class F>
            bool grow(Draft& d, double& x, double& y, F&& draw, int tries = 14) {
                for (int i = 0; i < tries && !m_config.stopped() && !needless(); ++i) {
                    Draft next = d;
                    double toX = x, toY = y;
                    if (!draw(next, toX, toY) || !this->hop(next, x, y, toX, toY)) continue;
                    d = std::move(next), x = toX, y = toY;
                    return true;
                }
                return false;
            }
            /// Finds a way through a draft and adds it to the level. Too easy ones are only used when nothing else comes.
            template <class F>
            bool add(F&& draw, int tries = 14) {
                // Many drafts at the same time. The first one in order that is good enough is used, so a seed always gives the same level.
                int const base = static_cast<int>(m_level.movers.size());
                uint64_t const seed = m_rng.next();
                std::vector<std::optional<Draft>> found(tries);
                std::vector<char> easy(tries, 0);
                std::atomic<int> next = 0, best = tries, stop = tries;
                // Towers have mostly easy floors: a few more tries after the first easy one are enough.
                int const extra = m_config.kind == Kind::Tower ? 6 : tries;
                auto lower = [](std::atomic<int>& a, int v) { for (int b = a; v < b && !a.compare_exchange_weak(b, v););};
                auto work = [&] {
                    for (int i; (i = next++) < stop && !m_config.stopped();) {
                        Rng own(seed + i * 0x632BE59BD9B4E019ull);
                        t_rng = &own, t_best = &stop, t_index = i;
                        auto d = this->attempt(draw, base);
                        t_rng = nullptr, t_best = nullptr;
                        if (!d) continue;
                        easy[i] = d->easy;
                        found[i] = std::move(d);
                        if (easy[i]) { lower(stop, i + extra); continue; }
                        lower(best, i), lower(stop, i);
                    }
                };
                std::vector<std::thread> threads;
                int const many = std::min(tries, std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 2, 1, 16));
                for (int i = 1; i < many; ++i) threads.emplace_back(work);
                work();
                for (auto& t : threads) t.join();
                if (m_config.stopped()) return false;
                int use = best;
                for (int i = 0; use == tries && i < tries; ++i) if (found[i]) use = i;
                if (use == tries) return false;
                auto& d = *found[use];
                m_level.movers.insert(m_level.movers.end(), d.movers.begin(), d.movers.end());
                m_level.pieces.insert(m_level.pieces.end(), d.pieces.begin(), d.pieces.end());
                m_level.rooms.push_back(d.room);
                m_next = d.next;
                return true;
            }
            template <class F>
            std::optional<Draft> attempt(F&& draw, int base) {
                Draft d;
                if (!draw(d)) return {};
                for (auto& p : d.pieces) if (p.mover >= 0) p.mover += base;
                auto pieces = this->near(d.box);
                pieces.insert(pieces.end(), d.pieces.begin(), d.pieces.end());
                auto movers = m_level.movers;
                movers.insert(movers.end(), d.movers.begin(), d.movers.end());
                d.room.timed = std::any_of(pieces.begin(), pieces.end(), [](Piece const& p) { return p.mover >= 0; });
                Walker const walker(pieces, movers);
                int const grain = m_hard >= 7 ? 6 : 8, most = d.room.timed ? 60000 : 30000;
                if (!solve(walker, d.room, d.stops, d.box, {m_tune.side, m_tune.jump}, m_level.cycle, grain, most, m_config)) return {};
                // The same clicks do not have to work with the whole jump, so it is solved again.
                if (!solve(walker, d.room, d.stops, d.box, {m_tune.side, 1}, m_level.cycle, grain, most, m_config)) return {};
                for (double off : {-1.2, 0.0, 1.2}) {
                    auto const s = play(walker, d.room, off, {1.0, 1});
                    if (s.dead || s.ship || !s.ground || std::abs(s.y - d.room.toY) > 1 || std::abs(s.x - d.room.toX) > 26) return {};
                }
                // The rooms before it have to work with it there. Screens are too far from each other for that.
                if (!d.room.warp) for (size_t k = m_level.rooms.size() - std::min<size_t>(m_level.rooms.size(), 5); k < m_level.rooms.size(); ++k) {
                    auto const& before = m_level.rooms[k];
                    auto all = this->near({std::min(before.x, before.toX) - 300, before.y - 100, std::max(before.x, before.toX) + 300, before.toY + 200});
                    all.insert(all.end(), d.pieces.begin(), d.pieces.end());
                    auto const s = play(Walker(all, movers), before);
                    if (s.dead || s.ship || !s.ground || std::abs(s.y - before.toY) > 1 || std::abs(s.x - before.toX) > 26) return {};
                }
                Room easy = d.room;
                d.easy = m_hard >= 3 && m_config.kind != Kind::OnlyUp && solve(walker, easy, d.stops, d.box, {m_tune.side + 5, m_tune.jump - 0.045}, m_level.cycle, 8, 20000, m_config);
                return d;
            }

            void obby();
            void rooms();
            void tower();
            void onlyUp();
            void finish();
        };

        thread_local Rng* Maker::t_rng = nullptr;

        // Kinds of obstacles beside each other over a pit of spikes
        void Maker::obby() {
            bool const boss = m_config.kind == Kind::Boss, walled = boss;
            constexpr float roof = 525;
            int column = -1;   // where the place to rest starts
            float top = 0;
            auto rest = [&](Draft& d, int c, float t) {
                floor(d, static_cast<float>(c), 3, t);
                d.room.toX = cell(c + 1.f), d.room.toY = t + kHalf;
            };
            auto open = [&](Draft& d) { d.room.x = m_level.rooms.empty() ? 0 : cell(column + 1.f), d.room.y = top + kHalf; };
            auto close = [&](Draft& d, int c, float t) {
                rest(d, c, t);
                d.box = {d.room.x - 40, 62, cell(c + 2.f) + 20, 600};
                if (m_level.rooms.empty()) d.box.y0 = 0;
                if (!walled) return;
                // A wall with a door above the place to rest, and a roof over the whole room
                for (float y = t + 135; y < roof; y += kCell) d.pieces.push_back({part::Block, cell(c + 1.f), y});
                for (float y = t - 45; y > 0; y -= kCell) d.pieces.push_back({part::Block, cell(c + 1.f), y});
                if (m_level.rooms.empty()) return;
                for (int i = column + 1; i <= c + 1; ++i) d.pieces.push_back({part::Block, cell(static_cast<float>(i)), roof});
            };
            // Up from the ground
            bool const started = this->add([&](Draft& d) {
                open(d);
                d.room.name = "start";
                int const wide = 3, first = 5;
                for (int i = 0; i < 5; ++i) for (int r = 0; r <= i; ++r) floor(d, static_cast<float>(first + i * wide), wide, (r + 1) * kCell);
                close(d, first + 5 * wide, 150);
                for (int r = 0; r < 4; ++r) floor(d, static_cast<float>(first + 5 * wide), 3, (r + 1) * kCell);
                return true;
            }, 1);
            if (!started) return;
            auto done = [&] { auto const& r = m_level.rooms.back(); column = static_cast<int>(std::lround((r.toX - 15) / kCell)) - 1, top = r.toY - kHalf; };
            done();
            float const low = 120, high = 330;
            auto height = [&](float from, float most) {
                float const up = 15.f * static_cast<int>(roll(-5, most / 15 + 0.99f));
                return std::clamp(from + up, low, high);
            };
            float const step = m_tune.jump >= 0.95 ? 45 : 30;
            auto gap = [&] { return std::round(roll(std::max(1.5f, m_tune.gap * 0.6f), m_tune.gap) * 2) / 2; };
            int last = -1;
            for (int n = 1; n < m_config.rooms && !m_config.stopped(); ++n) {
                bool made = false;
                for (int tries = 0; tries < 12 && !made && !m_config.stopped(); ++tries) {
                    int kind = 0;
                    float best = 1e9f;
                    for (int k = boss ? 9 : 0; k < (boss ? 14 : 16); ++k) {
                        if (!boss && k >= 9 && k < 14) continue;
                        if (k == last || (!m_config.moving && (k == 3 || k == 4 || k == 7 || k == 8)) || (m_hard < 2 && (k == 5 || k == 8))) continue;
                        if ((k == 14 && !anyOrb()) || (k == 15 && !anyPad())) continue;  // switched off
                        if (float const score = m_used[k] + rng().unit() * 1.5f + tries * rng().unit(); score < best) best = score, kind = k;
                    }
                    made = this->add([&](Draft& d) {
                        open(d);
                        float c = column + 3.f, t = top;
                        int const parts = std::max(1, m_tune.parts + rng().below(2) - rng().below(2));
                        switch (kind) {
                            case 0: {  // gaps
                                d.room.name = "gaps";
                                for (int i = 0; i < parts; ++i) {
                                    int const w = 1 + rng().below(m_tune.width);
                                    c += gap(), t = height(t, step);
                                    bool const thin = chance(0.4f);
                                    floor(d, c, w, t, -1, thin);
                                    if (w > 2 && chance(m_tune.spikes)) spike(d, c + 1, t);
                                    c += w;
                                }
                                break;
                            }
                            case 1: {  // a long floor with spikes
                                d.room.name = "spikes";
                                c += 1, t = height(t, 30);
                                int const groups = parts + 1, start = static_cast<int>(c);
                                c += 2;
                                for (int i = 0; i < groups; ++i) {
                                    int const many = 1 + rng().below(std::min(3, 1 + m_hard / 2));
                                    for (int k = 0; k < many; ++k) spike(d, c + k, t);
                                    if (m_hard > 4 && chance(0.4f)) floor(d, c + many + 1, 1, t + 30);
                                    c += many + 2 + (m_hard < 6 ? 2 : 1) + rng().below(2);
                                }
                                floor(d, static_cast<float>(start), static_cast<int>(c) - start, t);
                                break;
                            }
                            case 2: {  // pillars out of the pit
                                d.room.name = "pillars";
                                for (int i = 0; i <= parts; ++i) {
                                    c += std::min(3.5f, gap()), t = 30 * std::round(height(t, step) / 30);
                                    for (float y = t; y > 1; y -= kCell) floor(d, c, 1, y);
                                    c += 1;
                                }
                                break;
                            }
                            case 3: {  // platforms that go from side to side
                                d.room.name = "moving";
                                for (int i = 0; i < std::max(1, parts / 2); ++i) {
                                    int const w = m_hard < 4 ? 3 : 2;
                                    float const far = 60.f + 30 * rng().below(3);
                                    c += 1.5f, t = height(t, 30);
                                    int const m = mover(d, far, 0, m_tune.half);
                                    floor(d, c, w, t, m, true);
                                    if (m_hard > 5 && chance(0.5f)) spike(d, c + (w - 1) / 2.f + 0.5f, t + 105, true);
                                    c += w + far / kCell + 1.5f;
                                    if (chance(0.5f)) floor(d, c, 1, t), c += 1;
                                }
                                break;
                            }
                            case 4: {  // a lift
                                d.room.name = "lift";
                                float const up = t < 200 ? 90.f + 30 * rng().below(3) : -90;
                                c += 1.5f;
                                int const m = mover(d, 0, up, m_tune.half);
                                floor(d, c, m_hard < 5 ? 3 : 2, t - 15, m, true);
                                c += (m_hard < 5 ? 3 : 2) + 1.5f;
                                t = std::clamp(t + up, low, high + 30);
                                floor(d, c, 2, t);
                                if (chance(m_tune.spikes)) for (float y = t - 60; y > 60; y -= kCell) floor(d, c + 1, 1, y);
                                c += 2;
                                break;
                            }
                            case 5: {  // under a low roof
                                d.room.name = "crawl";
                                c += 1.5f, t = height(t, 0);
                                int const start = static_cast<int>(c), length = 8 + 2 * parts;
                                floor(d, static_cast<float>(start), length, t);
                                for (int i = 2; i < length - 1; ++i) d.pieces.push_back({part::Block, cell(static_cast<float>(start + i)), t + 135});
                                for (int i = 3; i < length - 2; i += 3 + rng().below(2)) spike(d, static_cast<float>(start + i), chance(0.5f) ? t : t + 120, d.pieces.empty());
                                for (auto& p : d.pieces) if (p.id == part::Spike && p.y > t + 60) p.flipY = true, p.y = t + 105;
                                c = static_cast<float>(start + length);
                                break;
                            }
                            case 6: {  // stairs
                                d.room.name = "stairs";
                                bool const down = t > 240;
                                for (int i = 0; i <= parts; ++i) {
                                    int const w = std::max(2, m_tune.width);
                                    c += 0.5f * rng().below(m_hard < 5 ? 3 : 5);
                                    t = std::clamp(t + (down ? -step : step), low, high + 60);
                                    floor(d, c, w, t);
                                    if (chance(m_tune.spikes)) spike(d, c + (down ? 0 : w - 1), t);
                                    c += w;
                                }
                                break;
                            }
                            case 7: {  // spikes that walk over the floor
                                d.room.name = "patrol";
                                c += 1, t = height(t, 30);
                                int const start = static_cast<int>(c);
                                c += 2;
                                for (int i = 0; i < std::max(1, parts / 2); ++i) {
                                    float const far = 90.f + 30 * rng().below(3);
                                    int const m = mover(d, far, 0, m_tune.half);
                                    spike(d, c, t, false, m);
                                    if (m_hard > 6) spike(d, c + 1, t, false, m);
                                    c += far / kCell + 3;
                                }
                                floor(d, static_cast<float>(start), static_cast<int>(c) - start, t);
                                break;
                            }
                            // What a boss does: over a floor without holes, so it is only about its attacks
                            case 9: case 10: case 11: case 12: case 13: {
                                constexpr std::array names {"boss rain", "boss sweep", "boss ground", "boss shots", "boss rage"};
                                d.room.name = names[kind - 9];
                                int const attacks = 2 + m_hard / 3, every = std::max(4, 6 - m_hard / 4), length = 4 + attacks * every;
                                int const start = static_cast<int>(c);
                                t = height(t, 0);
                                floor(d, static_cast<float>(start), length, t);
                                for (int i = 0; i < attacks; ++i) {
                                    float const at = static_cast<float>(start + 3 + i * every + rng().below(2));
                                    int const half = chance(0.3f) && m_hard > 1 ? m_tune.half / 2 : m_tune.half, many = 1 + rng().below(m_hard < 4 ? 1 : 2);
                                    switch (kind == 13 ? 9 + rng().below(4) : kind) {
                                        case 9: {  // falls out of the sky
                                            int const m = mover(d, 0, -300, m_tune.half / 2);
                                            for (int k = 0; k < many; ++k) spike(d, at + k, t + 330, true, m);
                                            break;
                                        }
                                        case 10: {  // runs over the floor
                                            int const m = mover(d, (every - 1) * kCell * (chance(0.5f) ? 1.f : -1.f), 0, half);
                                            spike(d, d.movers[m].dx > 0 ? at - 1 : at + every - 2, t, false, m);
                                            break;
                                        }
                                        case 11: {  // comes out of the floor
                                            int const m = mover(d, 0, 33, half);
                                            for (int k = 0; k <= many; ++k) spike(d, at + k, t - 33, false, m);
                                            break;
                                        }
                                        default: {  // flies by at the height of a jump
                                            int const m = mover(d, -90.f - 30 * rng().below(4), 0, chance(0.5f) ? m_tune.half / 2 : half);
                                            spike(d, at + 3, t + (chance(0.65f) ? 8 : 55), false, m);
                                        }
                                    }
                                }
                                c = static_cast<float>(start + length);
                                break;
                            }
                            case 14: {  // from orb to orb
                                d.room.name = "orbs";
                                int const many = 1 + rng().below(1 + m_hard / 3);
                                for (int i = 0; i < many; ++i) {
                                    int const id = pick({{part::OrbYellow, 0.6f}, {part::OrbPink, 0.2f}, {part::OrbRed, 0.2f}});
                                    if (!id) return false;
                                    c += roll(2.5f, 3.8f), t = std::clamp(t + 15 * rng().below(4) - 15, low, high);
                                    orb(d, c, t + 60, id);
                                }
                                c += 2.5f + rng().unit();
                                t = height(t, 30);
                                floor(d, c, 2, t);
                                if (allowed(part::OrbYellow) && chance(m_tune.spikes)) orb(d, c + 4, t + 60, part::OrbYellow), c += 4;
                                c += 2;
                                break;
                            }
                            case 15: {  // too high or too far without a pad
                                d.room.name = "pads";
                                for (int i = 0; i < std::max(1, parts / 2); ++i) {
                                    int const id = pick({{part::PadYellow, 0.6f}, {part::PadPink, 0.16f}, {part::PadRed, 0.24f}});
                                    if (!id) return false;
                                    c += std::min(3.f, gap()), t = height(t, 30);
                                    floor(d, c, 2, t);
                                    pad(d, c + 1, t, id);
                                    c += 2 + roll(1.5f, id == part::PadRed ? 6.f : 4.f);
                                    if (id != part::PadPink && chance(m_tune.spikes)) for (float y = t + 60; y > 60; y -= kCell) floor(d, c - 1.5f, 1, y);
                                    t = std::clamp(t + (id == part::PadPink ? 30.f : id == part::PadYellow ? 75.f : 105.f), low, high + 30);
                                    floor(d, c, 2, t);
                                    c += 2;
                                }
                                break;
                            }
                            default: {  // spikes that come up between the platforms
                                d.room.name = "geysers";
                                for (int i = 0; i < std::max(1, parts - 1); ++i) {
                                    int const m = mover(d, 0, 120, m_tune.half);
                                    c += 0.5f;
                                    spike(d, c + 0.5f, t - 90, false, m);
                                    floor(d, c + 0.5f, 1, t - 90, m);
                                    c += 2.5f;
                                    floor(d, c, 2, t);
                                    c += 2;
                                }
                            }
                        }
                        c += kind == 1 || kind == 5 || kind == 7 || kind > 8 ? 1.f : std::min(3.f, gap());
                        t = std::clamp(15 * std::round(t / 15), low, high);
                        close(d, static_cast<int>(std::ceil(c)), t);
                        return true;
                    });
                    if (made) ++m_used[kind], last = kind;
                }
                if (!made) return;
                done();
            }
            this->finish();
            // The pit
            for (int c = 5; c < column + 12; ++c) {
                bool const full = std::any_of(m_level.pieces.begin(), m_level.pieces.end(), [&](Piece const& p) { return p.y < 16 && std::abs(p.x - cell(static_cast<float>(c))) < 25; });
                if (!full) m_level.pieces.push_back({part::Spike, cell(static_cast<float>(c)), 15});
            }
        }

        // Small rooms of one screen, with a portal to the next. Every one is about one thing.
        void Maker::rooms() {
            constexpr int wide = kScreenWide, high = kScreenHigh, from = 3, to = 14;
            constexpr std::array names {"gaps", "spiky ascent", "spikes", "pillars", "moving platform", "lift", "patrol", "low roof", "orbs", "pads", "geysers", "drop", "ladder", "bounce", "crushers", "timing", "ship"};
            constexpr auto moves = [](int k) { return k == 4 || k == 5 || k == 6 || k == 10 || k == 14 || k == 15; };
            float const step = m_tune.jump >= 0.95 ? 45 : 30;
            auto gap = [&] { return std::round(roll(std::max(1.5f, m_tune.gap * 0.6f), m_tune.gap) * 2) / 2; };
            int last = -1;
            for (int n = 0; n < m_config.rooms && !m_config.stopped(); ++n) {
                // Rows of 20 screens, so a long level does not get too wide for the game
                float const x0 = 20.f + n % 20 * 40, base = 600.f + n / 20 * 600, roof = base + high * kCell;  // its first column and its floor
                bool made = false;
                std::array<float, names.size()> failed {};
                for (int tries = 0; tries < 20 && !made && !m_config.stopped(); ++tries) {
                    int kind = 0;
                    float best = 1e9f;
                    for (int k = 0; k < static_cast<int>(names.size()); ++k) {
                        if (k == last || (!m_config.moving && moves(k)) || (m_hard < 2 && (k == 7 || k == 10 || k == 14))) continue;
                        if ((k == 8 && !anyOrb()) || (k == 9 && !allowed(part::PadRed) && !allowed(part::PadYellow)) || (k == 13 && !anyPad())) continue;  // switched off
                        if (k == 16 && (!m_config.shipRooms || n == 0)) continue;
                        if (float const score = m_used[k] + failed[k] + rng().unit() * 1.5f; score < best) best = score, kind = k;
#if defined(YFAD_TESTS) || defined(YFAD_DEVTOOLS)
                        if (auto only = std::getenv("YFAD_ROOM"); only && n > 0 && std::atoi(only) == k) best = -1e9f, kind = k;
#endif
                    }
                    made = this->add([&](Draft& d) {
                        auto snap = [](float v) { return 15 * std::round(v / 15); };
                        auto change = [&](float t, float up) { return std::clamp(t + 15.f * static_cast<int>(roll(-4, up / 15 + 0.99f)), 45.f, 150.f); };
                        // Heights count from the floor of the room, columns from its left wall.
                        auto ground = [&](float c, int w, float t, int m = -1, bool thin = false) { floor(d, x0 + c, w, base + t, m, thin); };
                        auto solid = [&](float c, int w, float t) { for (float y = t; y > 1; y -= kCell) ground(c, w, y); };
                        auto thorn = [&](float c, float t, bool hangs = false, int m = -1) { spike(d, x0 + c, base + t, hangs, m); };
                        float in = 45, out = 45;  // how high it starts and ends
                        float c = from, t = in;
                        d.room.name = names[kind];
                        switch (kind) {
                            case 0: {
                                in = t = snap(roll(45, 105));
                                for (int i = 0; i < 6 && to - c > m_tune.gap; ++i) {
                                    int const w = 1 + rng().below(m_tune.width);
                                    c += gap(), t = change(t, step);
                                    if (c + w > to - 1) return false;
                                    ground(c, w, t, -1, chance(0.4f));
                                    if (w > 2 && chance(m_tune.spikes)) thorn(c + 1, t);
                                    c += w;
                                }
                                out = change(t, step);
                                break;
                            }
                            case 1: {
                                in = t = 30;
                                while (c < to - 1) {
                                    int const w = std::min(to - static_cast<int>(c), 2 + rng().below(2));
                                    t = std::min(t + step, 165.f);
                                    solid(c, w, t);
                                    if (w > 1 && chance(0.35f + m_tune.spikes * 0.7f)) thorn(c + w - 1, t);
                                    c += w;
                                }
                                out = std::min(t + (t < 150 ? 30 : 0), 165.f);
                                break;
                            }
                            case 2: {
                                in = out = t = snap(roll(30, 75));
                                solid(from, to - from, t);
                                for (c += 1; c < to - 1;) {
                                    int const many = std::min(to - 1 - static_cast<int>(c), 1 + rng().below(std::min(3, 1 + m_hard / 2)));
                                    for (int k = 0; k < many; ++k) thorn(c + k, t);
                                    c += many + (m_hard < 6 ? 3 : 2) + rng().below(2);
                                }
                                break;
                            }
                            case 3: {
                                in = t = snap(roll(45, 90));
                                while (to - c > std::min(3.5f, m_tune.gap)) {
                                    c += std::min(3.5f, gap()), t = change(t, step);
                                    if (c > to - 2) return false;
                                    solid(c, 1, t);
                                    c += 1;
                                }
                                out = change(t, step);
                                break;
                            }
                            case 4: {
                                in = out = snap(roll(60, 105));
                                int const w = m_hard < 4 ? 3 : 2;
                                float const far = (to - from - w - 3 + (m_hard > 5 ? -1 : 0)) * kCell;
                                int const m = mover(d, far, 0, m_tune.half);
                                ground(c + 1.5f, w, in, m, true);
                                int const many = m_hard < 2 ? 0 : 1 + rng().below(1 + m_hard / 4);
                                for (int i = 0; i < many; ++i) thorn(from + 4.f + i * 3 + rng().below(2), in + 120, true), ground(from + 4.f + i * 3, 2, in + 150);
                                if (m_hard > 3 && chance(0.5f)) solid(from + 5.f, 1, in - 45);
                                break;
                            }
                            case 5: {
                                in = 45, out = 165;
                                int const w = m_hard < 5 ? 3 : 2;
                                float const at = from + 1.5f + rng().below(4);
                                if (at > from + 2) ground(from + 1.f, 1, 45);
                                ground(at, w, 30, mover(d, 0, 120, m_tune.half), true);
                                float const then = at + w + 1.5f;
                                if (then < to - 3) {
                                    int const all = std::min(3, to - 2 - static_cast<int>(std::ceil(then)));
                                    solid(then, all, 135);
                                    if (all > 1 && chance(m_tune.spikes)) thorn(then + all - 1, 135);
                                }
                                break;
                            }
                            case 6: {
                                in = out = t = snap(roll(30, 75));
                                solid(from, to - from, t);
                                int const many = m_hard < 3 ? 1 : 2;
                                float const part = static_cast<float>(to - from - 1) / many;
                                for (int i = 0; i < many; ++i) {
                                    int const m = mover(d, (part - 2) * kCell, 0, many == 1 ? m_tune.half : m_tune.half / (1 + rng().below(2)));
                                    thorn(from + 1 + i * part, t, false, m);
                                    if (m_hard > 6) thorn(from + 2 + i * part, t, false, m);
                                }
                                break;
                            }
                            case 7: {
                                in = out = t = snap(roll(30, 75));
                                solid(from, to - from, t);
                                for (int i = 1; i < to - from - 1; ++i) for (float y = t + 150; y < high * kCell + 1; y += kCell) ground(from + static_cast<float>(i), 1, y);
                                for (int i = 2; i < to - from - 1; i += 3 + rng().below(2)) {
                                    if (chance(0.6f)) thorn(from + static_cast<float>(i), t);
                                    else thorn(from + static_cast<float>(i), t + 120, true);
                                }
                                break;
                            }
                            case 8: {
                                in = t = snap(roll(45, 90));
                                int const many = 1 + rng().below(m_hard < 3 ? 2 : 3);
                                for (int i = 0; i < many; ++i) {
                                    c += roll(2, 3.5f), t = std::clamp(t + 15.f * rng().below(4) - 15, 30.f, 120.f);
                                    if (c > to - 2) return false;
                                    int const id = pick({{part::OrbYellow, 0.65f}, {part::OrbPink, 0.21f}, {part::OrbRed, 0.14f}});
                                    if (!id) return false;
                                    orb(d, x0 + c, base + t + 60, id);
                                }
                                if (to - c > 5) ground(c + 3, 1, std::clamp(t, 45.f, 120.f), -1, true);
                                out = change(t, 45);
                                break;
                            }
                            case 9: {
                                in = 45;
                                if (!allowed(part::PadRed) && !allowed(part::PadYellow)) return false;
                                bool const red = allowed(part::PadRed) && (!allowed(part::PadYellow) || chance(0.3f));
                                float const at = from + static_cast<float>(rng().below(3)), up = red ? 105.f : 75.f;  // with room to spare: phones were too tight
                                solid(from, static_cast<int>(at) - from + 2, 45);
                                pad(d, x0 + at + 1, base + 45, red ? part::PadRed : part::PadYellow);
                                float const wall = at + 2 + roll(1, 2.5f);
                                solid(wall, 1, 45 + up - 15);
                                if (chance(m_tune.spikes)) thorn(wall, 45 + up - 15);
                                else if (int const second = pick({{part::PadPink, 0.5f}, {part::PadYellow, 0.5f}}); second && to - wall > 5) ground(wall + 3, 1, 90, -1, true), pad(d, x0 + wall + 3, base + 90, second);
                                // Somewhere to land right behind the wall: one pad does not carry you over the whole pit (players fell short).
                                if (to - wall > 4) solid(wall + 2, 2, 45);
                                out = snap(roll(45, 45 + up));
                                break;
                            }
                            case 10: {
                                in = out = t = snap(roll(60, 90));
                                while (c < to - 3) {
                                    int const m = mover(d, 0, 105, m_tune.half);
                                    ground(c + 0.5f, 1, t - 60, m), thorn(c + 0.5f, t - 60, false, m);
                                    c += 2;
                                    int const w = std::min(2, to - static_cast<int>(c));
                                    solid(c, w, t), c += w;
                                }
                                break;
                            }
                            case 11: {
                                in = 165, out = 30;
                                solid(from, to - from, 30);
                                float const at = from + 2.f + rng().below(3);
                                for (float y = 135 + 15.f * rng().below(2); y < high * kCell + 1; y += kCell) ground(at + 3, 1, y);
                                if (chance(0.7f)) ground(at - 1, 2, 90, -1, true);
                                for (int i = from; i < to - 1; ++i) if (chance(0.15f + m_tune.spikes * 0.45f)) thorn(static_cast<float>(i), 30);
                                break;
                            }
                            case 12: {
                                in = t = 15, out = 165;
                                solid(from, to - from, 15);
                                float const at = from + 2.f + rng().below(3);
                                int side = rng().below(2);
                                for (t = 60; t < 165; t += 45, side ^= 1) {
                                    ground(at + (side ? 2.5f + 0.5f * rng().below(1 + m_hard / 4) : 0), 2, t, -1, true);
                                    if (chance(m_tune.spikes * 0.4f)) thorn(at + (side ? 3.5f : 0), t);
                                }
                                // Only the ladder goes over the wall.
                                solid(to - 1, 1, 165);
                                if (to - at > 7) ground(at + 5, 2, 150, -1, true);
                                break;
                            }
                            case 13: {
                                in = 45, out = snap(roll(45, 150));
                                int const many = 2 + (m_hard > 3 && chance(0.5f));
                                for (int i = 0; i < many; ++i) {
                                    c = from + 1.5f + i * roll(3.2f, 4.2f);
                                    if (c > to - 2) return false;
                                    solid(c, 1, 45);
                                    int const id = pick({{part::PadYellow, 0.5f}, {part::PadPink, 0.3f}, {part::PadRed, 0.2f}});
                                    if (!id) return false;
                                    pad(d, x0 + c, base + 45, id);
                                }
                                break;
                            }
                            case 16: {  // through a ship portal, past gates, and through a cube portal onto the way out
                                in = 30, out = snap(roll(45, 105));
                                d.pieces.push_back({kShipPortal, cell(x0 + 2), base + in + 45});
                                float const open = std::max(75.f, 150 - 8.f * m_hard);  // between the blocks of a gate
                                float const room = high * kCell;
                                float g = snap(roll(60 + open / 2, room - 30 - open / 2));
                                float const space = m_hard < 3 ? 3.5f : m_hard < 6 ? 3 : 2.5f;
                                for (c = from + 2; c < to - 2.5f; c += space) {
                                    // The next gate is not too far up or down from the one before it
                                    float const reach = 45 + 15.f * std::min(m_hard, 6);
                                    g = snap(std::clamp(g + roll(-reach, reach), 45 + open / 2, room - 15 - open / 2));
                                    float const low = snap(g - open / 2), high_ = snap(g + open / 2);
                                    if (low > 15) {
                                        solid(c, 1, low);
                                        if (m_hard >= 3 && chance(m_tune.spikes)) thorn(c, low);
                                    }
                                    for (float top = high_ + 30; top < room + 15; top += kCell) ground(c, 1, top);
                                    if (m_hard >= 3 && chance(m_tune.spikes)) thorn(c, high_, true);
                                }
                                // A low opening onto the way out, with the cube portal in it
                                solid(to - 1, 1, out);
                                for (float top = out + 135; top < room + 15; top += kCell) ground(to - 1, 1, top), ground(to, 1, top);
                                d.pieces.push_back({kCubePortal, cell(x0 + to - 1), base + out + 45});
                                break;
                            }
                            case 14: {
                                in = out = t = 30;
                                solid(from, to - from, 30);
                                int const many = m_hard < 5 ? 2 : 3;
                                for (int i = 0; i < many; ++i) {
                                    float const at = from + 1.5f + i * (many == 2 ? 5.f : 3.5f);
                                    int const m = mover(d, 0, -90, i % 2 ? m_tune.half : m_tune.half / 2);
                                    for (int k = 0; k < 2; ++k) ground(at + k, 1, 180, m), thorn(at + k, 150, true, m);
                                }
                                break;
                            }
                            default: {
                                in = out = snap(roll(60, 90));
                                int const w = m_hard < 5 ? 2 : 1;
                                int const many = 2 + (m_hard > 2);
                                float const part = static_cast<float>(to - from) / many;
                                for (int i = 0; i < many; ++i) ground(std::round((from + i * part + (part - w) / 2) * 2) / 2, w, in - 45, mover(d, 0, 90, i % 2 ? m_tune.half : m_tune.half / 2), true);
                            }
                        }
                        in = snap(in), out = snap(std::min(out, 165.f));
                        solid(0, from, in), solid(to, wide - to, out);
                        // Where there is no floor, there are spikes.
                        for (int k = from; k < to; ++k) {
                            float const x = cell(x0 + k);
                            if (std::none_of(d.pieces.begin(), d.pieces.end(), [&](Piece const& p) { return p.mover < 0 && std::abs(p.x - x) < 24 && p.y < base + 40; })) thorn(static_cast<float>(k), 0);
                        }
                        // Closed on every side
                        for (int k = -1; k <= wide; ++k) ground(static_cast<float>(k), 1, 0), ground(static_cast<float>(k), 1, high * kCell + kCell);
                        for (int k = 1; k <= high; ++k) ground(-1, 1, k * kCell), ground(static_cast<float>(wide), 1, k * kCell);
                        d.room.x = cell(x0 + 1), d.room.y = base + in + kHalf;
                        d.room.toX = cell(x0 + to + 1), d.room.toY = base + out + kHalf;
                        d.room.warp = true;
                        d.room.midX = x0 * kCell + wide * kCell / 2, d.room.midY = base + high * kCell / 2;
                        d.box = {x0 * kCell, base, (x0 + to + 2) * kCell, roof};
                        return true;
                    }, 28);
                    if (made) ++m_used[kind], last = kind;
                    else failed[kind] += 2;
                }
                if (!made) return;
            }
            this->finish();
        }

        // Rooms of nine by five blocks on top of each other
        void Maker::tower() {
            constexpr int left = 2, wide = 9;
            float const step = 45;
            int const hole = 3;
#ifdef YFAD_TESTS
            auto const t_start = std::chrono::steady_clock::now();
#endif
            for (int n = 0; n < m_config.rooms && !m_config.stopped(); ++n) {
                bool const right = n % 2 == 0;  // where the way up is
                float const base = n * 180.f;
                auto column = [&](int c) { return static_cast<float>(left + (right ? c : wide - 1 - c)); };  // counted from the side without the hole
                auto const draw = [&](Draft& d) {
                    d.room.x = n ? m_level.rooms.back().toX : 0, d.room.y = base + kHalf;
                    d.room.name = "tower";
                    for (int r = 0; r < 6; ++r) for (int c : {left - 1, left + wide}) if (n || r > 2 || c > left) floor(d, static_cast<float>(c), 1, base + (r + 1) * kCell);
                    for (int c = 0; c < wide - hole; ++c) floor(d, column(c), 1, base + 180);
                    d.room.toX = cell(column(wide - hole - 2)), d.room.toY = base + 180 + kHalf;
                    d.box = {n ? cell(left) - 16.f : -20.f, base, cell(left + wide - 1.f) + 16, base + 290};
                    // A chain of platforms up to the hole, each one only when the one before it reaches it
                    double x = d.room.x, y = d.room.y;
                    int at = n ? hole + 1 : 0;  // the way in of this room is the hole of the one below, on this side
                    float const goal = base + 180 + kHalf;
                    struct Back { Draft d; double x, y; int at; };
                    std::vector<Back> backs;  // to go one platform back when the next one does not fit
                    int again = 0;
                    auto retreat = [&] {
                        if (backs.empty() || ++again > 12) return false;
                        auto& b = backs.back();
                        d = std::move(b.d), x = b.x, y = b.y, at = b.at;
                        backs.pop_back();
                        return true;
                    };
                    do while (goal - y > step + 1) {
                        Back const before {d, x, y, at};
                        // A lift in the game runs a few frames apart from the one here; too much for the tight jumps of the hard demons.
                        bool const lifts = m_hard < 6 && moving() && d.movers.empty() && goal - y > 120;
                        int chosen = at;
                        bool const grown = this->grow(d, x, y, [&](Draft& t, double& toX, double& toY) {
                            float const up = 15 * std::floor(roll(std::max(30.f, step - 22), step + 0.9f) / 15), under = static_cast<float>(y) - kHalf;
                            if (lifts) {
                                // It takes you to a platform that is too far without it.
                                int const c = std::clamp(at + 1 + rng().below(4), 0, wide - 3);
                                bool const lift = chance(0.5f);
                                float const far = lift ? 60.f : (right ? 1.f : -1.f) * kCell * std::min(3, wide - 2 - c);
                                int const m = mover(t, lift ? 0 : far, lift ? far : 0, m_tune.half);
                                for (int i = 0; i < 2; ++i) floor(t, column(c + i), 1, under + 30, m, true);
                                int const then = std::clamp(lift ? c + (chance(0.5f) ? 3 : -2) : c + 5, 0, wide - 1);
                                float const height = under + 30 + (lift ? 75.f : 30.f);
                                if (height + kHalf > goal - 30) return false;
                                floor(t, column(then), 1, height, -1, true);
                                toX = cell(column(then)), toY = height + kHalf, chosen = then;
                                return true;
                            }
                            int const w = 1 + rng().below(std::min(3, m_tune.width + 1)), far = 1 + rng().below(4);
                            bool const back = chance(0.4f);
                            bool const high = under + up > base + 105;  // has to leave room under the floor above, so it is at the hole
                            int const c = high ? wide - 1 - rng().below(hole) : std::clamp(back ? at - far : at + far, 0, wide - w);
                            bool const thin = m_hard < 6 && (high || chance(0.85f));  // landing on the edge of a plank goes a pixel further in the game: too much for hard demons
                            int const all = high ? 1 : w;
                            for (int i = 0; i < all; ++i) floor(t, column(c + i), 1, under + up, -1, thin);
                            int stand = c + rng().below(all);
                            if (all > 1 && chance(m_tune.spikes * 0.6f)) {
                                int const on = stand == c ? c + all - 1 : c;
                                spike(t, column(on), under + up);
                            }
                            toX = cell(column(stand)), toY = under + up + kHalf, chosen = stand;
                            return true;
                        });
                        if (grown) backs.push_back(before), at = chosen;
                        else if (!retreat()) return false;
                    } while (!this->hop(d, x, y, d.room.toX, d.room.toY) && retreat());
                    if (d.stops.empty() || std::abs(d.stops.back().y - d.room.toY) > 1) return false;
                    // Spikes on the floor, but not where somebody comes in
                    for (int c = n ? hole + 3 : 2; c < wide; ++c) if (chance(m_tune.spikes * 0.6f)) {
                        bool const taken = std::any_of(d.pieces.begin(), d.pieces.end(), [&](Piece const& p) { return std::abs(p.x - cell(column(c))) < 16 && p.y < base + 45; });
                        if (!taken) spike(d, column(c), base);
                    }
                    return true;
                };
                // A floor that does not come in one go gets other platforms twice more.
                bool made = false;
                for (int again = 0; again < 3 && !made && !m_config.stopped(); ++again) made = this->add(draw, 64);
#ifdef YFAD_TESTS
                if (std::getenv("YFAD_TIME")) std::printf("floor %d %s %.1fs  solves %lld nodes %lldk fails %lld (%lldk nodes) timed %lld full %lld\n", n, made ? "ok" : "FAILED", std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count(), g_calls.load(), g_nodes.load() / 1000, g_fails.load(), g_failNodes.load() / 1000, g_timedFails.load(), g_fullFails.load());
#endif
                // A floor that does not come: the tower ends there, unless it is still too low to be a tower.
                if (!made) {
                    if (n < 3) return;
                    break;
                }
            }
            this->finish();
        }

        // Out in the open. Who falls has to climb again.
        void Maker::onlyUp() {
            constexpr int left = 2, right = 44;
            float const step = 45;
            float at = 1, top = 0;
            int way = 1;
            struct Before { Level level; float at, top; int way; };
            std::vector<Before> before;
            int stuck = 0;
            for (int n = 0; n < m_config.rooms && !m_config.stopped(); ++n) {
                before.push_back({m_level, at, top, way});
                bool const made = this->add([&](Draft& d) {
                    float c = at;
                    int w = n ? 3 : 1, side = way, since = 0;  // platforms since it turned around
                    d.room.x = n ? m_level.rooms.back().toX : 0, d.room.y = top + kHalf;
                    d.room.name = "only up";
                    d.box = {cell(left) - 60.f, top - 10, cell(right) + 60.f, top + 700};
                    if (!n) d.box.x0 = -20;
                    double x = d.room.x, y = d.room.y;
                    struct Back { Draft d; double x, y; float c; int w, side, since; };
                    std::vector<Back> backs;
                    int again = 0;
                    for (int i = 0, all = std::min(m_tune.parts + 1, 5); i <= all; ++i) {
                        Back const before {d, x, y, c, w, side, since};
                        bool const last = i == all;
                        bool const lifts = !last && i && d.movers.size() < 2 && moving();
                        float chosen = c;
                        int wide = w, turned = side;
                        bool const grown = this->grow(d, x, y, [&](Draft& t, double& toX, double& toY) {
                            int s = side;
                            int const next = last ? 3 : 1 + rng().below(m_tune.width);
                            float const hop = std::round(roll(1.f, m_tune.gap * 0.8f) * 2) / 2, under = static_cast<float>(y) - kHalf;
                            float from = c;
                            int fromWide = w;
                            // Now and then too high to jump: there is a pad, or an orb on the way
                            int help = lifts || last || !i || !chance(0.3f) ? 0 : chance(0.5f) ? 1 : 2;
                            float up = last ? 30 : 15 * std::floor(roll(30, step + 0.9f) / 15);
                            if (lifts) {
                                // First something that moves, then a place to stand
                                bool const lift = chance(0.5f);
                                float const go = lift ? 0 : 90.f * s, rise = lift ? 120.f : 0;
                                float const to = s > 0 ? c + w + 1.5f : c - 3.5f;
                                if (to < left || to + 2 > right || to + go / kCell < left - 1 || to + 2 + go / kCell > right + 1) return false;
                                floor(t, to, 2, under + 30, mover(t, go, rise, m_tune.half), true);
                                from = to + go / kCell, fromWide = 2, up = 60 + rise;
                            }
                            float to = s > 0 ? from + fromWide + hop : from - hop - next;
                            if (to < left || to + next > right) {
                                // At the side it turns around.
                                if (lifts) return false;
                                s = -s, since = 0, to = s > 0 ? from + fromWide + hop : from - hop - next;
                            }
                            // Only what may be used
                            if (help == 1 && !allowed(part::PadYellow)) help = allowed(part::OrbYellow) ? 2 : 0;
                            if (help == 2 && !allowed(part::OrbYellow)) help = allowed(part::PadYellow) ? 1 : 0;
                            if (help) {
                                up = 15.f * (6 + rng().below(help == 1 ? 3 : 2));
                                if (help == 1) {
                                    if (w < 2) return false;
                                    pad(t, s > 0 ? c + w - 1 : c, under, part::PadYellow);
                                } else orb(t, s > 0 ? to - 1 - hop / 2 : to + next + hop / 2, under + 60 + 15 * rng().below(2), part::OrbYellow);
                            }
                            bool const thin = since < 3 || chance(0.35f);
                            floor(t, to, next, under + up, -1, thin);
                            if (!last && !thin && chance(0.3f)) floor(t, to, next, under + up - 30);
                            int stand = last ? 1 : rng().below(next);
                            if (!last && next > 1 && chance(m_tune.spikes * 0.6f)) stand = s > 0 ? 0 : next - 1, spike(t, to + (s > 0 ? next - 1 : 0), under + up);
                            toX = cell(to + stand), toY = under + up + kHalf;
                            chosen = to, wide = next, turned = s;
                            return true;
                        }, 24);
                        if (!grown) {
                            // One back, and something else there
                            if (backs.empty() || ++again > 10) return false;
                            auto& b = backs.back();
                            d = std::move(b.d), x = b.x, y = b.y, c = b.c, w = b.w, side = b.side, since = b.since;
                            backs.pop_back();
                            i -= 2;
                            continue;
                        }
                        backs.push_back(before);
                        c = chosen, w = wide, side = turned, ++since;
                    }
                    d.room.toX = cell(c + 1), d.room.toY = static_cast<float>(y);
                    d.next.at = c, d.next.top = static_cast<float>(y) - kHalf, d.next.way = side;
                    return true;
                }, 28);
                if (!made) {
                    // Nothing fits on top of the last one, so that one is made again as well.
                    if (++stuck > 12) return;
                    before.pop_back();
                    if (!before.empty()) m_level = before.back().level, at = before.back().at, top = before.back().top, way = before.back().way, before.pop_back();
                    n = static_cast<int>(before.size()) - 1;
                    continue;
                }
                at = m_next.at, top = m_next.top, way = m_next.way;
            }
            this->finish();
        }

        /// Everything together: does every room still work with the ones around it?
        void Maker::finish() {
            if (m_config.stopped() || m_level.rooms.empty()) return;
            int const often = !m_config.checkpoints ? 0 : m_hard < 6 ? 1 : 2;
            bool const warp = m_config.kind == Kind::Rooms;
            int const all = static_cast<int>(m_level.rooms.size()), many = std::min(m_config.howMany, all - 1);
            for (int i = 0; i < all; ++i) m_level.rooms[i].checkpoint = warp ? m_config.checkpoints : often && i && i % often == 0;
            if (many >= 0) {
                for (auto& r : m_level.rooms) r.checkpoint = false;
                for (int k = 1; k <= many; ++k) m_level.rooms[k * all / (many + 1)].checkpoint = true;
            }
            auto const& end = m_level.rooms.back();
            m_level.endX = end.toX, m_level.endY = end.toY;
            if (warp) m_level.endX += kCell;
            else if (m_config.kind != Kind::OnlyUp && m_config.kind != Kind::Tower) {
                // Some room to walk out of it
                for (int i = 2; i < 7; ++i) m_level.pieces.push_back({part::Block, end.toX + i * kCell, end.toY - 30});
                m_level.endX += 120;
            }
            for (auto const& p : m_level.pieces) m_level.top = std::max(m_level.top, p.y + 15);
            Walker const walker(m_level.pieces, m_level.movers);
            m_level.verified = true;
            for (auto const& room : m_level.rooms) {
                auto const s = play(walker, room);
                if (s.dead || s.ship || !s.ground || std::abs(s.y - room.toY) > 1 || std::abs(s.x - room.toX) > 26) m_level.verified = false, m_level.broken = room.name;
            }
        }
    }

    Level build(Config const& config) {
        for (uint64_t again = 0; again < 8; ++again) {
            auto copy = config;
            copy.seed += again * 7919;
            auto level = config.kind == Kind::ShipBoss ? shipFight(copy) : Maker(copy).make();
            if (level.verified || config.stopped() || again == 7) return level;
        }
        return {};
    }
}
