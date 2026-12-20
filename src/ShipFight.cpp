// The fight against a boss in a ship: he hangs in the middle of the screen, and everything he does has to be survived.
// Every attack starts when the crystal before it is touched, so it can be planned and tried out step by step.
#include "Platformer.hpp"
#include "Core.hpp"
#include <atomic>
#include <thread>
#include <unordered_set>

namespace yfad::platformer {
    namespace {
        constexpr float kTau = 6.2831853f;
        constexpr int kReachStep = 30;  // half of a crystal and half of a ship

        bool touches(Walker::State const& s, Attack const& a) { return std::abs(s.x - a.x) < kReachStep - 1 && std::abs(s.y - a.y) < kReachStep - 1; }

        class Fight {
        public:
            explicit Fight(Config const& config) : m_config(config), m_rng(config.seed * 0x9E3779B97F4A7C15ull + 77), m_hard(static_cast<int>(config.difficulty)) {}
            Level make();
        private:
            Config const& m_config;
            Rng m_rng;
            int m_hard;
            Level m_level;

            Attack draw(int kind, float q, Rng& rng, float fromX, float fromY) const;
            /// Looks for a way through an attack, from the moment its crystal is touched until the next one is
            bool survive(Walker const& walker, Attack const& attack, Attack const* next, Walker::State const& from, double margin, int grain, uint64_t seed, Room* room, Walker::State* end) const;
            /// How much of the floor and the ceiling nobody ever has to leave
            float lazy(Attack const& attack) const;
        };

        Attack Fight::draw(int kind, float q, Rng& rng, float fromX, float fromY) const {
            static constexpr std::array names {"eye lasers", "eye shots", "hand lasers", "crystal star", "hand spiral", "crystal rain", "fists", "rage"};
            Attack a;
            a.name = names[kind];
            a.length = static_cast<int>(240 * (5.5f + 3 * q));
            int const last = a.length - 60;
            auto beam = [&](float x, float y, float angle, int from, int to, int warn, float spin, int source, float length = 400) {
                Hazard h;
                h.type = Hazard::Beam, h.x = x, h.y = y, h.angle = angle, h.spin = spin, h.from = from, h.to = std::min(to, a.length - 20), h.warn = warn, h.source = source, h.size = length;
                a.hazards.push_back(h);
            };
            auto shot = [&](float x, float y, float angle, float speed, int from, int source) {
                Hazard h;
                h.x = x, h.y = y, h.vx = std::cos(angle) * speed, h.vy = std::sin(angle) * speed, h.angle = angle, h.from = from, h.source = source;
                // Until it is off the screen
                float const reach = std::max(std::abs(x - kFightX), 0.f) > 300 || y > 300 || y < 0 ? 380.f : std::min(350 / std::max(0.01f, std::abs(std::cos(angle))), 205 / std::max(0.01f, std::abs(std::sin(angle))));
                h.to = from + static_cast<int>(reach / speed * 240);
                a.hazards.push_back(h);
            };
            float const turn = rng.chance(0.5f) ? 1.f : -1.f, start = std::atan2(fromY - kFightY, fromX - kFightX);
            float const ex = m_config.eyeX, ey = m_config.eyeY;
            /// Lasers out of his eyes that go around, like the hands of a clock
            auto clock = [&](int from, int to, int arms, float speed, float way) {
                // Never right on top of who just touched the crystal
                float const angle = start + kTau / (arms * 2) + rng.range(-0.2f, 0.2f);
                for (int i = 0; i < arms; ++i) {
                    float const side = i % 2 ? -1.f : 1.f;
                    beam(kFightX + side * ex, kFightY + ey, angle + i * kTau / arms, from, to, from < 300 ? from - 20 : 110, way * speed, side < 0 ? 1 : 2);
                }
            };
            int const first = 260 - static_cast<int>(70 * q);  // everybody gets some time to see what is coming
            switch (kind) {
                case 0: {
                    int const arms = q < 0.3f ? 2 : q < 0.75f ? 3 : 4;
                    float const speed = 0.5f + 0.75f * q;
                    if (q < 0.35f) clock(first, last, arms, speed, turn);
                    else {
                        // Half of the time the other way around
                        int const middle = (first + last) / 2;
                        clock(first, middle - 70, arms, speed, turn), clock(middle + 70, last, arms, speed, -turn);
                    }
                    break;
                }
                case 1: {
                    int const every = 190 - static_cast<int>(70 * q), many = q < 0.4f ? 2 : q < 0.8f ? 4 : 6;
                    float angle = start;
                    for (int t = first; t < last - 50; t += every, angle += rng.range(0.5f, 1.3f) * turn)
                        for (int i = 0; i < many; ++i) beam(kFightX + (i % 2 ? -ex : ex), kFightY + ey, angle + i * kTau / many, t, t + 55, std::min(every - 10, 150), 0, i % 2 ? 1 : 2);
                    break;
                }
                case 2: {
                    int const every = 200 - static_cast<int>(70 * q);
                    for (int t = first, i = 0; t < last - 50; t += every, ++i) for (int hand = 0; hand < (q < 0.25f ? 1 : 2); ++hand) {
                        int const side = hand ^ (i % 2), warn = std::min(every - 10, 160);
                        if (rng.chance(0.6f)) beam(kFightX + (side ? 1 : -1) * rng.range(35, 255), 296, -kTau / 4, t, t + 60, warn, 0, 3 + side, 310);
                        else beam(side ? kFightX + 272 : kFightX - 272, rng.range(25, 275), side ? kTau / 2 : 0, t, t + 60, warn, 0, 3 + side, 560);
                    }
                    break;
                }
                case 3: {
                    int const many = 6 + static_cast<int>(8 * q), every = 230 - static_cast<int>(110 * q);
                    float angle = start + kTau / many / 2;
                    for (int t = first; t < last - 100; t += every, angle += kTau / many * rng.range(0.35f, 0.65f)) for (int i = 0; i < many; ++i) shot(kFightX, kFightY, angle + i * kTau / many, 120 + 60 * q, t, 0);
                    break;
                }
                case 4: {
                    int const every = 46 - static_cast<int>(26 * q);
                    float angle = start + 1;
                    for (int t = first, i = 0; t < last - 100; t += every, ++i, angle += 0.42f * turn) shot(kFightX + (i % 2 ? 62 : -62), kFightY - 14, i % 2 ? angle : angle + kTau / 2, 115 + 60 * q, t, 3 + i % 2);
                    break;
                }
                case 5: {
                    int const every = 48 - static_cast<int>(28 * q);
                    float x = fromX;
                    for (int t = first - 60, i = 0; t < last - 140; t += every, ++i) {
                        x = kFightX - 270 + std::fmod(x - kFightX + 270 + rng.range(90, 400), 540.f);
                        bool const up = q > 0.45f && i % 3 == 2;
                        shot(x, up ? -30.f : 340.f, up ? kTau / 4 : -kTau / 4, 150 + 90 * q, t, 0);
                    }
                    break;
                }
                case 6: {
                    int const every = 230 - static_cast<int>(100 * q);
                    for (int t = first, i = 0; t < last - 150; t += every, ++i) for (int hand = 0; hand < (q > 0.6f ? 2 : 1); ++hand) {
                        bool const right = (i + hand) % 2;
                        Hazard h;
                        h.type = Hazard::Fist, h.x = right ? kFightX + 330 : kFightX - 330, h.y = hand ? rng.range(25, 120) : q > 0.6f ? rng.range(180, 275) : rng.range(25, 275);
                        h.vx = (right ? -1 : 1) * (230 + 170 * q), h.from = t, h.to = t + static_cast<int>(660 / std::abs(h.vx) * 240), h.warn = 150, h.source = 3 + right;
                        a.hazards.push_back(h);
                    }
                    break;
                }
                default: {
                    clock(first, last, q < 0.6f ? 2 : 3, 0.4f + 0.35f * q, turn);
                    int const every = 70 - static_cast<int>(36 * q);
                    for (int t = first + 60, i = 0; t < last - 120; t += every, ++i) shot(kFightX + (i % 2 ? 62 : -62), kFightY - 14, rng.range(0, kTau), 120 + 40 * q, t, 3 + i % 2);
                }
            }
            return a;
        }

        bool Fight::survive(Walker const& walker, Attack const& attack, Attack const* next, Walker::State const& from, double margin, int grain, uint64_t seed, Room* room, Walker::State* end) const {
            struct Node { Walker::State s; int parent; int8_t way; bool down; };
            std::vector<Node> nodes {{from, -1, 0, false}};
            std::vector<int> layer {0}, following;
            Rng rng(seed);
            // Later on it has to go to the next crystal, or to where the boss was.
            double const goalX = next ? next->x : kFightX, goalY = next ? next->y : kFightY;
            constexpr int kWide = 170;
            std::vector<std::vector<Hazard::Now>> now(grain + 1);
            std::unordered_set<uint64_t> seen;
            std::vector<std::pair<double, int>> order;
            Attack const goal {"", static_cast<float>(goalX), static_cast<float>(goalY)};
            for (int t = 0; t < attack.length + 240 * 5; t += grain) {
                if (m_config.stopped()) return false;
                // What can be there in this time
                for (int i = 1; i <= grain; ++i) {
                    now[i].clear();
                    for (auto const& h : attack.hazards) if (t + i >= h.from && t + i < h.to) now[i].push_back(h.at(t + i));
                }
                seen.clear(), following.clear();
                for (int at : layer) for (int option = 0; option < 6; ++option) {
                    Node n {nodes[at].s, at, static_cast<int8_t>(option % 3 - 1), option >= 3};
                    int done = 0;
                    for (int i = 1; i <= grain && !n.s.dead; ++i) {
                        walker.step(n.s, n.way, n.down, {margin, 1});
                        for (auto const& h : now[i]) if (h.hits(n.s.x, n.s.y, margin)) { n.s.dead = true; break; }
                        if (!n.s.dead && t + i > attack.length && touches(n.s, goal)) { done = i; break; }
                    }
                    if (n.s.dead) continue;
                    if (done) {
                        if (end) *end = n.s;
                        if (!room) return true;
                        nodes.push_back(n);
                        std::vector<int> way;
                        for (int i = static_cast<int>(nodes.size()) - 1; nodes[i].parent >= 0; i = nodes[i].parent) way.push_back(i);
                        std::reverse(way.begin(), way.end());
                        room->inputs.clear();
                        for (size_t i = 0; i < way.size(); ++i) {
                            auto const& w = nodes[way[i]];
                            if (room->inputs.empty() || room->inputs.back().way != w.way || room->inputs.back().down != w.down) room->inputs.push_back({static_cast<int>(i) * grain, w.way, w.down});
                        }
                        room->steps = t + done;
                        return true;
                    }
                    auto part = [](double v, double size) { return static_cast<uint64_t>(static_cast<int64_t>(std::floor(v / size)) & 0xffff); };
                    if (!seen.insert(part(n.s.x, 14) | part(n.s.y, 14) << 16 | part(n.s.vx, 1.8) << 32 | part(n.s.vy, 1.2) << 48).second) continue;
                    nodes.push_back(n), following.push_back(static_cast<int>(nodes.size()) - 1);
                }
                if (following.empty()) return false;
                if (static_cast<int>(following.size()) > kWide) {
                    order.clear();
                    double const home = std::clamp((t - attack.length + 200) / 200.0, 0.0, 1.0);
                    for (int i : following) order.push_back({rng.range(0, 1) * (1 - home * 0.7) + home * std::hypot(nodes[i].s.x - goalX, nodes[i].s.y - goalY) / 150, i});
                    std::nth_element(order.begin(), order.begin() + kWide, order.end());
                    following.clear();
                    for (int i = 0; i < kWide; ++i) following.push_back(order[i].second);
                    std::sort(following.begin(), following.end());
                }
                layer = following;
            }
            return false;
        }

        float Fight::lazy(Attack const& attack) const {
            std::vector<std::pair<double, double>> spots;
            for (double y : {15.0, 150.0, 285.0}) for (double x = -10; x <= 520; x += 30) if (y != 150 || std::abs(x - kFightX) >= 70) spots.push_back({x, y});
            size_t const all = spots.size();
            for (int t = 0; t < attack.length; t += 3) for (auto const& h : attack.hazards) if (t >= h.from && t < h.to) {
                auto const now = h.at(t);
                std::erase_if(spots, [&](auto const& p) { return now.hits(p.first, p.second, 0); });
            }
            return static_cast<float>(spots.size()) / all;
        }

        Level Fight::make() {
            // The edges of the screen
            for (int i = 0; i < 10; ++i) for (float x : {kFightX - 300, kFightX + 300}) m_level.pieces.push_back({part::Block, x, 15.f + i * 30});
            for (int i = 0; i < 4; ++i) for (int k = 0; k < 4; ++k) {
                Piece p {part::Spike, kFightX - 39 + i * 26, kFightY - 36 + k * 24};
                p.hidden = true, p.set = kBody;
                m_level.pieces.push_back(p);
            }
            m_level.top = 300;
            int const rounds = m_config.rooms, grain = m_hard >= 7 ? 12 : m_hard >= 4 ? 16 : 20;
            double const margin = 9 - m_hard * 0.65;
            Room alive, gone;
            alive.ship = gone.ship = true, alive.set = 0;
            Walker const walker(m_level.during(alive), {}, true);

            std::vector<int> bag;
            int before = -1;
            std::vector<Attack>& fight = m_level.fight;
            // Where the crystals are: every time on another side of him
            std::vector<std::pair<float, float>> places;
            float angle = kTau / 2;
            for (int i = 0; i < rounds; ++i) {
                places.push_back({kFightX + 205 * std::cos(angle), kFightY + 95 * std::sin(angle)});
                angle += m_rng.range(1.7f, 3.2f);
            }
            Walker::State state;
            for (int i = 0; i < rounds && !m_config.stopped(); ++i) {
                float const q = m_hard / 9.f + (rounds > 1 ? static_cast<float>(i) / (rounds - 1) : 0) * 0.25f;
                bool good = false;
                for (int again = 0; again < 60 && !good && !m_config.stopped(); ++again) {
                    if (bag.empty()) {
                        for (int k = 0; k < 7; ++k) bag.push_back(k);
                        for (int k = 6; k > 0; --k) std::swap(bag[k], bag[m_rng.below(k + 1)]);
                        if (bag.back() == before) std::swap(bag.back(), bag.front());
                    }
                    int const kind = i + 1 == rounds && again < 30 ? 7 : bag.back();
                    if (kind < 7 && again % 8 == 7) { bag.pop_back(); continue; }
                    // A bit less when it does not work out
                    auto attack = this->draw(kind, std::max(0.f, q - again * 0.012f), m_rng, places[i].first, places[i].second);
                    attack.x = places[i].first, attack.y = places[i].second;
                    Attack next;
                    if (i + 1 < rounds) next.x = places[i + 1].first, next.y = places[i + 1].second;
                    // Nobody may get through by doing nothing.
                    if (this->lazy(attack) > (m_hard < 3 ? 0.75f : m_hard < 6 ? 0.35f : 0.15f) + again * 0.01f) continue;
                    if (i == 0) {
                        // First to the crystal of the first attack
                        Room room;
                        Attack const nothing;
                        room.name = "ship start", room.ship = true, room.set = 0, room.y = 15;
                        state = {};
                        if (!this->survive(walker, nothing, &attack, state, margin, grain, 1, &room, &state)) continue;
                        room.toX = attack.x, room.toY = attack.y;
                        m_level.rooms = {room};
                    }
                    Room room;
                    room.name = attack.name, room.ship = true, room.set = 0, room.checkpoint = m_config.checkpoints;
                    room.x = attack.x, room.y = attack.y;
                    Walker::State end = state, rest;
                    uint64_t const seed = m_rng.next();
                    if (i + 1 == rounds) next.x = kFightX + 120, next.y = kFightY;  // beside him, until he is gone
                    if (!this->survive(walker, attack, &next, state, margin, grain, seed, &room, &end)) continue;
                    // And from a standstill, for who comes back at the checkpoint
                    rest.x = attack.x, rest.y = attack.y, rest.ground = false;
                    if (!this->survive(walker, attack, &next, rest, margin, grain, seed + 1, nullptr, nullptr)) continue;
                    room.toX = next.x, room.toY = next.y;
                    m_level.rooms.push_back(room), fight.push_back(attack);
                    if (kind < 7) before = kind, bag.pop_back();
                    state = end, good = true;
                }
                if (!good) return std::move(m_level);
            }
            // He is gone: the way out is where he was.
            Room last;
            last.name = "ship exit", last.ship = true, last.x = m_level.rooms.back().toX, last.y = m_level.rooms.back().toY, last.toX = kFightX, last.toY = kFightY;
            Attack nothing;
            nothing.length = 300;  // he needs some time to fall
            if (!this->survive(walker, nothing, nullptr, state, 0, grain, 1, nullptr, nullptr)) {
                Walker const free(m_level.during(gone), {}, true);
                if (!this->survive(free, nothing, nullptr, state, margin, grain, 1, &last, nullptr)) return std::move(m_level);
            }
            m_level.rooms.push_back(last);
            m_level.endX = kFightX, m_level.endY = kFightY;
            m_level.verified = true;
            return std::move(m_level);
        }
    }

    Hazard::Now Hazard::at(int time) const {
        double const t = (time - from) / 240.0;
        Now n;
        n.beam = type == Beam;
        if (!n.beam) {
            n.x = x + vx * t, n.y = y + vy * t, n.half = 15 + (type == Fist ? 19 : 9);
            return n;
        }
        double const a = angle + spin * t;
        n.x = x, n.y = y, n.c = std::cos(a), n.s = std::sin(a), n.half = 15 * (std::abs(n.c) + std::abs(n.s)), n.size = size;
        return n;
    }

    bool Hazard::Now::hits(double px, double py, double margin) const {
        double const dx = px - x, dy = py - y;
        if (!beam) return std::abs(dx) < half + margin && std::abs(dy) < half + margin;
        double const along = dx * c + dy * s;
        return along > -half && along < size + half && std::abs(dy * c - dx * s) < half + 6.5 + margin;
    }

    Level shipFight(Config const& config) { return Fight(config).make(); }
}
