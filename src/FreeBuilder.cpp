#include "LevelBuilder.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <set>

// Builds levels with every orb, pad, portal and slope. The route is played in the simulator first and the
// obstacles are built around it. Every part draws its own way of playing and looks, and nothing is repeated.
namespace yfad {
namespace {
    using Objects = std::vector<BuildObject>;

    struct Tuning {
        float slip;     // seconds every click may be too early or too late
        int unit;       // clicks fall on every so many quarters of a beat
        float tail;     // most beats of rest at the end of a phrase
        int levels;     // highest platform, in blocks
        float orbs;     // chance of one more
        float special;  // chance of pads, portals and ramps
        int spikes;     // most spikes next to each other
        float hug;      // room between the path and the obstacles
        float ship;     // free space above and below the path
        int waveRoom;
        std::array<int, 5> speeds;  // chances: 1x, 2x, 3x, 4x, slow
    };
    constexpr std::array<Tuning, kDifficultyCount> kTuning {{
        {0.075f, 4, 4.5f, 2, 0.10f, 0.22f, 1, 40, 78, 2, {4, 0, 0, 0, 1}},
        {0.055f, 4, 3.0f, 3, 0.20f, 0.26f, 2, 30, 68, 2, {3, 1, 0, 0, 1}},
        {0.045f, 2, 2.8f, 4, 0.30f, 0.30f, 2, 24, 59, 2, {3, 2, 0, 0, 1}},
        {0.036f, 2, 2.5f, 5, 0.38f, 0.34f, 3, 18, 52, 2, {2, 3, 1, 0, 1}},
        {0.030f, 2, 2.5f, 5, 0.46f, 0.36f, 3, 14, 46, 2, {2, 3, 2, 0, 1}},
        {0.025f, 2, 2.2f, 6, 0.55f, 0.38f, 3, 11, 37, 1, {1, 3, 3, 0, 0}},
        {0.021f, 1, 1.8f, 6, 0.66f, 0.40f, 4, 8, 32, 1, {1, 3, 3, 1, 0}},
        {0.017f, 1, 1.4f, 6, 0.76f, 0.42f, 4, 6, 27, 1, {0, 2, 3, 2, 0}},
        {0.013f, 1, 1.0f, 6, 0.88f, 0.44f, 5, 4, 23, 1, {2, 2, 4, 2, 1}},
        {0.009f, 1, 0.7f, 6, 1.00f, 0.46f, 5, 2, 20, 1, {3, 2, 4, 2, 2}},
    }};

    /// From Hard: how many steps (240 in a second) a click may take at most, and how much of the wave tunnel is filled up
    constexpr std::array<int, kDifficultyCount> kWindow {0, 0, 50, 44, 36, 29, 22, 16, 11, 5};
    constexpr std::array<float, kDifficultyCount> kSqueeze {0, 0, 0, 0, 0, 0, 0, 0, 0, 2};

    /// What real Extreme Demons do, measured in 34 of them (tools/measure-levels.md): another form every two
    /// seconds, mostly the cube, ship and wave, and every speed. Seconds of the shortest part, and turns per form.
    constexpr std::array<float, kDifficultyCount> kShortest {6, 6, 6, 6, 6, 6, 6, 5, 4, 3};
    constexpr std::array<int, kModeCount> kTurns {3, 3, 2, 2, 3, 1, 1, 1};

    /// How one part plays and looks
    struct Style {
        float plain = 0, orbs = 0, pads = 0, portals = 0, ramps = 0;
        int look = 0;        // of platforms: 0 massive, 1 floating blocks, 2 floating slabs
        int spike = part::Spike;
        int depth = 1, levels = 3;
        bool corridor = false, roof = false, smooth = false, tunnel = false, tips = false;
        int width = 3, every = 4;
    };

    /// The speed that goes with the tempo: the faster the song the faster the player, and once more so in its loud parts.
    int tempoSpeed(BeatMap const& beat, int bar, std::array<int, 5> const& chances, float extra) {
        constexpr std::array order {4, 0, 1, 2, 3};  // slow, 1x, 2x, 3x, 4x
        double bpm = beat.bpm();
        while (bpm < 85) bpm *= 2;
        float want = 1 + static_cast<float>((std::min(bpm, 200.) - 112) / 24);
        if (auto const& e = beat.energy; !e.empty()) {
            float mean = 0, now = 0;
            int n = 0;
            for (float v : e) mean += v / static_cast<float>(e.size());
            for (int i = std::max(0, bar); i < std::min<int>(bar + 4, static_cast<int>(e.size())); ++i) now += e[i], ++n;
            if (n) want += std::clamp((now / static_cast<float>(n) / std::max(0.01f, mean) - 1) * 3, -1.4f, 1.2f);
        }
        want += extra;
        int best = 0;
        float least = 1e9f;
        for (int i = 0; i < 5; ++i) {
            if (!chances[order[i]]) continue;
            if (float const off = std::abs(want - static_cast<float>(i)); off < least) least = off, best = order[i];
        }
        return best;
    }

    Simulator::State startOf(BuildConfig const& config) {
        Simulator::State s;
        s.mode = config.startMode;
        if (!config.modes[static_cast<size_t>(s.mode)]) {
            for (int i = kModeCount; i-- > 0;) if (config.modes[i]) s.mode = static_cast<Mode>(i);
        }
        s.speed = config.startSpeed;
        s.mini = config.startMini;
        s.y = halfOf(s.mode, s.mini);
        return s;
    }

    class Builder {
    public:
        explicit Builder(BuildConfig const& config) : m_config(config), m_tune(kTuning[static_cast<size_t>(config.difficulty)]), m_rng(config.seed) {
            m_hard = static_cast<int>(config.difficulty);
        }

        BuildResult run() {
            m_state = firstState();
            Mode mode = m_state.mode;
            int total = std::clamp(m_config.seconds, 10, 300) * 240, bar = 0;
            while (barStep(bar) < 300) ++bar;
            double barSteps = m_config.beat.period * 4 * 240;
            int last = bar + std::max(3, static_cast<int>((total - barStep(bar)) / barSteps));
            // The first part starts the way the level starts.
            advance({}, static_cast<int>(xAt(barStep(bar) - 40) / kCell));
            // Rest before the portals, in beats
            float const space = std::clamp((m_hard < 5 ? 4.f : m_hard < 8 ? 2.f : m_hard < 9 ? 1.5f : 1.f) * m_config.space, 0.f, 12.f);
            int const restBars = static_cast<int>(std::ceil(space / 4));
            int const restEarly = beats(restBars * 4 - space);
            auto shortestPart = [&] {
                return std::max(m_hard < 8 ? 3 : 2, static_cast<int>(std::lround(kShortest[m_hard] * 240 / barSteps))) + std::max(0, restBars - 1);
            };
            m_first = m_steps;
            m_play.one = firstState();
            m_total = std::max(1, barStep(last) - m_steps);
            // How it was before the last parts. When nothing fits behind a part, that part is made again as well.
            struct Moment { Builder builder; Mode mode; int bar; };
            std::vector<Moment> history;
            int returns = 0;
            while (true) {
                int const shortest = shortestPart();
                int length = shortest + m_rng.below(shortest);
                // A new part starts where the music changes.
                if (auto const& change = m_config.beat.change; !change.empty()) {
                    float most = 0;
                    for (int n = shortest; n < shortest * 2; ++n) {
                        if (bar + n >= static_cast<int>(change.size())) break;
                        float const value = change[bar + n] + ((bar + n) % 4 ? 0.f : 0.12f) + (n == length ? 0.08f : 0.f);
                        if (value > most) most = value, length = n;
                    }
                }
                if (last - bar - length < shortest) length = last - bar;
                bool final = bar + length >= last;
                bool again = false;
                auto const start = *this;
                Mode const old = mode;
                // Every part is played right away by one or two players. When somebody crashes, only this part is made again.
                for (int attempt = 0;; ++attempt) {
                    auto before = *this;
                    if (m_config.rising) {
                        // From three difficulties lower to the chosen one, which takes the last third
                        int const goal = static_cast<int>(m_config.difficulty), start = std::max(0, goal - 3);
                        float const way = std::min(1.f, (m_steps - m_first) / (0.65f * m_total));
                        m_hard = start + static_cast<int>(way * static_cast<float>(goal - start) + 0.01f);
                        m_tune = kTuning[m_hard];
                    }
                    Mode const next = m_result.sections ? gate(mode, bar) : mode;
                    // Who flies goes on until the next portal, the others take at most a beat of rest before it.
                    bool const flies = next == Mode::Ship || next == Mode::Ufo || next == Mode::Swing || next == Mode::Wave;
                    m_air = m_config.smooth && !final && !m_state.dual && flies;
                    int rests = restBars, early = restEarly;
                    if (m_air) rests = 0, early = -50;
                    else if (m_config.smooth && !m_state.dual) rests = std::min(restBars, 1), early = beats(4 * rests - std::min(space, 1.f) * (m_hard >= 8 ? 0.3f : 1.f));
                    // In a short part nobody who walks gets to enough clicks.
                    if (m_hard == 9 && !flies && !final && last - bar - length > shortest) ++length;
                    section(next, bar, bar + length - (final ? 0 : rests), final ? 0 : early);
                    if ((!m_state.dead && playOn()) || attempt >= 14 || m_config.stopped()) {
                        mode = next;
                        break;
                    }
                    *this = std::move(before);
                    m_rng = Rng(m_rng.fork(attempt + 77).next());
                    m_noDual = attempt >= 4;
                    if (attempt >= 7 && !history.empty() && returns < 12) {
                        again = true;
                        break;
                    }
                }
                m_noDual = false;
                if (again) {
                    auto last = std::move(history.back());
                    history.pop_back();
                    *this = std::move(last.builder);
                    m_rng = Rng(m_rng.fork(501 + ++returns).next());
                    mode = last.mode;
                    bar = last.bar;
                    continue;
                }
                history.push_back({start, old, bar});
                if (history.size() > 3) history.erase(history.begin());
                ++m_result.sections;
                bar += length;
                if (final || m_config.stopped()) break;
            }
            rest(12);
            m_result.endX = m_cursor * kCell;
            m_result.seconds = m_steps / 240.f;
            m_result.window /= std::max(1, m_result.clicks);
            verify();
            return std::move(m_result);
        }

    private:
        struct Click { float x, hold; };

        BuildConfig m_config;
        Tuning m_tune;
        Rng m_rng;
        int m_hard = 0;
        BuildResult m_result;
        Simulator::State m_state;
        int m_steps = 0;   // physics steps since the start
        int m_cursor = 0;  // in blocks; everything before it is finished
        Style m_style;
        std::map<int, int> m_used;  // how often every orb, pad and portal was used
        std::vector<Mode> m_bag;    // ways of playing that still have their turn
        bool m_mirrored = false;
        std::set<int> m_banned;     // times at which this part of the ship gets no orb
        bool m_noOrbs = false;
        bool m_noDual = false;
        bool m_air = false;         // this part ends in the air, right before the next portal
        struct Play { Simulator::State one, two; bool both = false; size_t next = 0; } m_play;  // how far the level was checked
        int m_first = 0, m_total = 1;  // steps of the whole level

        Simulator::State firstState() const { return startOf(m_config); }

        // ---------------------------------------------------------------- time
        int tickStep(int quarters) const { return static_cast<int>(std::lround(m_config.beat.at(quarters) * 240)); }
        int barStep(int bar) const { return tickStep(bar * 16); }
        int nextTick(int step, int unit) const {
            int n = static_cast<int>(std::floor((step / 240.0 - m_config.beat.offset) / (m_config.beat.period / 4 * unit))) * unit;
            while (tickStep(n - unit) >= step) n -= unit;
            while (tickStep(n) < step) n += unit;
            return n;
        }
        /// The same for a click: a little later when there is something to hear at that moment and nothing at the first one.
        int hitTick(int step, int unit) const {
            auto const& beat = m_config.beat;
            int const first = nextTick(step, unit), fine = std::max(1, unit / 2);
            if (beat.hits.empty()) return first;
            int best = first;
            float most = -1;
            for (int n = nextTick(step, fine); n <= first + unit; n += fine) {
                float const late = static_cast<float>(n - first) / static_cast<float>(unit);
                float const value = beat.hit(n) - (late > 0 ? 0.45f * late : 0.f) - (n % unit ? 0.2f : 0.f);
                if (value > most) most = value, best = n;
            }
            return best;
        }
        int beats(float count) const { return static_cast<int>(count * m_config.beat.period * 240); }
        double dx() const { return Simulator::stepX(m_state.speed); }
        double xAt(int step) const { return m_state.x + (step - m_steps) * dx(); }

        // ---------------------------------------------------------------- objects
        static void put(Objects& out, int id, int column, float y, bool flipY = false, bool flipX = false) {
            out.push_back({id, (column + 0.5f) * kCell, y, flipY, flipX});
        }

        /// With two players the level is the same from above and from below.
        Objects doubled(Objects objects) const {
            if (!m_state.dual) return objects;
            float top = ceilingOf(m_state.mode, true);
            for (size_t i = 0, n = objects.size(); i < n; ++i) {
                // A spike on the ground gets a block to hang on at the other side.
                int const id = objects[i].id;
                if ((id == part::Spike || id == part::Pit || id == part::SmallSpike || id == part::MiniSpike) && !objects[i].flipY && objects[i].y < 15.5f) {
                    float const x = objects[i].x;
                    objects.push_back({part::Block, x, top + kCell / 2});
                }
                auto o = objects[i];
                o.y = top - o.y;
                if (o.id != part::Block) o.flipY = !o.flipY;
                // The other player has the other gravity.
                if (o.id == part::GravityDown) o.id = part::GravityUp;
                else if (o.id == part::GravityUp) o.id = part::GravityDown;
                o.rot = o.id == part::OrbSpider ? 180 - o.rot : -o.rot;
                if (std::abs(o.y - objects[i].y) > 1 || o.id != part::Block) objects.push_back(o);
            }
            return objects;
        }
        Simulator world(Objects const& extra) const {
            Objects all = doubled(extra);
            for (size_t i = m_result.objects.size(); i-- > 0;) {
                auto const& o = m_result.objects[i];
                if (o.x > m_cursor * kCell - 150) all.push_back(o);
                else if (o.x < m_cursor * kCell - 3000) break;
            }
            return Simulator(all);
        }
        void commit(Objects const& objects) {
            std::set<std::tuple<int, int, int>> places;
            for (auto const& o : doubled(objects)) {
                if (o.y < 0) continue;  // below the ground
                if (!places.emplace(o.id, static_cast<int>(std::lround(o.x)), static_cast<int>(std::lround(o.y))).second) continue;
                m_result.objects.push_back(o);
                if (o.id != part::Block) ++m_used[o.id];
            }
        }
        /// Objects that were used less are more interesting.
        float fresh(int id) const {
            auto it = m_used.find(id);
            return 1.f / (1 + (it == m_used.end() ? 0 : it->second));
        }
        /// Is this switched on? Nothing (0) never is.
        bool on(int id, Mode mode) const {
            if (id == part::SlopeWide) id = part::Slope;
            // With two players both touch it, and each turns the gravity of the other back.
            if (m_state.dual && (id == part::GravityFlip || id == part::OrbBlue || id == part::OrbGreen || id == part::OrbDashFlip || id == part::PadBlue || (id == part::OrbDash && mode == Mode::Swing))) return false;
            // The spider ones do not work out for the second player.
            if (m_state.dual && (id == part::OrbSpider || id == part::PadSpider)) return false;
            return id && !m_config.off.contains(id) && !m_config.offIn[static_cast<size_t>(mode)].contains(id);
        }
        bool on(int id) const { return on(id, m_state.mode); }
        /// A portal that turns the gravity, or 0
        int turner(Rng& rng, bool flipped) const {
            if (m_state.dual) return 0;  // each player turns the other one back
            int plain = flipped ? part::GravityDown : part::GravityUp;
            if (!on(plain) && !on(part::GravityFlip)) return 0;
            return on(part::GravityFlip) && (!on(plain) || rng.chance(0.4f)) ? part::GravityFlip : plain;
        }
        template <size_t N>
        int choose(Rng& rng, std::array<int, N> const& ids) const {
            float total = 0;
            for (int id : ids) total += on(id) ? fresh(id) : 0;
            float pick = rng.unit() * total;
            for (int id : ids) if (on(id) && (pick -= fresh(id)) <= 0) return id;
            for (int id : ids) if (on(id)) return id;
            return 0;
        }

        static bool held(std::vector<Click> const& clicks, double x) {
            for (size_t i = clicks.size(); i-- > 0;) if (x >= clicks[i].x - 0.01) return x < clicks[i].x + clicks[i].hold - 0.01;
            return false;
        }
        bool advance(Objects const& extra, int toColumn, std::vector<Click> const& clicks = {}) {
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
            if (!s.ground && s.mode != Mode::Wave) return false;
            m_state = s;
            m_steps += steps;
            m_cursor = std::max(m_cursor, toColumn);
            m_result.solution.insert(m_result.solution.end(), inputs.begin(), inputs.end());
            return true;
        }
        void rest(int columns) { if (columns > 0) advance({}, m_cursor + columns); }

        // ---------------------------------------------------------------- parts
        Style drawStyle() {
            Style s;
            auto& r = m_rng;
            s.orbs = m_tune.orbs * r.range(0.4f, 1.3f);
            s.pads = m_tune.special * r.range(0.2f, 1);
            s.portals = m_tune.special * r.range(0.1f, 0.9f);
            s.ramps = m_tune.special * r.range(0.2f, 1);
            s.plain = r.range(0.1f, 0.6f);
            s.levels = 1 + r.below(m_tune.levels);
            s.depth = 1 + r.below(3);
            s.look = r.below(3);
            constexpr std::array spikes {part::Spike, part::Spike, part::Pit, part::SmallSpike, part::MiniSpike};
            s.spike = spikes[r.below(5)];
            s.roof = r.chance(0.15f + 0.07f * m_hard);
            s.smooth = r.chance(0.6f);
            s.corridor = r.chance(0.35f);
            s.tunnel = r.chance(m_hard < 3 ? 0.25f : 0.65f);
            s.tips = r.chance(0.5f);
            s.width = 2 + r.below(3);
            s.every = r.chance(0.5f) ? 4 : 8;
            // One thing the part is about
            switch (r.below(7)) {
                case 0: s.orbs = std::min(0.9f, m_tune.orbs * 1.7f + 0.1f); s.plain *= 0.3f; break;
                case 1: s.ramps = 0.6f; s.smooth = true; break;
                case 2: s.pads = 0.6f; break;
                case 3: s.corridor = true; s.portals = 0.6f; break;
                case 4: s.plain = 0.85f; s.levels = 1; break;
                case 5: s.levels = m_tune.levels; s.plain *= 0.2f; break;
                default: break;
            }
            if (m_hard >= 8) {
                s.orbs = std::max(s.orbs, m_hard == 9 ? 0.75f : 0.6f);
                s.plain *= 0.4f;
                s.width = m_hard == 9 ? 1 : 1 + r.below(2);
            }
            if (m_hard >= 7) s.tunnel = true;
            return s;
        }

        /// Plays the level up to where it is built now, with both players. False when one of them crashes.
        bool playOn() {
            Objects near;
            for (auto const& o : m_result.objects) if (o.x > m_play.one.x - 200) near.push_back(o);
            if (near.empty()) return true;
            Simulator sim(near);
            auto& [one, two, both, next] = m_play;
            while (one.x < (m_cursor - 2) * kCell) {
                bool down = one.down;
                while (next < m_result.solution.size() && m_result.solution[next].x <= one.x + 0.01f) down = m_result.solution[next++].down;
                sim.step(one, down);
                if (both) sim.step(two, down);
                if (one.dual && !both) two = one, two.flipped = !one.flipped, two.ground = false, both = true;
                if (!one.dual) both = false;
                if (one.dead || (both && two.dead)) return false;
            }
            return true;
        }

        void section(Mode mode, int from, int to, int extra) {
            if (m_state.dead) return;  // crashed on the way here: this part is made again
            m_style = drawStyle();
            if (mode == Mode::Wave) return wave(barStep(from), barStep(to) + extra);
            if (mode == Mode::Ship && !m_config.firework) {
                // Orbs that turn out not to be needed are left out the next time.
                m_banned.clear();
                for (int round = 0; !m_config.stopped(); ++round) {
                    auto before = *this;
                    m_noOrbs = round == 12;
                    auto useless = fly(barStep(from), barStep(to) + extra);
                    if (useless.empty()) return;
                    *this = std::move(before);
                    m_banned.insert(useless.begin(), useless.end());
                }
                return;
            }
            if (mode == Mode::Ship || mode == Mode::Ufo || mode == Mode::Swing) {
                fly(barStep(from), barStep(to) + extra);
                return;
            }
            while (from < to) {
                int end = std::min(to, from + (to - from >= 3 && m_rng.chance(m_hard < 8 ? 0.6f : 0.9f) ? 2 : 1));
                phrase(barStep(end) + (end == to ? extra : 0));
                from = end;
                // A part can change its looks halfway.
                if (m_rng.chance(0.3f)) {
                    auto next = drawStyle();
                    m_style.look = next.look;
                    m_style.spike = next.spike;
                    m_style.ramps = next.ramps;
                }
            }
        }

        void phrase(int until) {
            // First the whole phrase, and when that does not work out one half at a time
            int const from = m_steps;
            for (int part = 0; part < 2; ++part) {
                for (int end : part ? std::vector<int> {from + (until - from) / 2, until} : std::vector<int> {until}) {
                    int const wanted = part ? 1 : m_hard < 4 ? (m_state.mode == Mode::Spider ? 12 : 8) : 6 + 3 * (m_hard - 3);
                    float best = -1;
                    uint64_t chosen = 0;
                    int found = 0;
                    for (int attempt = 0; attempt < (found ? 160 : 420) && found < wanted && !m_config.stopped(); ++attempt) {
                        uint64_t theme = m_rng.next();
                        float score = 0;
                        if (!tryPhrase(theme, end, &score)) continue;
                        ++found;
                        if (score > best) best = score, chosen = theme;
                    }
                    if (best >= 0) {
                        tryPhrase(chosen, end, nullptr);
                        if (!part) return;
                    }
                }
            }
            rest(static_cast<int>((xAt(until) - 8) / kCell) - m_cursor);
        }

        // ---------------------------------------------------------------- cube, robot, ball and spider
        struct Ledge { int from, to, level; bool top, plain; };
        enum class Way : uint8_t { Jump, Pad, Ramp, Portal, Warp };

        /// With a score the phrase is only tried, not built.
        bool tryPhrase(uint64_t theme, int until, float* score) {
            Rng rng(theme);
            Mode const mode = m_state.mode;
            bool const cube = mode == Mode::Cube, ball = mode == Mode::Ball, spider = mode == Mode::Spider, robot = mode == Mode::Robot;
            bool const dual = m_state.dual;
            // A spider has nothing to wait for: it is on the other side at once. So more clicks, and less in the air.
            float const tail = m_tune.tail * (spider ? 0.4f : 1.f), calm = spider ? 0.3f : m_hard == 8 ? 0.6f : 1.f;
            double const dx = this->dx();
            int const slip = std::max(2, static_cast<int>(std::round(m_tune.slip * 240)));
            float const late = static_cast<float>(slip * dx);
            float const edge = m_hard >= 4 ? 13.f : 0.f;
            float const natural = ceilingOf(mode, dual);
            int const rows = natural > 0 ? static_cast<int>(natural / kCell) : 8;
            bool const jumper = cube || robot;
            bool const strip = jumper && !dual && (m_style.corridor || rng.chance(0.25f));  // a ceiling of blocks
            bool const two = ball || spider || strip;                                    // gravity can change here
            int const end = static_cast<int>(xAt(until - slip - 3) / kCell);
            if (end - m_cursor < 4) return false;

            Objects out;
            if (strip) for (int c = m_cursor + 1; c < end - 1; ++c) put(out, part::Block, c, (rows + 0.5f) * kCell);
            std::vector<Click> clicks;
            std::vector<uint8_t> needed;
            std::vector<Ledge> ledges;
            std::set<int> kinds;
            auto s = m_state;
            int now = m_steps;
            auto sim = world(out);
            auto run = [&](int steps) {
                for (int i = 0; i < steps && !s.dead; ++i, ++now) sim.step(s, held(clicks, s.x));
                return !s.dead;
            };
            auto click = [&](bool jump, float hold = 12) {
                clicks.push_back({static_cast<float>(s.x), hold});
                needed.push_back(jump);
                return run(1);
            };
            auto half = [&] { return halfOf(s.mode, s.mini); };
            // A platform: massive, or only its upper layer
            auto fill = [&](int column, int level, bool top, int look = -1) {
                if (look < 0) look = m_style.look;
                int inner = top ? level : level - 1;
                if (top ? level >= rows : level <= 0) return;
                if (look == 2) return put(out, part::Plank, column, level * kCell + (top ? 7 : -7), top);
                if (look == 1) return put(out, part::Block, column, (inner + 0.5f) * kCell);
                for (int row = top ? level : 0; row < (top ? rows : level); ++row) put(out, part::Block, column, (row + 0.5f) * kCell);
            };
            // Puts something on the path, so it is touched in the next step.
            auto inPath = [&](int id, float offset = 0) {
                float reach = id == part::Teleport ? half() : hitbox(id).w / 2 + reachOf(s.mode, s.mini);
                out.push_back({id, static_cast<float>(s.x + reach + dx * 0.5), portalY(id, static_cast<float>(s.y)), false, false, 0, offset});
                sim = world(out);
            };

            // First the route
            Ledge next {m_cursor, 0, 0, false, false};
            double landing = s.x, expected = s.x;
            bool first = true;
            while (true) {
                if (!first) {
                    size_t mark = out.size();
                    for (int c = next.from; c <= static_cast<int>(expected / kCell) + 1; ++c) fill(c, next.level, next.top);
                    sim = world(out);
                    for (int i = 0; i < 400 && !s.ground; ++i) if (!run(1)) return false;
                    out.resize(mark);
                    landing = s.x;
                }
                double feet = s.y + (s.flipped ? half() : -half());
                if (!s.ground || s.flipped != next.top || std::abs(feet - next.level * kCell) > 0.5) return false;
                bool home = !next.top && next.level == 0;
                int at = hitTick(now + slip + 1, m_tune.unit);
                if (!spider && rng.chance(m_hard < 8 ? 0.3f : 0.1f)) at += m_tune.unit * (1 + rng.below(m_hard < 5 ? 2 : 1));
                int jump = tickStep(at);
                bool last = home && !first && until - now <= beats(tail);
                if (!last && until - jump < 75) {
                    if (!home || first) return false;
                    last = true;
                }
                // What happens at the end of this platform
                Way way = Way::Jump;
                bool const ending = until - jump < beats(tail) + 150;
                if (!last) {
                    float roll = rng.unit();
                    if (jumper && s.flipped && ending) way = rng.chance(0.5f) ? Way::Pad : Way::Portal;
                    else if ((roll -= m_style.pads * calm) < 0) way = Way::Pad;
                    else if ((roll -= m_style.ramps * calm) < 0 && cube && !s.flipped && !s.mini && !dual && on(part::Slope)) way = Way::Ramp;
                    else if ((roll -= m_style.portals * 0.5f * calm) < 0) way = two && (!jumper || rng.chance(0.75f)) ? Way::Portal : Way::Warp;
                    if (way == Way::Portal && !two) way = Way::Jump;
                    if (way == Way::Warp && (s.flipped || dual || !cube)) way = Way::Jump;
                }
                int item = 0;
                if (way == Way::Pad) {
                    bool turn = two && (s.flipped || !ending);
                    item = jumper && s.flipped && ending ? choose(rng, std::array {part::PadBlue, part::PadSpider})
                        : choose(rng, std::array {part::PadYellow, part::PadPink, part::PadRed, turn ? part::PadBlue : 0, turn ? part::PadSpider : 0});
                }
                if (way == Way::Portal) item = turner(rng, s.flipped);
                if (way == Way::Warp) item = on(part::Teleport) ? part::Teleport : 0;
                if (way != Way::Ramp && !item) way = Way::Jump;  // it is switched off
                double x = s.x + (jump - now) * dx;
                int rampAt = 0, rampWide = 0;
                if (last) next.to = end;
                else if (way == Way::Ramp) {
                    rampAt = static_cast<int>(std::ceil((x - 10) / kCell));
                    rampWide = rng.chance(0.4f) ? 2 : next.level <= m_tune.levels - 3 && rng.chance(0.45f) ? 3 : 1;
                    next.to = rampAt + rampWide;
                } else if (way == Way::Jump) next.to = static_cast<int>((x + late - edge) / kCell) + 1;
                else next.to = static_cast<int>((x + 44) / kCell) + 1;
                if (last && (landing + late) / kCell + 1 > end) return false;
                for (auto const& other : ledges) if (other.top == next.top && other.to > next.from) return false;
                if (!first) for (int c = next.from; c < (way == Way::Ramp && !last ? rampAt : next.to); ++c) fill(c, next.level, next.top);
                if (way == Way::Ramp && !last) {
                    bool wide = rampWide == 2;
                    for (int i = 0; i < rampWide; ++i) {
                        fill(rampAt + i, next.level + (wide ? 0 : i), false, 0);
                        if (!wide) put(out, part::Slope, rampAt + i, (next.level + i + 0.5f) * kCell);
                    }
                    if (wide) out.push_back({part::SlopeWide, (rampAt + 1) * kCell, (next.level + 0.5f) * kCell});
                    kinds.insert(wide ? part::SlopeWide : part::Slope);
                }
                ledges.push_back(next);
                if (way == Way::Pad && !last) {
                    auto size = hitbox(item);
                    float y = next.level * kCell + (next.top ? -size.h / 2 : size.h / 2);
                    out.push_back({item, static_cast<float>(x + size.w / 2 + half() + dx * 0.5), y, next.top});
                }
                if (item && !last) kinds.insert(item);
                sim = world(out);
                first = false;
                if (last) break;

                bool const spiderPad = item == part::PadSpider;
                // The surface a spider goes to has to be there before.
                auto catcher = [&](double from) {
                    bool top = !s.flipped;
                    int level = top ? rows - rng.below(3) : rng.below(std::min(3, m_style.levels + 1));
                    if (until - now < beats(tail) + 100 && !top) level = 0;
                    Ledge l {static_cast<int>((from - late - half() - 4) / kCell), 0, level, top, false};
                    size_t mark = out.size();
                    for (int c = l.from; c <= static_cast<int>((from + late + half() + 8) / kCell) + 1; ++c) fill(c, l.level, l.top);
                    sim = world(out);
                    return std::pair {l, mark};
                };
                std::pair<Ledge, size_t> caught;
                bool const across = (spider && way == Way::Jump) || spiderPad;
                if (across) {
                    if (until - jump < (spider ? 100 : 170) && !s.flipped) return false;
                    caught = catcher(x);
                }
                bool const wasFlipped = s.flipped;
                if (way == Way::Ramp) {
                    for (int i = 0; i < 400 && (s.ground || s.x < rampAt * kCell); ++i) if (!run(1)) return false;
                    if (s.ground || s.v < 1) return false;
                } else if (way == Way::Jump) {
                    if (!run(jump - now) || !s.ground) return false;
                    float hold = 12;
                    if (robot) {
                        constexpr std::array steps {4, 14, 26, 40, 55, 70};
                        hold = static_cast<float>(steps[rng.below(m_hard < 8 ? 6 : 4)] * dx);
                    }
                    if (!click(true, hold) || (s.ground && !spider)) return false;
                } else {
                    if (!run(jump - now) || !s.ground) return false;
                    if (way == Way::Portal || way == Way::Warp) inPath(item, way == Way::Warp ? 60.f + 30 * rng.below(3) : 0);
                    for (int i = 0; i < 12 && s.ground && s.flipped == wasFlipped; ++i) if (!run(1)) return false;
                    if (s.ground && !spiderPad) return false;
                    if ((item == part::PadBlue || spiderPad || way == Way::Portal) && s.flipped == wasFlipped) return false;
                }
                if (across) {
                    out.resize(caught.second);
                    if (!s.ground) return false;
                    expected = s.x;
                    next = caught.first;
                    continue;
                }

                // In the air
                bool landed = false, air = false;
                for (int n = 0; n < 7 && !landed; ++n) {
                    bool const portal = !dual && rng.chance(m_style.portals * 0.45f), orb = !portal && rng.chance(m_style.orbs);
                    if (!portal && !orb) break;
                    auto before = s;
                    int then = now;
                    size_t mark = out.size();
                    bool const soon = until - now < beats(tail) + 170;
                    auto undo = [&] { s = before; now = then; out.resize(mark); sim = world(out); };
                    if (portal) {
                        if (!run(15 + rng.below(50)) || s.ground || s.y < 50 || s.y > (two ? rows * kCell - 45 : 240)) { undo(); break; }
                        int id = two && !soon && rng.chance(0.6f) ? turner(rng, s.flipped)
                            : two && s.flipped ? turner(rng, true) : !on(part::Mini) ? 0 : s.mini ? part::Normal : part::Mini;
                        if (!id) { undo(); break; }
                        auto old = s;
                        inPath(id);
                        if (!run(2) || (old.flipped == s.flipped && old.mini == s.mini)) { undo(); break; }
                        kinds.insert(id);
                        air = true;
                        continue;
                    }
                    int moment = hitTick(now + std::max(static_cast<int>(70 / dx), 28), m_tune.unit) + m_tune.unit * rng.below(m_tune.unit == 1 ? 3 : 2);
                    if (until - tickStep(moment) < 110) break;
                    if (!run(tickStep(moment) - now)) { undo(); break; }
                    if (s.ground || s.y < 48 || s.y > (two ? rows * kCell - 48 : 235)) { undo(); break; }
                    bool turn = two && (!soon || s.flipped);
                    int id = choose(rng, std::array {part::OrbYellow, part::OrbPink, part::OrbRed, part::OrbBlack, part::OrbDash,
                        turn ? part::OrbBlue : 0, turn ? part::OrbGreen : 0, turn ? part::OrbDashFlip : 0, turn ? part::OrbSpider : 0});
                    if (!id) { undo(); break; }
                    BuildObject o {id, static_cast<float>(s.x) + 4, static_cast<float>(s.y)};
                    if (id == part::OrbSpider && s.flipped) o.rot = 180;  // it points to where it goes
                    float hold = 12;
                    int length = 0;
                    if (id == part::OrbDash || id == part::OrbDashFlip) {
                        // The dash orb is aimed: at a height to fly to, reached when the button is let go on a beat.
                        int stop = hitTick(now + 34, m_tune.unit) + m_tune.unit * rng.below(m_tune.unit == 4 ? 1 : 3);
                        length = tickStep(stop) - now;
                        if (until - tickStep(stop) < 110 || length > 170) { undo(); break; }
                        float goal = rng.range(60, two ? rows * kCell - 60 : 200);
                        float angle = std::atan2(goal - static_cast<float>(s.y), static_cast<float>(length * dx)) * 180 / 3.14159265f;
                        o.rot = -std::round(std::clamp(angle, -45.f, 45.f));
                        hold = static_cast<float>(length * dx);
                    }
                    out.push_back(o);
                    std::pair<Ledge, size_t> target;
                    if (id == part::OrbSpider) target = catcher(s.x);
                    sim = world(out);
                    bool const flipped = s.flipped;
                    auto fail = [&] { clicks.pop_back(); needed.pop_back(); undo(); };
                    if (!click(false, hold)) { fail(); break; }
                    bool turns = id == part::OrbBlue || id == part::OrbGreen || id == part::OrbDashFlip || id == part::OrbSpider;
                    if (turns != (s.flipped != flipped) || (length && (!run(length) || s.dash || s.ground))) { fail(); break; }
                    kinds.insert(id);
                    air = true;
                    if (id == part::OrbSpider) {
                        out.resize(target.second);
                        if (!s.ground) return false;
                        next = target.first;
                        expected = s.x;
                        landed = true;
                    }
                }
                if (landed) continue;
                if (s.flipped && natural <= 0 && !strip) return false;

                // Every height the path still passes is a possible platform.
                struct Option { int level; double x; };
                std::vector<Option> options;
                auto t = s;
                int since = 1, time = now;
                for (int i = 0; i < 400 && !t.dead; ++i, ++since, ++time) {
                    double before = t.y;
                    sim.step(t, held(clicks, t.x));
                    int side = t.flipped ? 1 : -1, floor = t.flipped ? rows : 0;
                    double a = before + side * half(), b = t.y + side * half();
                    int lowest = t.flipped ? rows - 3 : 0;
                    int highest = t.flipped ? rows : ball || spider || dual ? std::min(3, m_style.levels) : std::max(m_style.levels, way == Way::Ramp ? ledges.back().level + 1 : 0);
                    for (int level = lowest; level <= highest; ++level) {
                        double height = level * kCell, margin = level == floor ? 0.01 : 0;
                        bool crossed = t.flipped ? a < height && b >= height - margin : a > height && b <= height + margin;
                        if (!crossed || since < 26) continue;
                        if (until - time < beats(tail) && (level != 0 || t.flipped) && !(two && t.flipped && until - time > 150)) continue;
                        options.push_back({level, t.x});
                    }
                    if (t.ground) break;
                }
                if (options.empty()) return false;
                auto pick = options[rng.below(static_cast<int>(options.size()))];
                bool plain = false;
                if (m_hard >= 7 && rng.chance(0.2f * (m_hard - 5))) {
                    pick = options.front();  // back on the ground as soon as possible
                } else if (ball || spider) {
                    if (rng.chance(0.5f)) pick = options.back();
                } else if (!air && way == Way::Jump && rng.chance(m_style.plain)) {
                    for (auto const& o : options) if (o.level == ledges.back().level) pick = o, plain = true;
                }
                expected = pick.x;
                next = {static_cast<int>((pick.x - late + edge) / kCell), 0, pick.level, s.flipped, plain};
            }

            // The lowest and highest the player gets in every column, also with one click too early or too late
            int count = end - m_cursor + 2;
            std::vector<float> low(count, 1e9f), high(count, -1e9f);
            auto play = [&](Simulator const& world, std::vector<Click> const& route) {
                auto t = m_state;
                while (t.x < end * kCell) {
                    world.step(t, held(route, t.x));
                    if (t.dead) return false;
                    float y = static_cast<float>(t.y), h = halfOf(t.mode, t.mini) - 15;  // as if it has the normal size
                    for (int c = static_cast<int>((t.x - 15) / kCell); c <= static_cast<int>((t.x + 15) / kCell); ++c) {
                        int i = c - m_cursor;
                        if (i >= 0 && i < count) low[i] = std::min(low[i], y - h), high[i] = std::max(high[i], y + h);
                    }
                }
                return t.ground && !t.flipped && t.y < 15.5;
            };
            auto shifted = [&](Simulator const& world, size_t i, float shift) {
                auto exact = clicks[i];
                clicks[i].x += shift;
                bool fine = play(world, clicks);
                // Letting go at the wrong moment matters for the robot and the dash orb.
                if (fine && exact.hold > 13) {
                    clicks[i] = exact;
                    clicks[i].hold = std::max(4.f, exact.hold + shift);
                    fine = play(world, clicks);
                }
                clicks[i] = exact;
                return fine;
            };
            auto everyRoute = [&](Simulator const& world) {
                if (!play(world, clicks)) return false;
                for (size_t i = 0; i < clicks.size(); ++i) if (!shifted(world, i, -late) || !shifted(world, i, late)) return false;
                return true;
            };
            if (!everyRoute(sim)) return false;
            auto balance = [&] {
                if (dual) for (int i = 0; i < count; ++i) if (low[i] <= high[i]) low[i] = std::min(low[i], natural - high[i]), high[i] = natural - low[i];
            };
            balance();

            // Then the obstacles
            auto room = [&](int c, float height, bool top) {
                int i = c - m_cursor;
                if (i < 0 || i >= count || low[i] > high[i]) return 0.f;
                return top ? height - high[i] - 15 : low[i] - 15 - height;
            };
            constexpr float tip = 22;
            float const rise = m_style.spike == part::Pit ? 13.f : m_style.spike == part::SmallSpike ? 6.75f : m_style.spike == part::MiniSpike ? 9.5f : 15.f;
            auto spike = [&](int c, int level, bool top) {
                put(out, m_style.spike, c, level * kCell + (top ? -rise : rise), top);
                // The ceiling of the game is only there during the part, so the spike gets a block to hang on.
                if (top && level == rows) put(out, part::Block, c, (rows + 0.5f) * kCell);
            };
            for (bool top : {false, true}) {
                if (top && !two) break;
                int const ground = top ? rows : 0, side = top ? -1 : 1;
                Ledge const* previous = nullptr;
                auto gap = [&](int from, int to, int a, int b, bool plain) {
                    if (from >= to) return false;
                    if (plain && a == b) {
                        for (int c = from; c < to; ++c) fill(c, a, top);
                        int most = 0, start = 0;
                        for (int c = from, length = 0; c < to; ++c) {
                            length = room(c, a * kCell, top) >= tip ? length + 1 : 0;
                            if (length > most) most = length, start = c - length + 1;
                        }
                        int n = m_hard >= 7 ? most : std::min(most, m_tune.spikes);
                        if (n > 1 && m_hard < 5) n = 1 + rng.below(n);
                        for (int i = 0; i < n; ++i) spike(start + (most - n) / 2 + i, a, top);
                        return n > 0;
                    }
                    int level = (top ? std::max(a, b) : std::min(a, b)) - side * m_style.depth;
                    if (m_style.look) level = ground;  // nothing under floating platforms
                    level = top ? std::min(level, rows) : std::max(level, 0);
                    auto fits = [&] {
                        for (int c = from; c < to; ++c) if (room(c, level * kCell, top) < tip) return false;
                        return true;
                    };
                    while (level != ground && !fits()) level -= side;
                    int spikes = 0;
                    for (int c = from; c < to; ++c) {
                        if (level != ground) fill(c, level, top, 0);
                        if (room(c, level * kCell, top) >= tip) spike(c, level, top), ++spikes;
                    }
                    return spikes > 0;
                };
                for (auto const& l : ledges) {
                    if (l.top != top) continue;
                    if (previous) {
                        bool wall = !top && l.level > previous->level && l.from == previous->to;
                        if (!gap(previous->to, l.from, previous->level, l.level, l.plain) && !wall && !two) return false;
                    } else if (two && l.from > m_cursor + 2 && (m_hard >= 2 || spider)) {
                        gap(std::max(m_cursor + (strip ? 1 : 0), l.from - (m_hard >= 5 || spider ? 99 : 5)), l.from, ground, l.level, false);
                    }
                    previous = &l;
                }
                if (two && previous && previous->to < end) gap(previous->to, std::min(end - (strip ? 1 : 0), previous->to + (m_hard >= 5 || spider ? 99 : 6)), previous->level, ground, false);
            }
            if (!two && !dual && m_style.roof) {
                for (size_t i = 0; i < ledges.size();) {
                    int from = ledges[i].from, to = from;
                    while (i < ledges.size() && to - from < 6) to = ++i < ledges.size() ? ledges[i].from : end;
                    float top = -1;
                    for (int c = from - 1; c <= to; ++c) if (c >= m_cursor && c - m_cursor < count) top = std::max(top, high[c - m_cursor]);
                    int row = static_cast<int>(std::ceil((top + 15 + m_tune.hug) / kCell));
                    if (row <= 10) for (int c = from; c < to; ++c) for (int r = row; r < row + 2; ++r) put(out, part::Block, c, (r + 0.5f) * kCell);
                }
            }
            if (!everyRoute(world(out))) return false;
            balance();
            if (m_style.smooth && on(part::Slope)) {
                size_t mark = out.size();
                smooth(out, rng, room);
                if (out.size() > mark) {
                    if (everyRoute(world(out))) kinds.insert(part::Slope);
                    else out.resize(mark);
                }
            }
            auto final = world(out);
            if (clicks.empty()) return false;
            for (size_t i = 0; i < clicks.size(); ++i) {
                if (!needed[i]) continue;
                auto without = clicks;
                without.erase(without.begin() + i);
                if (play(final, without)) return false;
            }
            // Frame perfect clicks, spread over the level
            std::vector<int> frames(clicks.size(), 0);  // steps a click may take; 0 = it is not one of those
            if (!score && !dual) {
                int made = 0, wanted = 0;
                for (int i = 0; i < 3; ++i) made += m_result.perfect[i], wanted += m_config.perfect[i];
                int due = static_cast<int>(std::ceil(wanted * std::min(1.f, (until - m_first) / (0.8f * m_total))));
                std::vector<size_t> order;
                for (size_t i = 0; i < clicks.size(); ++i) if (needed[i]) order.push_back(i);
                for (size_t i = order.size(); i-- > 1;) std::swap(order[i], order[rng.below(static_cast<int>(i) + 1)]);
                for (size_t i : order) {
                    if (made >= due) break;
                    int kind = rng.below(3);
                    while (m_result.perfect[kind] >= m_config.perfect[kind]) kind = (kind + 1) % 3;
                    int const steps = 4 >> kind;  // of the 240 in a second
                    if (!tighten(out, clicks, i, steps, ledges, end)) continue;
                    frames[i] = steps;
                    ++m_result.perfect[kind];
                    ++made;
                }
                // No click has a lot more time than the difficulty allows.
                if (kWindow[m_hard]) {
                    for (size_t i : order) if (!frames[i]) tighten(out, clicks, i, kWindow[m_hard], ledges, end, true);
                    if (m_hard >= 5) for (size_t i = 0; i < clicks.size() && !m_config.stopped(); ++i) if (!frames[i]) pinch(out, clicks, i, kWindow[m_hard], end);
                }
                final = world(out);
            }
            float space = 0;
            int const stride = score ? 4 : 1;  // a rough measure is enough to compare
            if (!score || m_hard >= 4) for (size_t i = 0; i < clicks.size(); ++i) {
                if (frames[i]) { space += frames[i] / 240.f; continue; }
                int side[2] {slip, slip};
                for (int d : {0, 1}) while (side[d] < 48 && shifted(final, i, static_cast<float>((d ? 1 : -1) * (side[d] + stride) * dx))) side[d] += stride;
                space += (side[0] + side[1]) / 480.f;
            }
            if (score) {
                // Demons take the busiest and tightest of many phrases.
                float news = 0, n = static_cast<float>(clicks.size()), tight = 0.015f + space / n;
                for (int id : kinds) news += fresh(id);
                // A long time with nothing to do is dull.
                float longest = 0, previous = static_cast<float>(m_state.x);
                for (auto const& c : clicks) longest = std::max(longest, c.x - previous), previous = c.x;
                longest = std::max(longest, end * kCell - previous);
                float busy = 1 / (0.5f + longest / static_cast<float>(dx) / 240);
                *score = (m_hard < 4 ? (spider ? n * n : std::sqrt(n)) : n * n * (m_hard < 7 ? 1 : n) / (tight * tight)) * busy * (0.6f + news) * rng.range(0.8f, 1.2f);
                return true;
            }
            if (!advance(out, end, clicks)) return false;
            commit(out);
            m_result.clicks += static_cast<int>(clicks.size());
            m_result.window += space;
            return true;
        }

        /// Puts blocks right next to the path after a click, so a click that is later or earlier runs into them.
        void pinch(Objects& out, std::vector<Click> const& clicks, size_t click, int steps, int end) const {
            double const dx = this->dx(), at = clicks[click].x;
            struct Point { float x, y, half; };
            auto fly = [&](Simulator const& sim, int shift, std::vector<Point>* path) {
                auto route = clicks;
                route[click].x += static_cast<float>(shift * dx);
                auto s = m_state;
                while (s.x < end * kCell) {
                    sim.step(s, held(route, s.x));
                    if (s.dead) return false;
                    if (path && s.x > at - 30 && s.x < at + 400) path->push_back({static_cast<float>(s.x), static_cast<float>(s.y), halfOf(s.mode, s.mini)});
                }
                return s.ground && !s.flipped && s.y < 15.5;
            };
            int const first = -(steps - 1) / 2, last = first + steps - 1;
            for (int side : {1, -1}) {
                int const edge = side > 0 ? last : first;
                auto sim = world(out);
                std::vector<Point> wrong, middle;
                std::array<std::vector<Point>, 3> right;
                if (!fly(sim, edge + side, nullptr)) continue;  // that goes wrong already
                fly(sim, edge + side * 2, &wrong);
                bool fine = true;
                for (int i = 0; i < 3; ++i) fine = fine && fly(sim, i == 0 ? first : i == 1 ? 0 : last, &right[i]);
                if (!fine || wrong.empty()) continue;
                struct Spot { float x, y, apart; };
                std::vector<Spot> spots;
                for (float x = static_cast<float>(at) + 30; x < at + 330; x += 10) {
                    float low = 1e9f, high = -1e9f, wrongLow = 1e9f, wrongHigh = -1e9f;
                    for (auto const& path : right) for (auto const& p : path) if (std::abs(p.x - x) < 16 + p.half) low = std::min(low, p.y - p.half), high = std::max(high, p.y + p.half);
                    for (auto const& p : wrong) if (std::abs(p.x - x) < 14 + p.half) wrongLow = std::min(wrongLow, p.y - p.half), wrongHigh = std::max(wrongHigh, p.y + p.half);
                    if (low > high) continue;
                    if (wrongHigh > high + 1.5f) spots.push_back({x, high + 16, wrongHigh - high});
                    if (wrongLow < low - 1.5f && low > 31) spots.push_back({x, low - 16, low - wrongLow});
                }
                std::sort(spots.begin(), spots.end(), [](Spot const& a, Spot const& b) { return a.apart > b.apart; });
                int tries = 0;
                for (auto const& spot : spots) {
                    if (std::any_of(out.begin(), out.end(), [&](BuildObject const& o) { return o.id != part::Block && std::abs(o.x - spot.x) < 30 && std::abs(o.y - spot.y) < 30; })) continue;
                    if (++tries > 8) break;
                    // Never a block floating on its own: a pillar standing on the floor, or hanging from a ceiling close above.
                    size_t const before = out.size();
                    bool const below = spot.y < low0(spot.x, right);
                    if (below) {
                        for (float y = spot.y; y > 0; y -= kCell) out.push_back({part::Block, spot.x, y});
                    } else {
                        float roof = 1e9f;
                        for (auto const& o : out) if (o.id == part::Block && std::abs(o.x - spot.x) < 16 && o.y > spot.y + 1) roof = std::min(roof, o.y);
                        if (roof > spot.y + 4 * kCell) { --tries; continue; }
                        for (float y = spot.y; y < roof - 1; y += kCell) out.push_back({part::Block, spot.x, y});
                    }
                    auto with = world(out);
                    bool good = !fly(with, edge + side, nullptr) && !fly(with, edge + side * 3, nullptr);
                    for (int i = first; good && i <= last; i += i == last ? 1 : std::min(3, last - i)) good = fly(with, i, nullptr);
                    if (good) break;
                    out.resize(before);
                }
            }
        }

        /// A tall portal never sticks into the floor: it is lifted, and the player still flies through it.
        static float portalY(int id, float y) {
            float const half = hitbox(id).h / 2;
            return half > 20 ? std::max(y, half) : y;
        }

        /// The lowest point of the right paths at x
        template <class Paths>
        static float low0(float x, Paths const& paths) {
            float low = 1e9f;
            for (auto const& path : paths) for (auto const& p : path) if (std::abs(p.x - x) < 16 + p.half) low = std::min(low, p.y - p.half);
            return low;
        }

        /// Puts a spike right behind and right before a click, so it only works in so many steps.
        bool tighten(Objects& out, std::vector<Click> const& clicks, size_t click, int steps, std::vector<Ledge> const& ledges, int end, bool loosely = false) const {
            double const dx = this->dx(), at = clicks[click].x;
            auto works = [&](Simulator const& sim, int shift) {
                auto route = clicks;
                route[click].x += static_cast<float>(shift * dx);
                auto s = m_state;
                while (s.x < end * kCell) {
                    sim.step(s, held(route, s.x));
                    if (s.dead) return false;
                }
                return s.ground && !s.flipped && s.y < 15.5;
            };
            // The click can be anywhere in its frame, this one is in the middle.
            int const first = -(steps - 1) / 2, last = first + steps - 1;
            size_t const mark = out.size();
            auto limit = [&](double from, double to, int dies, bool landing, int only = -1) {  // only on the floor (0) or the ceiling (1)
                for (double x = from; (to > from ? x < to : x > to); x += to > from ? 0.4 : -0.4) {
                    Ledge const* under = nullptr;
                    for (auto const& l : ledges) if (x >= l.from * kCell + 6 && x <= l.to * kCell - 6 && (only < 0 || l.top == (only > 0))) under = &l;
                    // Next to the platform it gets a little one of its own.
                    bool const loose = !under;
                    if (loose && only >= 0) continue;
                    if (loose) for (auto const& l : ledges) {
                        if (landing ? !under && l.from * kCell > x : l.from * kCell <= at) under = &l;
                    }
                    if (!under) continue;
                    float surface = under->level * kCell;
                    if (loose && (under->top || under->level > 0)) out.push_back({part::Plank, static_cast<float>(x), surface + (under->top ? 7.f : -7.f), under->top});
                    out.push_back({part::Spike, static_cast<float>(x), surface + (under->top ? -15.f : 15.f), under->top});
                    auto sim = world(out);
                    if (!works(sim, dies) && works(sim, first) && works(sim, last)) return true;
                    out.resize(out.size() - (loose && (under->top || under->level > 0) ? 2 : 1));
                }
                return false;
            };
            if (loosely) {  // one side is fine as well
                if (m_state.mode == Mode::Spider) {  // it lands right where it clicked
                    bool const late = limit(at + 12, at + 75, last + 1, false, 0) || limit(at + 12, at + 75, last + 1, false, 1);
                    return limit(at - 70, at + 10, first - 1, true, 0) || limit(at - 70, at + 10, first - 1, true, 1) || late;
                }
                bool const late = limit(at + 12, at + 75, last + 1, false), early = limit(at + 40, at + 420, first - 1, true);
                return late || early;
            }
            // Too late: a spike just after the click. Too early: one just before the landing.
            if (limit(at + 12, at + 75, last + 1, false) && limit(at + 40, at + 420, first - 1, true)) {
                auto sim = world(out);
                bool fine = !works(sim, first - 1) && !works(sim, last + 1);
                for (int i = first; i <= last; ++i) fine = fine && works(sim, i);
                // Further away it has to stay impossible too.
                for (int i = 2; fine && i < 14; ++i) fine = !works(sim, first - i) && !works(sim, last + i);
                if (fine) return true;
            }
            out.resize(mark);
            return false;
        }

        /// Slopes in the corners between blocks, where the player does not come.
        template <class F>
        void smooth(Objects& out, Rng& rng, F&& room) const {
            std::set<std::pair<int, int>> solid, busy, done;
            for (auto const& o : out) {
                auto cell = std::pair {static_cast<int>(std::floor(o.x / kCell)), static_cast<int>(std::floor(o.y / kCell))};
                busy.insert(cell);
                if (o.id == part::Block) solid.insert(cell);
            }
            for (auto [c, r] : solid) {
                for (int side : {-1, 1}) {
                    int x = c + side;
                    if (busy.contains({x, r}) || done.contains({x, r})) continue;
                    bool below = r == 0 || solid.contains({x, r - 1}), above = solid.contains({x, r + 1});
                    if (below == above || !rng.chance(0.7f)) continue;
                    if (room(x, (below ? r + 1 : r) * kCell, above) < 4) continue;
                    put(out, part::Slope, x, (r + 0.5f) * kCell, above, side > 0);
                    done.insert({x, r});
                }
            }
        }

        // ---------------------------------------------------------------- ship, UFO and swing
        struct Sample { float x, y; };

    public:
        /// Is there a way for the ship to get from here to there, whatever the player does?
        static bool passes(Simulator const& sim, std::vector<Simulator::State> states, double to) {
            while (!states.empty()) {
                std::set<std::tuple<int, int, bool, bool>> seen;
                std::vector<Simulator::State> next;
                for (auto const& from : states) for (bool down : {false, true}) {
                    auto t = from;
                    for (int i = 0; i < 10 && !t.dead; ++i) sim.step(t, down);
                    if (t.dead) continue;
                    if (t.x >= to) return true;
                    if (seen.emplace(static_cast<int>(std::floor(t.y / 3)), static_cast<int>(std::floor(t.v / 0.35)), t.flipped, t.dash).second) next.push_back(t);
                }
                states = std::move(next);
            }
            return false;
        }

    private:
        struct FlyOrb { float x; int tick; size_t at; };  // at: step of the path where it is clicked

        /// Does a ship that does not click this orb always crash, and one that clicks a little early or late not?
        bool needed(Objects const& objects, FlyOrb const& orb, std::vector<float> const& others, std::vector<Simulator::State> const& path) const {
            float from = orb.x - 300, to = orb.x + 330;
            for (float x : others) {
                if (x < orb.x - 1) from = std::max(from, x + 40);
                if (x > orb.x + 1) to = std::min(to, x - 40);
            }
            Objects without, with;
            for (auto const& o : objects) {
                if (o.x < from - 100 || o.x > to + 100) continue;
                with.push_back(o);
                if (std::abs(o.x - orb.x) > 0.5f || !isOrb(o.id)) without.push_back(o);
            }
            auto start = std::find_if(path.begin(), path.end(), [&](auto const& s) { return s.x >= from; });
            if (start == path.end()) return false;
            std::vector<Simulator::State> all;
            for (int y = 16; y <= 284; y += 6) for (int v = -8; v <= 8; ++v) {
                auto s = *start;
                s.y = y, s.v = v, s.ground = s.down = s.dash = false;
                all.push_back(s);
            }
            if (passes(Simulator(without), std::move(all), to)) return false;
            // That search is rough, so many players who just try something do not get past it either.
            Objects around;
            for (auto const& o : objects) if (o.x > orb.x - 200 && o.x < orb.x + 430 && (std::abs(o.x - orb.x) > 0.5f || !isOrb(o.id))) around.push_back(o);
            Simulator const bare(around);
            auto const near = std::find_if(path.begin(), path.end(), [&](auto const& s) { return s.x >= orb.x - 62; });
            Rng dice(static_cast<uint64_t>(orb.x) * 31 + 7);
            for (int player = 0; player < 600 && near != path.end(); ++player) {
                auto t = *near;
                t.y += dice.range(-13, 13), t.v += dice.range(-2.2f, 2.2f), t.down = false;
                float const chance = dice.unit();
                int const every = 6 + dice.below(40);
                bool hold = dice.chance(chance);
                for (int i = 0; !t.dead && t.x < orb.x + 330; ++i) {
                    if (i % every == 0) hold = dice.chance(chance);
                    bare.step(t, hold);
                }
                if (!t.dead) return false;
            }
            Simulator const real(with);
            int const slip = std::max(3, static_cast<int>(m_tune.slip * 120));
            for (int late : {-slip, slip}) {
                auto s = path[orb.at - std::min<size_t>(orb.at, late < 0 ? -late : 0)];
                s.down = false;
                for (int i = 0; i < late; ++i) real.step(s, false);
                for (int i = 0; i < 9; ++i) real.step(s, true);
                if (s.dead || !passes(real, {s}, to)) return false;
            }
            return true;
        }
        static bool isOrb(int id) {
            for (int other : {part::OrbYellow, part::OrbPink, part::OrbRed, part::OrbBlue, part::OrbGreen, part::OrbBlack, part::OrbDash, part::OrbDashFlip, part::OrbSpider}) if (id == other) return true;
            return false;
        }

        /// Returns the times of the orbs that are not needed, when that matters.
        std::vector<int> fly(int start, int until) {
            bool const strict = m_state.mode == Mode::Ship && !m_config.firework;
            std::vector<Simulator::State> states;
            std::vector<FlyOrb> strictOrbs;
            float const clear = (m_tune.ship - (m_hard >= 7 ? 15 - halfOf(m_state.mode, m_state.mini) : 0.f)) * (m_state.mode == Mode::Ship ? 1.f : 1.14f);
            auto& s = m_state;
            double const startX = s.x, speed = dx();
            int const startStep = m_steps, first = m_cursor + 8;
            Objects out;
            std::vector<Sample> path;
            Simulator const empty {Objects {}};
            auto open = empty;
            bool const ship = s.mode == Mode::Ship, swing = s.mode == Mode::Swing;
            double pressedAt = -1000;
            auto step = [&](bool down) {
                if (down != s.down) m_result.solution.push_back({static_cast<float>(s.x), down});
                if (strict) states.push_back(s);
                if (down && !s.down) pressedAt = s.x;
                open.step(s, down);
                ++m_steps;
                path.push_back({static_cast<float>(s.x), static_cast<float>(s.y)});
            };
            float const low = clear * 0.6f + 20, high = kFlyHeight - low;
            // Another height for every beat or two
            Rng rng(m_rng.next());
            std::vector<float> heights;
            float h = kFlyHeight / 2, wild = rng.range(0.6f, 1.2f);
            int const each = rng.chance(0.5f) ? 2 : 1;
            bool const straight = m_hard >= 7 && rng.chance(0.15f * (m_hard - 5));  // straight on through a narrow tunnel
            for (int i = 0; i < 200; ++i) {
                float move = (straight ? rng.range(5, 25) : rng.range(35, 110)) * wild * (rng.chance(0.5f) ? 1 : -1);
                if (h + move < low || h + move > high) move = -move;
                heights.push_back(h = std::clamp(h + move, low, high));
            }
            auto target = [&](int at) {
                if (m_air && at > until - beats(1.5f) - 60) return 175.f;  // high enough to go into the next part
                int beat = std::max(0, static_cast<int>((at - start) / (m_config.beat.period * 240)));
                return heights[std::min<size_t>(beat / each, heights.size() - 1)];
            };
            int const landing = until - (m_air ? 24 : 190), unit = m_hard >= 8 && tickStep(8) - tickStep(0) >= 8 * 23 ? 1 : std::max(2, m_tune.unit);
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
                        empty.step(t, i < hold);
                        float off = static_cast<float>(t.y) - goal;
                        cost += off * off / length;
                        if (t.y < low - 15 || t.y > high + 15) cost += 400;
                    }
                    // A click belongs to a sound.
                    if (choice && !m_config.beat.hits.empty()) cost += std::max(0.f, 0.5f - m_config.beat.hit(tick)) * (m_hard >= 8 ? 500 : ship ? 900 : 1600);
                    cost += static_cast<float>(t.v * t.v) * (ship ? 60 : swing ? 25 : 4);
                    if (depth > 1) cost += self(self, t, tick + unit, depth - 1).first;
                    if (cost < best.first) best = {cost, choice};
                }
                return best;
            };
            // Gravity portals on the way
            std::vector<float> portals, orbs;
            // Who turns upside down has to be able to turn back at the end.
            bool const back = swing || on(part::GravityDown) || on(part::GravityFlip);
            int turnAt = !swing && back && !s.dual && rng.chance(0.35f + m_style.portals) ? start + beats(3.f + rng.below(6)) : until;
            auto portal = [&](int id) {
                float x = static_cast<float>(s.x) + hitbox(id).w / 2 + halfOf(s.mode, s.mini) + static_cast<float>(speed) * 0.5f;
                out.push_back({id, x, portalY(id, std::round(static_cast<float>(s.y)))});
                portals.push_back(x);
                open = world(out);
            };
            // A pad on the floor to start with, where nobody can miss it. Who came out of the air does not wait for one.
            int const padAt = !strict && !m_config.smooth && !s.flipped && s.ground && rng.chance(m_style.pads + 0.15f) ? nextTick(std::max(start, m_steps) + 60, 4) : 0;
            if (padAt && tickStep(padAt) < landing - beats(4)) {
                while (m_steps < tickStep(padAt) && s.ground) step(false);
                int id = choose(rng, std::array {part::PadYellow, part::PadPink, part::PadRed, swing || !back ? 0 : part::PadBlue});
                if (id) {
                auto size = hitbox(id);
                if (s.ground) {
                    out.push_back({id, static_cast<float>(s.x + size.w / 2 + halfOf(s.mode, s.mini) + speed * 0.5), size.h / 2});
                    open = world(out);
                    for (int i = 0; i < 12; ++i) step(false);
                }
                }
            }
            // An orb: only when the path after it can stay in the middle
            float const orbChance = strict ? (m_noOrbs || s.dual ? 0.f : std::min(0.9f, 0.3f + m_style.orbs)) : m_hard == 9 ? std::min(0.65f, 0.1f + m_style.orbs * 0.6f) : std::min(0.45f, 0.06f + m_style.orbs * 0.5f);
            float const tight = std::clamp(clear * 0.6f, 21.f, 30.f);  // around the orbs that are needed
            auto orb = [&](int tick) {
                if (s.down || s.ground || s.y < 45 || s.y > kFlyHeight - 45) return false;
                if (s.x - pressedAt < 38) return false;  // the click before this one would already reach it
                // The orb of the other player would be in the same place.
                if (s.dual && std::abs(s.y - kFlyHeight / 2) < 45) return false;
                for (int attempt = 0; attempt < 5; ++attempt) {
                    int id = choose(rng, std::array {part::OrbYellow, part::OrbPink, part::OrbRed, part::OrbBlack, back ? part::OrbBlue : 0, back ? part::OrbGreen : 0,
                        part::OrbDash, back ? part::OrbDashFlip : 0, back && m_hard >= 3 ? part::OrbSpider : 0});
                    if (!id) return false;
                    BuildObject o {id, static_cast<float>(s.x) + 4, static_cast<float>(s.y)};
                    int next = tick + unit, hold = 9;
                    if (id == part::OrbSpider && s.flipped) o.rot = 180;
                    if (id == part::OrbDash || id == part::OrbDashFlip) {
                        while (tickStep(next) - m_steps < 40) next += unit;
                        hold = tickStep(next) - m_steps - 4;
                        float angle = std::atan2(rng.range(low, high) - static_cast<float>(s.y), static_cast<float>(hold * speed)) * 180 / 3.14159265f;
                        o.rot = -std::round(std::clamp(angle, -45.f, 45.f));
                    }
                    while (tickStep(next) - m_steps <= hold) next += unit;
                    out.push_back(o);
                    auto with = world(out);
                    auto t = s;
                    for (int i = 0, n = tickStep(next) - m_steps; i < n; ++i) with.step(t, i < hold);
                    bool fine = !t.dead;
                    float floor = id == part::OrbSpider ? 0.f : 24.f;
                    for (int k = next; fine && k < next + 4 * unit; k += unit) {
                        int at = tickStep(k), length = tickStep(k + unit) - at, h = holdSteps(plan(plan, t, k, deep).second, length);
                        for (int i = 0; i < length; ++i) {
                            empty.step(t, i < h);
                            if (t.y < floor || t.y > kFlyHeight - floor) fine = false;
                        }
                    }
                    if (!fine) { out.pop_back(); continue; }
                    open = with;
                    orbs.push_back(o.x);
                    for (int n = tickStep(next) - m_steps, i = 0; i < n; ++i) step(i < hold);
                    return true;
                }
                return false;
            };
            // An orb nobody can do without: the ship dives or climbs, and the orb throws it the other way at once.
            auto throwOrb = [&](int tick) {
                if (m_banned.contains(tick) || (!orbs.empty() && s.x < orbs.back() + 300) || (!portals.empty() && s.x < portals.back() + 120)) return false;
                float const middle = kFlyHeight / 2;
                for (int attempt = 0; attempt < 16; ++attempt) {
                    bool const up = s.y > middle + 30 || (s.y > middle - 30 && rng.chance(0.5f));  // the way it throws
                    bool const hold = up == s.flipped;                                             // to go the other way first
                    bool const with = up != s.flipped;                                             // against gravity
                    // The ship can do by itself what all other orbs do.
                    int const spider = with && back && on(part::OrbSpider) ? int(part::OrbSpider) : 0;
                    int id = spider && rng.chance(0.7f) ? spider : with ? choose(rng, std::array {part::OrbRed, part::OrbDash, back ? part::OrbDashFlip : 0, spider}) : on(part::OrbBlack) ? int(part::OrbBlack) : 0;
                    if (!id) continue;
                    int const at = tick + unit * (1 + rng.below(unit > 1 ? 6 : 12)), steps = tickStep(at) - m_steps;
                    if (steps < 40 || at > nextTick(landing - beats(5), unit)) continue;
                    int const gap = hold ? std::max(16, static_cast<int>(m_tune.slip * 2 * 240)) : 0;  // to let go before the click
                    auto t = s;
                    bool fine = true;
                    for (int i = 0; i < steps && fine; ++i) empty.step(t, hold && i < steps - gap), fine = t.y > 40 && t.y < kFlyHeight - 40;
                    if (!fine || t.ground || (up ? -t.v : t.v) < 3.4) continue;
                    bool const dash = id == part::OrbDash || id == part::OrbDashFlip;
                    BuildObject o {id, static_cast<float>(t.x) + 4, static_cast<float>(t.y)};
                    if (id == part::OrbSpider && s.flipped) o.rot = 180;
                    if (dash) o.rot = up ? -45.f : 45.f;
                    int next = at + unit;
                    while (tickStep(next) - tickStep(at) < 56) next += unit;
                    int const after = tickStep(next) - tickStep(at);
                    int const press = dash ? after - 4 : with && id != part::OrbSpider ? std::min(after - 4, 20 + rng.below(50)) : 9;
                    out.push_back(o);
                    auto world = this->world(out);
                    auto rising = t, falling = t;
                    float away = 0;  // further than the ship can get without the orb
                    for (int i = 0; i < after; ++i) {
                        world.step(t, i < press);
                        empty.step(rising, true), empty.step(falling, false);
                        away = std::max({away, static_cast<float>(t.y - std::max(rising.y, falling.y)), static_cast<float>(std::min(rising.y, falling.y) - t.y)});
                    }
                    fine = !t.dead && away > (id == part::OrbSpider ? 100 : 150);
                    float const floor = id == part::OrbSpider ? 0.f : 24.f;
                    if (t.y < floor || t.y > kFlyHeight - floor) fine = false;
                    for (int k = next; fine && k < next + 4 * unit; k += unit) {
                        int from = tickStep(k), length = tickStep(k + unit) - from, h = holdSteps(plan(plan, t, k, deep).second, length);
                        for (int i = 0; i < length; ++i) {
                            empty.step(t, i < h);
                            if (t.y < floor || t.y > kFlyHeight - floor) fine = false;
                        }
                    }
                    if (!fine) { out.pop_back(); continue; }
                    for (int i = 0; i < steps; ++i) step(hold && i < steps - gap);
                    open = world;
                    orbs.push_back(o.x);
                    strictOrbs.push_back({o.x, tick, states.size()});
                    for (int i = 0; i < after; ++i) step(i < press);
                    return true;
                }
                return false;
            };
            while (m_steps < landing) {
                int tick = nextTick(m_steps, unit);
                while (m_steps < tickStep(tick)) step(false);
                if (m_steps >= landing) break;
                if (m_steps >= turnAt && m_steps < landing - beats(4) && s.y > low && s.y < high) {
                    if (int id = turner(rng, s.flipped)) portal(id);
                    step(false);
                    turnAt = m_steps + beats(4.f + rng.below(5));
                    continue;
                }
                if (m_steps < landing - beats(2) && rng.chance(orbChance) && (strict ? throwOrb(tick) : orb(tick))) continue;
                int length = tickStep(tick + unit) - m_steps, hold = holdSteps(plan(plan, s, tick, deep).second, length);
                for (int i = 0; i < length; ++i) step(i < hold);
            }
            // The last part leads back to the floor, through the next portal.
            if (s.flipped) {
                if (swing) for (int i = 0; i < 10; ++i) step(true);
                else portal(on(part::GravityDown) ? part::GravityDown : part::GravityFlip);
            }
            for (int guard = 0; !m_air && (m_steps < until || !s.ground) && guard < 3000; ++guard) step(false);
            m_cursor = static_cast<int>(std::ceil(s.x / kCell));
            while (s.x < m_cursor * kCell) step(false);
            int const last = static_cast<int>((startX + (until - (m_air ? 20 : 120) - startStep) * speed) / kCell);

            auto range = [&](int from, int to) {
                float a = from * kCell - 16, b = to * kCell + 16, lo = 1e9f, hi = -1e9f;
                auto it = std::lower_bound(path.begin(), path.end(), a, [](Sample const& p, float x) { return p.x < x; });
                for (; it != path.end() && it->x <= b; ++it) lo = std::min(lo, it->y), hi = std::max(hi, it->y);
                if (s.dual && lo <= hi) lo = std::min(lo, kFlyHeight - hi), hi = kFlyHeight - lo;
                return std::pair {lo, hi};
            };
            int const rows = static_cast<int>(kFlyHeight / kCell);
            // Demons have spikes on every wall, the floor and the ceiling. They take the place of the last bit of wall.
            bool const lined = m_hard >= 5;
            constexpr std::array linings {part::SmallSpike, part::MiniSpike, part::Spike, part::SmallSpike};
            int const lining = linings[rng.below(m_hard < 8 ? 3 : 4)];
            float const tall = lining == part::Spike ? 15.f : lining == part::MiniSpike ? 9.5f : 6.75f, bite = lined ? tall + hitbox(lining).h / 2 : 0.f;
            std::set<int> walls;
            auto line = [&](int c, float base, bool up) {
                if (!lined) return;
                put(out, lining, c, up ? kFlyHeight - base - tall : base + tall, up);
                if (up && base < 1) put(out, part::Block, c, kFlyHeight + kCell / 2);  // holds the spike
            };
            auto close = [&](int from, int to, bool tips) {
                auto [lo, hi] = range(from, to);
                if (lo > hi) return;
                tips = tips && !lined;
                for (int c = from; c < to; ++c) walls.insert(c);
                float space = clear + bite;
                for (float x : portals) if (x > from * kCell - 45 && x < to * kCell + 45) space = std::max(space, 52.f + bite);
                for (float x : orbs) if (x > from * kCell - 20 && x < to * kCell + 20) space = std::max(space, 34.f + bite);
                for (bool up : {false, true}) {
                    float room = up ? kFlyHeight - hi - space : lo - space;
                    int n = std::clamp(static_cast<int>(std::floor(room / kCell)), 0, rows);
                    for (int c = from; c < to; ++c) for (int r = 0; r < n; ++r) {
                        bool tip = tips && r == n - 1;
                        float y = tip && m_hard >= 6 ? room - 15 : (r + 0.5f) * kCell;
                        put(out, tip ? part::Spike : part::Block, c, up ? kFlyHeight - y : y, up && tip);
                        if (up && tip && !r) put(out, part::Block, c, kFlyHeight + kCell / 2);  // holds the spike
                    }
                    // Harder demons have no space left over: half a block up to the edge.
                    float const rest = room - n * kCell, edge = tips ? room - kCell : room;
                    if (m_hard >= 6 && edge >= 15 && rest >= 4) for (int c = from; c < to; ++c) for (float y : {edge - 7, edge - rest + 7}) {
                        if (y == edge - 7 || rest > 19) put(out, part::Plank, c, up ? kFlyHeight - y : y, up);
                    }
                    if (room >= 0) for (int c = from; c < to; ++c) line(c, m_hard >= 6 && edge >= 15 && rest >= 4 ? edge : n * kCell, up);
                }
            };
            auto columnAt = [&](int step) { return static_cast<int>((startX + (step - startStep) * speed) / kCell); };
            bool tunnel = m_style.tunnel;
            int const every = m_style.every;
            for (int tick = nextTick(startStep, every), c = first;; tick += every) {
                int to = columnAt(tickStep(tick));
                if (to > last) break;
                if (tunnel) {
                    while (c < to) {
                        int e = to - c < m_style.width * 2 ? to : c + m_style.width;
                        close(c, e, m_style.tips && rng.chance(0.2f));
                        c = e;
                    }
                } else if (to >= c && to + m_style.width <= last) {
                    close(to, to + m_style.width, m_style.tips);
                    c = to + m_style.width;
                }
                // Sometimes the part opens up, or closes
                if (m_hard < 7 && rng.chance(0.12f)) tunnel = !tunnel, c = std::max(c, to + 4);
            }
            if (lined) for (int c = first; c < last; ++c) if (!walls.contains(c)) {
                auto [lo, hi] = range(c, c + 1);
                float space = std::max(clear, 34.f) + bite;
                for (float x : portals) if (std::abs(x - (c + 0.5f) * kCell) < 70) space = 60 + bite;
                if (lo > hi) continue;
                if (lo - space >= 0) line(c, 0, false);
                if (kFlyHeight - hi - space >= 0) line(c, 0, true);
            }
            if (m_style.smooth && !lined && on(part::Slope)) {
                smooth(out, rng, [&](int c, float height, bool top) {
                    auto [lo, hi] = range(c, c + 1);
                    if (lo > hi || c < first || c >= last) return 0.f;
                    return top ? height - hi - 22 : lo - 22 - height;
                });
            }
            if (strict) {
                // A tunnel around every orb: who does not click it cannot follow. And no way around the portals.
                std::set<std::pair<int, int>> taken;
                for (auto const& o : out) if (o.id == part::Block || o.id == part::Spike || o.id == part::Slope || o.id == part::SlopeWide) taken.emplace(static_cast<int>(std::floor(o.x / kCell)), static_cast<int>(std::floor(o.y / kCell)));
                std::erase_if(out, [&](BuildObject const& o) {  // slopes would be in the way of the blocks
                    if (o.id != part::Slope && o.id != part::SlopeWide) return false;
                    bool const gone = std::any_of(orbs.begin(), orbs.end(), [&](float x) { return o.x > x - 360 && o.x < x + 360; });
                    if (gone) taken.erase({static_cast<int>(std::floor(o.x / kCell)), static_cast<int>(std::floor(o.y / kCell))});
                    return gone;
                });
                for (int c = first - 4; c < last; ++c) {
                    float const x = (c + 0.5f) * kCell;
                    float space = 0;
                    for (float at : orbs) if (x > at - 330 && x < at + 300) space = std::max(tight, std::abs(x - at) < 18 ? 28.f : 0.f);
                    for (float at : portals) if (std::abs(x - at) < 50) space = 52;
                    auto [lo, hi] = range(c, c + 1);
                    if (!space || lo > hi) continue;
                    for (bool up : {false, true}) {
                        float const room = std::floor((up ? kFlyHeight - hi - space : lo - space) / 5) * 5;
                        auto place = [&](int id, float y) { put(out, id, c, up ? kFlyHeight - y : y, up && id == part::Plank); };
                        for (int r = 0; (r + 1) * kCell <= room; ++r) {
                            if (!taken.contains({c, up ? rows - 1 - r : r})) place(part::Block, (r + 0.5f) * kCell);
                        }
                        // The rest is half a block, right up to the edge of the tunnel.
                        float const rest = std::fmod(std::max(room, 0.f), kCell);
                        if (rest >= 5 && room >= 15) place(part::Plank, room - 7);
                        if (rest > 19) place(part::Plank, room - rest + 7);
                    }
                }
            }
            if (lined) {  // not inside a block
                std::set<std::pair<int, int>> full;
                auto at = [](float x, float y) { return std::pair {static_cast<int>(std::lround(x)), static_cast<int>(std::floor(y / 5))}; };
                for (auto const& o : out) if (o.id == part::Block || o.id == part::Plank) for (float y = o.y - hitbox(o.id).h / 2 + 2.5f; y < o.y + hitbox(o.id).h / 2; y += 2.5f) full.insert(at(o.x, y));
                std::erase_if(out, [&](BuildObject const& o) { return o.id == lining && full.contains(at(o.x, o.y)); });
            }
            std::vector<int> useless;
            auto others = orbs;
            others.insert(others.end(), portals.begin(), portals.end());
            for (auto const& orb : strictOrbs) if (!needed(out, orb, others, states)) useless.push_back(orb.tick);
            commit(out);
            return useless;
        }

        // ---------------------------------------------------------------- wave
        struct Piece { int column, from, to; bool wide; };
        /// A floor of blocks, steep and wide slopes that never comes above `bound`, the highest it may be at
        /// every corner of the grid. Where `gentle` is false it follows the bound.
        static std::vector<Piece> terrain(std::vector<int> const& bound, std::vector<bool> const& gentle) {
            constexpr int kLow = -14, kHeights = 30;
            constexpr float kNever = 1e9f;
            struct Cell { float cost = kNever; int from = 0; bool wide = false; };
            int const n = static_cast<int>(bound.size()) - 1;
            std::vector<std::array<Cell, kHeights>> best(n + 1);
            best[0][bound[0] - kLow].cost = 0;
            for (int i = 0; i < n; ++i) {
                for (int h = 0; h < kHeights; ++h) {
                    if (best[i][h].cost >= kNever) continue;
                    auto go = [&](int to, int height, bool wide, float cost) {
                        if (height < 0 || height >= kHeights || height + kLow > bound[to]) return;
                        cost += best[i][h].cost + (bound[to] - height - kLow) * (gentle[to - 1] ? 0.35f : 4.f);
                        if (cost < best[to][height].cost) best[to][height] = {cost, h, wide};
                    };
                    bool const soft = gentle[i];
                    go(i + 1, h, false, soft ? 0.9f : 0.f);
                    for (int way : {-1, 1}) {
                        go(i + 1, h + way, false, soft ? 1.2f : 0.f);
                        if (soft && i + 2 <= n && gentle[i + 1] && 2 * (h + kLow) + way <= 2 * bound[i + 1]) go(i + 2, h + way, true, 0.f);
                    }
                }
            }
            int h = 0;
            for (int other = 1; other < kHeights; ++other) if (best[n][other].cost < best[n][h].cost) h = other;
            std::vector<Piece> out;
            for (int i = n; i > 0;) {
                auto const& cell = best[i][h];
                int const start = i - (cell.wide ? 2 : 1);
                out.push_back({start, cell.from + kLow, h + kLow, cell.wide});
                h = cell.from;
                i = start;
            }
            std::reverse(out.begin(), out.end());
            return out;
        }

        /// Zigzags over the corners of the grid, so the tunnel can be made of slopes.
        void wave(int start, int until) {
            // A small wave is twice as steep as the slopes. It can only be small when the level starts that way.
            if (m_state.mini) {
                Objects portal;
                put(portal, part::Normal, m_cursor + 2, 45);
                pass(portal, m_cursor + 2, m_state.dual, Mode::Wave);
                if (m_state.dead) return;
            }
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
            // Out of the air it dives to the floor first.
            int at = std::max(m_cursor + 2 + static_cast<int>(std::ceil((s.y - halfOf(s.mode, s.mini)) / kCell)), columnAt(tickStep(tick))), height = 0, first = at;
            std::vector<int> corners;
            while (s.x < at * kCell + 10 - half) hold(false);
            corners.push_back(0);
            bool rising = true;
            Rng rng(m_rng.next());
            int const unit = m_hard < 4 ? 4 : m_hard < 8 ? 2 : 1, wildest = m_hard < 8 ? 4 : m_hard < 9 ? 3 : 2;
            int wild = 1 + rng.below(wildest);
            auto goesOn = [&] {
                if (!m_air) return m_steps < until - 260 || !rising;
                return rising || !(m_steps > until + 300 ? height >= 2 : m_steps >= until - 100 && height >= 5);  // ends up high
            };
            while (goesOn()) {
                if (rng.chance(0.15f)) wild = 1 + rng.below(wildest);  // short zigzags or long lines
                int const most = rising ? 9 - height : std::max(1, height - 1), least = rising && height == 0 ? 2 : 1;
                struct Option { int tick, length; };
                std::vector<Option> options;
                for (int t = tick + unit; t <= tick + 14; t += unit) {
                    int length = columnAt(tickStep(t)) - at;
                    if (length >= least && length <= most) options.push_back({t, length});
                }
                int length;
                if (options.empty()) {
                    length = std::clamp(columnAt(tickStep(tick + unit)) - at, least, std::max(least, most));
                    tick = nextTick(startStep + static_cast<int>(((at + length) * kCell - startX) / speed) - 4, 1);
                } else {
                    auto pick = options[rng.below(std::min<int>(static_cast<int>(options.size()), wild + 1))];
                    if (!m_config.beat.hits.empty() && rng.chance(0.75f)) {
                        for (size_t i = 0; i < options.size() && i < static_cast<size_t>(wild) + 2; ++i) {
                            if (m_config.beat.hit(options[i].tick) > m_config.beat.hit(pick.tick) + 0.2f) pick = options[i];
                        }
                    }
                    length = pick.length;
                    tick = pick.tick;
                }
                for (int i = 0; i < length; ++i) corners.push_back(corners.back() + (rising ? 1 : -1));
                height = corners.back();
                at += length;
                double corner = rising ? at + height : height - at;
                while ((rising ? s.x + s.y : s.y - s.x) * (rising ? 1 : -1) < corner * kCell * (rising ? 1 : -1) - half * 2) hold(rising);
                rising = !rising;
            }
            int last = at;
            while (!m_air && (m_steps < until || !s.ground)) hold(false);
            m_cursor = static_cast<int>(std::ceil(s.x / kCell));
            while (s.x < m_cursor * kCell) hold(false);

            Objects out;
            int const rows = static_cast<int>(kFlyHeight / kCell), room = m_tune.waveRoom + (m_style.tunnel ? 0 : 1);
            bool const loose = !m_style.tunnel && m_hard < 5;  // open pieces in between
            if (!s.dual && on(part::Slope)) {
                int const n = last - first;
                // Parts with wide slopes take turns with parts that are steep all the way.
                std::vector<bool> gentle(n);
                bool soft = rng.chance(0.6f);
                bool const wide = m_hard < 4;  // wide ones are for easy levels
                for (int i = 0; i < n; soft = !soft) for (int length = 10 + rng.below(soft ? 14 : 8); length > 0 && i < n; --length) gentle[i++] = soft && wide;
                std::vector<int> under, over;  // upside down for the ceiling
                for (int corner : corners) under.push_back(corner - room), over.push_back(-corner - room);
                under.resize(n + 1), over.resize(n + 1);
                for (bool top : {false, true}) {
                    for (auto const& p : terrain(top ? over : under, gentle)) {
                        int const c = first + p.column, low = std::min(p.from, p.to), width = p.wide ? 2 : 1;
                        if ((loose && (c / 6) % 3 == 2) || (top && c < first + 3)) continue;
                        float const push = (top ? -low >= rows : low < 1) ? 0.f : (top ? -1 : 1) * kSqueeze[m_hard];
                        for (int i = 0; i < width; ++i) {
                            if (top) for (int row = -low; row < rows; ++row) put(out, part::Block, c + i, (row + 0.5f) * kCell + push);
                            else for (int row = 0; row < low; ++row) put(out, part::Block, c + i, (row + 0.5f) * kCell + push);
                            // No slit along the floor and the ceiling
                            if (push) put(out, part::Block, c + i, (top ? rows - 0.5f : 0.5f) * kCell);
                        }
                        float const y = (top ? -low - 0.5f : low + 0.5f) * kCell + push;
                        if (p.from == p.to || y < 0 || y > rows * kCell) continue;
                        if (p.wide) out.push_back({part::SlopeWide, (c + 1) * kCell, y, top, p.to < p.from});
                        else put(out, part::Slope, c, y, top, p.to < p.from);
                    }
                }
                commit(out);
                return;
            }
            for (int c = first; c < last; ++c) {
                int a = corners[c - first], b = corners[c - first + 1], low = std::min(a, b), high = std::max(a, b);
                if (s.dual) low = std::min(low, rows - high), high = rows - low;
                int floor = low - room, ceiling = high + room;
                if (loose && (c / 6) % 3 == 2) continue;
                for (int row = 0; row < floor; ++row) put(out, part::Block, c, (row + 0.5f) * kCell);
                if (floor >= 0 && !s.dual && on(part::Slope)) put(out, part::Slope, c, (floor + 0.5f) * kCell, false, b < a);
                if (c < first + 3) continue;
                for (int row = ceiling; row < rows; ++row) put(out, part::Block, c, (row + 0.5f) * kCell);
                if (ceiling <= rows && !s.dual && on(part::Slope)) put(out, part::Slope, c, (ceiling - 0.5f) * kCell, true, b > a);
            }
            commit(out);
        }

        // ---------------------------------------------------------------- portals
        Mode gate(Mode current, int bar) {
            // Every way of playing gets its turn before one comes back.
            Mode next = current;
            for (int round = 0; round < 2; ++round) {
                std::vector<Mode> options;
                for (auto mode : m_bag) if (mode != current) options.push_back(mode);
                if (!options.empty()) {
                    next = options[m_rng.below(static_cast<int>(options.size()))];
                    m_bag.erase(std::find(m_bag.begin(), m_bag.end(), next));
                    break;
                }
                m_bag.clear();
                for (int i = 0; i < kModeCount; ++i) if (m_config.modes[i]) m_bag.insert(m_bag.end(), m_hard < 9 ? 1 : kTurns[i], static_cast<Mode>(i));
            }
            int speed = m_state.speed;
            if (m_config.speedChanges) {
                int total = 0;
                auto chances = m_tune.speeds;
                for (int i = 0; i < 5; ++i) total += on(part::Speeds[i], next) ? chances[i] : chances[i] = 0;
                if (total) {
                    int pick = m_rng.below(total);
                    speed = 0;
                    while (pick >= chances[speed]) pick -= chances[speed++];
                } else for (int i = 0; i < 5; ++i) if (on(part::Speeds[i], next)) speed = i;  // only one this difficulty never takes
                if (total && m_config.tempo && m_config.beat.found()) speed = tempoSpeed(m_config.beat, bar, chances, m_rng.range(-0.5f, 0.5f) * (m_hard >= 8 ? 2 : 1));
                else {
                // Loud parts of the song are faster than quiet ones.
                auto const& energy = m_config.beat.energy;
                if (bar < static_cast<int>(energy.size())) {
                    float mean = 0;
                    for (float e : energy) mean += e / energy.size();
                    if (energy[bar] > mean * 1.08f && speed == 4 && on(part::Speeds[0], next)) speed = 0;
                    if (energy[bar] < mean * 0.85f && speed > 0 && speed < 4 && on(part::Speeds[speed - 1], next)) --speed;
                }
                }
            }
            bool const mini = next != Mode::Wave && on(part::Mini, next) && m_rng.chance((m_hard < 8 ? 0.12f : 0.3f) + m_tune.special * 0.3f);
            // Straight through the portal in the air: somebody who flies does that already, the others jump into it.
            bool const jumper = m_state.mode == Mode::Cube || m_state.mode == Mode::Robot || (m_state.mode == Mode::Ball && on(part::GravityDown, current) && on(part::GravityDown, next));
            bool const two = !m_noDual && next != Mode::Spider && next != Mode::Wave && on(part::Dual, next) && m_rng.chance(0.05f + m_tune.special * 0.3f);
            bool const leaps = m_config.smooth && !m_state.dual && !m_state.flipped && (!m_state.ground || (jumper && next != current && !two));
            bool const dual = two && !leaps;
            bool const wasDual = m_state.dual;
            std::vector<int> portals;
            if (mini != m_state.mini) portals.push_back(mini ? part::Mini : part::Normal);
            bool const mirrors = on(part::Mirror, next);
            if (mirrors ? m_rng.chance(m_mirrored ? 0.6f : 0.12f) : m_mirrored) portals.push_back(std::exchange(m_mirrored, !m_mirrored) ? part::MirrorEnd : part::Mirror);
            // The last one; the speed is inside it, so nobody can have the one without the other.
            // Somebody who already has this form does not need it: it only moves the camera. After two players it puts the ceiling back.
            bool const same = next == current && !wasDual;
            if (!same) portals.push_back(part::Modes[static_cast<size_t>(next)]);
            bool const faster = speed != m_state.speed;
            // Somebody can come out of these upside down with other clicks than the builder made.
            bool const turns = (current == Mode::Ball || current == Mode::Spider || current == Mode::Swing) && on(part::GravityDown);
            if (portals.empty() && !faster && !dual) return next;
            if (leaps) return leap(portals, same, faster ? speed : -1, bar, next);

            constexpr int apart = 3;
            int const n = std::max(1, static_cast<int>(portals.size())), tail = dual ? apart : 0;
            // Room to fall from the ceiling to the floor before the wall, and for two players to become one
            std::vector<float> heights;  // from the floor to the ceiling
            for (float y = 45, top = ceilingOf(current, false); y < top + 1; y += 75) heights.push_back(std::min(y, top - 30));
            int fall = 0;
            if (turns) {
                Objects only;
                for (float y : heights) only.push_back({part::GravityDown, 0, y});
                Simulator sim(only);
                auto wrong = m_state;
                wrong.dual = wrong.down = false;
                wrong.flipped = wrong.ground = true;
                wrong.v = 0;
                wrong.x = -60;
                wrong.y = ceilingOf(current, false) - halfOf(current, wrong.mini);
                for (int i = 0; i < 900 && (wrong.flipped || !wrong.ground); ++i) sim.step(wrong, false);
                fall = static_cast<int>(std::ceil(wrong.x / kCell)) + 2;
            }
            int const before = fall + (wasDual ? 4 : 0) + 2;
            if (m_config.space < 0.05f) {
                // Straight into the next form: everything in one place and from the floor to the ceiling
                int const c = m_cursor + 1;
                Objects out;
                std::vector<float> all = heights;
                for (float y = all.empty() ? 45 : all.back() + 75; y < 340; y += 75) all.push_back(y);
                for (float y : all) {
                    for (int id : portals) {
                        put(out, id, c, y);
                        out.back().look = !same && id == part::Modes[static_cast<size_t>(next)];
                    }
                    if (faster) put(out, part::Speeds[speed], c, y);
                    if (turns) put(out, part::GravityDown, c, y);
                }
                // The game lays the floor and the ceiling around the portal of the form that is touched, so a high one
                // would lift them away from the blocks. One tall portal low down works at every height instead.
                if (!same) {
                    constexpr float middle = 105, reach = 240;
                    int const id = part::Modes[static_cast<size_t>(next)];
                    put(out, id, c, middle);
                    out.back().tall = 2 * reach / hitbox(id).h;
                    out.back().hidden = true;
                }
                if (wasDual) put(out, part::DualEnd, c, 45);
                if (dual) put(out, part::Dual, c + 2, 45);
                return pass(out, c + (dual ? 2 : 0), wasDual, next);
            }
            double way = (barStep(bar) - m_steps) * dx() + 32;
            int last = static_cast<int>(std::lround((m_state.x + way) / kCell - 0.5));
            last = std::max(last, m_cursor + before + (n - 1) * apart);
            int const first = last - (n - 1) * apart;
            Objects out;
            if (wasDual) put(out, part::DualEnd, first - 4 - (turns ? fall : 0), 45);
            // These do nothing for who is the right way up.
            if (turns) for (float y : heights) put(out, part::GravityDown, first - fall, y);
            for (size_t i = 0; i < portals.size(); ++i) put(out, portals[i], first + static_cast<int>(i) * apart, 45);
            if (faster) for (float y : {30.f, 62.f}) put(out, part::Speeds[speed], last, y);
            if (dual) put(out, part::Dual, last + tail, 45);
            // One wall above all of them, so none can be missed
            for (int k = first - 1; k <= last + tail + 1; ++k) for (int r = 3; r < 10; ++r) put(out, part::Block, k, (r + 0.5f) * kCell);
            return pass(out, last + tail, wasDual, next);
        }

        /// Into the next form in the air. All portals are in one opening of a wall, on the path of the player.
        Mode leap(std::vector<int> portals, bool same, int speed, int bar, Mode next) {
            auto& s = m_state;
            bool const jump = s.ground, ball = s.mode == Mode::Ball;
            int const wait = jump ? std::max(4, barStep(bar) - m_steps - 42) : 0, hold = s.mode == Mode::Robot ? 36 : 6;
            if (ball) portals.insert(portals.end() - (same ? 0 : 1), part::GravityDown);  // it is on its way to the ceiling
            int const n = static_cast<int>(portals.size());
            int const c = std::max(m_cursor + 3, static_cast<int>(std::lround((s.x + (jump ? wait + 40 : barStep(bar) - m_steps) * dx()) / kCell - 0.5)));
            int const column = jump ? c : std::min(c, m_cursor + 4);
            float const middle = (column + 0.5f) * kCell;
            auto button = [&](int i) { return jump && i >= wait && i < wait + hold; };

            // What can be seen is where the player is. What works is as high as the level, so nobody can miss it, and low
            // enough that the game does not lift the floor and the ceiling.
            auto build = [&](float y) {
                Objects out;
                auto add = [&](int id, float x) {
                    constexpr float centre = 105, reach = 240;
                    out.push_back({id, x, y});
                    out.back().look = true;
                    out.push_back({id, x, centre});
                    out.back().tall = 2 * reach / hitbox(id).h;
                    out.back().hidden = true;
                };
                for (int i = 0; i < n; ++i) add(portals[i], middle - 22.f * static_cast<float>(n - 1 - i));
                if (speed >= 0) add(part::Speeds[speed], middle);
                return out;
            };
            auto flies = [](Mode mode) { return mode == Mode::Ship || mode == Mode::Ufo || mode == Mode::Swing || mode == Mode::Wave; };
            auto done = [&](Simulator::State const& t) { return t.x >= (column + 2) * kCell && (t.ground || flies(t.mode)); };
            std::vector<Sample> path;
            {
                auto const sim = world(build(middle));
                auto t = s;
                for (int i = 0; i < 4000 && !t.dead && !done(t); ++i) sim.step(t, button(i)), path.push_back({static_cast<float>(t.x), static_cast<float>(t.y)});
            }
            float height = 45, low = 1e9f, high = -1e9f;
            for (auto const& p : path) {
                if (p.x <= middle) height = p.y;
                if (p.x > (column - 1) * kCell - 16 && p.x < (column + 2) * kCell + 16) low = std::min(low, p.y), high = std::max(high, p.y);
            }
            auto out = build(std::clamp(std::round(height), 45.f, 255.f));
            float const room = 15 + (m_hard < 5 ? 45.f : m_hard < 8 ? 34.f : 26.f);
            for (int k = column - 1; k <= column + 1; ++k) for (int r = 0; r < 10; ++r) {
                float const y = (r + 0.5f) * kCell;
                if (y + 15 < low - room || y - 15 > high + room) put(out, part::Block, k, y);
            }
            auto const sim = world(out);
            auto step = [&](bool down) {
                if (down != s.down) m_result.solution.push_back({static_cast<float>(s.x), down});
                sim.step(s, down);
                ++m_steps;
            };
            for (int i = 0; i < 4000 && !s.dead && !done(s); ++i) step(button(i));
            m_cursor = static_cast<int>(std::ceil(s.x / kCell));
            while (s.x < m_cursor * kCell && !s.dead) step(false);
            for (auto const& o : out) {
                m_result.objects.push_back(o);
                if (o.id != part::Block && !o.look) ++m_used[o.id];
            }
            return next;
        }

        /// Puts the portals down and goes through them.
        Mode pass(Objects const& out, int last, bool wasDual, Mode next) {
            m_state.dual = false;  // the portals are for both players, but stand there only once
            auto sim = world(out);
            m_state.dual = wasDual;
            if (m_state.down) m_result.solution.push_back({static_cast<float>(m_state.x), false});
            auto& s = m_state;
            // Something that became smaller comes down first.
            // And two players are not ready before each of them is on a side.
            Simulator::State twin;
            bool two = false;
            for (int guard = 0; guard < 4000 && !s.dead && (s.x < (last + 2) * kCell || (!s.ground && s.mode != Mode::Wave) || (two && !twin.dead && !twin.ground)); ++guard) {
                sim.step(s, false), ++m_steps;
                if (two) sim.step(twin, false);
                if (s.dual && !two && s.x > (last - 2) * kCell) twin = s, twin.flipped = !s.flipped, twin.ground = false, two = true;
            }
            m_cursor = static_cast<int>(std::ceil(s.x / kCell));
            while (s.x < m_cursor * kCell && !s.dead) sim.step(s, false), ++m_steps;
            for (auto const& o : out) {
                m_result.objects.push_back(o);
                if (o.id != part::Block) ++m_used[o.id];
            }
            return next;
        }

        /// Plays the finished level from the start with the recorded clicks, with both players.
        void verify() {
            Simulator sim(m_result.objects);
            auto s = firstState(), twin = s;
            bool two = false;
            size_t next = 0;
            auto const& plan = m_result.solution;
            double off = 0;
            int steps = 0, presses = 0;
            while (s.x < m_result.endX && !s.dead && !(two && twin.dead)) {
                bool down = s.down;
                while (next < plan.size() && plan[next].x <= s.x + 0.01f) down = plan[next++].down;
                if (down && !s.down) {
                    int tick = nextTick(steps, 1);
                    off += std::min(tickStep(tick) - steps, steps - tickStep(tick - 1)) / 240.0;
                    ++presses;
                }
                sim.step(s, down);
                if (two) sim.step(twin, down);
                if (s.dual && !two) twin = s, twin.flipped = !s.flipped, twin.ground = false, two = true;
                if (!s.dual) two = false;
                ++steps;
            }
            m_result.offBeat = static_cast<float>(off / std::max(1, presses));
            m_result.verified = !s.dead && !(two && twin.dead) && s.x >= m_result.endX;
            m_result.failedAt = m_result.verified ? 0 : static_cast<float>(s.x);
        }
    };
}

    /// Who keeps holding after a dash orb would go on for ever. Behind the end of every dash a block stops it.
    static void addDashStops(BuildResult& level, BuildConfig const& config) {
        Simulator const sim(level.objects);
        auto s = startOf(config);
        struct Dash { float from = 0, to = 0, y = 0, slope = 0; float top = 0; };
        std::vector<Dash> dashes;
        size_t next = 0;
        bool down = false;
        while (s.x < level.endX && !s.dead) {
            while (next < level.solution.size() && level.solution[next].x <= s.x + 0.01f) down = level.solution[next++].down;
            bool const before = s.dash;
            sim.step(s, down);
            if (s.dash && !before) dashes.push_back({static_cast<float>(s.x)});
            if (s.dash) {
                auto& d = dashes.back();
                d.to = static_cast<float>(s.x), d.y = static_cast<float>(s.y), d.slope = static_cast<float>(s.dashSlope), d.top = s.dual ? ceilingOf(s.mode, true) : 0;
            }
        }
        for (size_t i = 0; i < dashes.size(); ++i) {
            auto const& d = dashes[i];
            float const x = d.to + 42;  // the first step after it is let go on time is free
            if (i + 1 < dashes.size() && dashes[i + 1].from < x + 35) continue;
            for (bool twin : {false, true}) {
                if (twin && d.top <= 0) continue;
                float const middle = d.y + d.slope * 42;
                for (float y : {middle - 30, middle, middle + 30}) {
                    if (y >= 0 && y <= 330) level.objects.push_back({part::DashStop, x, twin ? std::max(0.f, d.top - y) : y});
                }
            }
        }
    }

    /// Coins on ways of their own: a narrow tunnel beside the normal one, or a chain of orbs past spikes. Both leave
    /// the normal way and come back to it, and are played in the simulator. The normal way stays exactly as it was.
    class CoinRoutes {
    public:
        CoinRoutes(BuildResult& level, BuildConfig const& config) : m_level(level), m_config(config), m_rng(Rng(config.seed).fork(0xC014)) {
            m_hard = static_cast<int>(config.difficulty);
            m_room = kTuning[config.rising ? std::max(0, m_hard - 3) : m_hard].ship;
            Simulator const sim(level.objects);
            auto s = startOf(config);
            size_t next = 0;
            bool down = false;
            while (s.x < level.endX && !s.dead) {
                while (next < level.solution.size() && level.solution[next].x <= s.x + 0.01f) down = level.solution[next++].down;
                m_main.push_back(s);
                m_down.push_back(down);
                sim.step(s, down);
            }
            m_size = static_cast<int>(m_main.size());
            sort();
        }

        void run() {
            for (int i = 0; i < 3 && !m_config.stopped(); ++i) {
                int const from = static_cast<int>(m_size * (0.08f + 0.29f * i)), to = static_cast<int>(m_size * (0.08f + 0.29f * (i + 1)));
                if (!search(from, to, 400)) search(static_cast<int>(m_size * 0.05f), static_cast<int>(m_size * 0.97f), 4000);
            }
        }

    private:
        BuildResult& m_level;
        BuildConfig const& m_config;
        Rng m_rng;
        int m_hard = 0, m_size = 0;
        float m_room = 0;
        bool m_picky = true;  // only takes a way that is difficult enough
        std::vector<Simulator::State> m_main;  // before every step of the normal way
        std::vector<char> m_down;

        static constexpr bool solid(int id) { return id == part::Block || id == part::Plank; }
        static constexpr bool wall(int id) {
            return solid(id) || id == part::Spike || id == part::Pit || id == part::SmallSpike || id == part::MiniSpike || id == part::Slope || id == part::SlopeWide;
        }
        static bool thrower(int id) {
            for (int other : {35, 36, 67, 84, 140, 141, 1022, 1330, 1332, 1333, 1704, 1751, 3004, 3005}) if (id == other) return true;
            return false;
        }
        static bool quiet(int id) { return wall(id) || id == part::DashStop || id == part::Coin; }
        bool allowed(int id, Mode mode) const { return !m_config.off.contains(id) && !m_config.offIn[static_cast<size_t>(mode)].contains(id); }

        void sort() { std::stable_sort(m_level.objects.begin(), m_level.objects.end(), [](auto const& a, auto const& b) { return a.x < b.x; }); }
        Objects between(double from, double to) const {
            auto first = std::lower_bound(m_level.objects.begin(), m_level.objects.end(), from, [](auto const& o, double x) { return o.x < x; });
            auto last = std::lower_bound(first, m_level.objects.end(), to, [](auto const& o, double x) { return o.x < x; });
            return {first, last};
        }
        int stepAt(double x) const {
            auto it = std::lower_bound(m_main.begin(), m_main.end(), x, [](auto const& s, double x) { return s.x < x; });
            return std::clamp(static_cast<int>(it - m_main.begin()), 0, m_size - 1);
        }

        /// Does something of this size stay this far away from the normal way?
        bool offMain(double x, double y, double hw, double hh, double room) const {
            for (int i = stepAt(x - hw - 24); i < m_size && m_main[i].x < x + hw + 24; ++i) if (std::abs(m_main[i].y - y) < hh + room) return false;
            return true;
        }

        /// The normal way ends the same, and who clicks a little early or late gets as far as before.
        bool mainFine(Simulator const& before, Simulator const& after, BuildObject const& coin, int from, int to) const {
            auto play = [&](Simulator const& sim, int late) {
                auto s = m_main[from];
                for (int i = from; i < to && !s.dead; ++i) sim.step(s, m_down[std::clamp(i - late, 0, m_size - 1)]);
                return s;
            };
            auto const s = play(after, 0);
            auto const& goal = m_main[to];
            if (s.dead || std::abs(s.y - goal.y) > 1e-6 || std::abs(s.v - goal.v) > 1e-6 || s.flipped != goal.flipped || s.mode != goal.mode) return false;
            for (int late : {-18, -10, -5, -2, 2, 5, 10, 18}) if (!play(before, late).dead && play(after, late).dead) return false;
            // Nobody is made to take the coin: many players, who each make other mistakes with every click, notice nothing of
            // the detour. Walls beside a tunnel may stop a few of those who fly.
            bool const flies = m_main[from].mode == Mode::Ship || m_main[from].mode == Mode::Ufo || m_main[from].mode == Mode::Swing || m_main[from].mode == Mode::Wave;
            Rng dice(static_cast<uint64_t>(from) * 977 + 5);
            int fine = 0, lost = 0;
            for (int player = 0; player < 60; ++player) {
                int const most = 2 + player % 9;
                auto a = m_main[from], b = a;
                int late = 0;
                bool took = false;
                for (int i = from; i < to && !a.dead; ++i) {
                    if (i > from && m_down[i] != m_down[i - 1]) late = dice.below(2 * most + 1) - most;
                    bool const down = m_down[std::clamp(i - late, 0, m_size - 1)];
                    before.step(a, down), after.step(b, down);
                    float const reach = 20 + halfOf(b.mode, b.mini);
                    took |= std::abs(b.x - coin.x) < reach && std::abs(b.y - coin.y) < reach;
                }
                if (a.dead) continue;
                ++fine;
                lost += took || b.dead || std::abs(a.y - b.y) > 1e-6;
            }
            return lost <= (flies ? fine / 15 : 0);
        }

        bool taken(double from, double to) const {
            for (auto const& d : m_level.detours) if (to > m_main[d.from].x - 300 && from < m_main[std::min(m_size - 1, d.from + static_cast<int>(d.downs.size()))].x + 300) return true;
            return false;
        }

        bool search(int from, int to, int tries) {
            for (int i = 0; i < tries && !m_config.stopped(); ++i) {
                m_picky = tries < 1000 || i < tries * 2 / 3;
                int const at = from + m_rng.below(std::max(1, to - from));
                if (at < 60 || at + 700 >= m_size || m_main[at].dual || m_main[at].dash) continue;
                switch (m_main[at].mode) {
                    case Mode::Ship: case Mode::Ufo: case Mode::Swing: case Mode::Wave: if (tunnel(at)) return true; break;
                    case Mode::Cube: case Mode::Robot: case Mode::Ball: if (chain(at)) return true; break;
                    default: break;
                }
            }
            return false;
        }

        /// The same form, size and speed all the time
        bool steady(int from, int to) const {
            auto const& a = m_main[from];
            for (int i = from; i <= to; i += 4) {
                auto const& s = m_main[i];
                if (s.mode != a.mode || s.speed != a.speed || s.mini != a.mini || s.dual) return false;
            }
            return true;
        }

        void accept(Objects const& part, double from, double to, BuildObject const& coin, int start, std::vector<char> downs, bool joins) {
            std::erase_if(m_level.objects, [&](auto const& o) { return o.x >= from && o.x < to; });
            m_level.objects.insert(m_level.objects.end(), part.begin(), part.end());
            m_level.objects.push_back(coin);
            sort();
            m_level.detours.push_back({start, std::move(downs), coin.x, coin.y, joins});
        }

        /// How far the walls of a detour are from the middle of the player
        float tight(Mode mode, bool mini) const {
            float const half = halfOf(mode, mini);
            // More difficult than the normal way of a demon, which is made of slopes
            constexpr std::array<float, 5> wave {8, 6, 5, 4, 3};
            if (mode == Mode::Wave && m_hard >= 5) return half + wave[m_hard - 5] * (mini ? 1.4f : 1.f);
            return std::max(half + 5, kTuning[std::min(9, std::max(m_hard, 3) + 3)].ship * 0.8f);
        }

        /// Puts spikes where somebody comes who is a little early or late. Is it difficult enough after that?
        template <class F>
        bool narrow(Objects& part, Simulator::State const& start, std::vector<char> const& downs, BuildObject const& coin, F&& lies) const {
            constexpr std::array<int, kDifficultyCount> most {10, 9, 8, 7, 6, 6, 5, 5, 4, 4};  // steps too early or too late
            int const limit = most[m_hard], size = static_cast<int>(downs.size());
            float const half = halfOf(start.mode, start.mini);
            auto play = [&](Simulator const& sim, int late, std::vector<Simulator::State>* way) {
                auto s = start;
                for (int i = 0; i < size; ++i) {
                    sim.step(s, downs[std::clamp(i - late, 0, size - 1)]);
                    if (s.dead) return false;
                    if (way) way->push_back(s);
                    if (std::abs(s.x - coin.x) < 20 + half && std::abs(s.y - coin.y) < 20 + half) return true;
                }
                return false;
            };
            std::vector<Simulator::State> right;
            play(Simulator(part), 0, &right);
            for (int side : {-1, 1}) for (int round = 0; round < 4; ++round) {
                std::vector<Simulator::State> wrong;
                int late = 0;
                {
                    Simulator const now(part);
                    for (int k = limit + 1; k <= 30 && !late; ++k) {
                        wrong.clear();
                        if (play(now, side * k, &wrong)) late = side * k;
                    }
                }
                if (!late) break;
                std::vector<std::pair<double, size_t>> places;
                for (size_t i = 0; i < std::min(right.size(), wrong.size()); i += 3) {
                    double const off = std::abs(wrong[i].y - right[i].y);
                    if (off > 2.5) places.push_back({-off, i});
                }
                std::sort(places.begin(), places.end());
                bool found = false;
                for (size_t n = 0; n < places.size() && n < 24 && !found; ++n) {
                    auto const& good = right[places[n].second];
                    int const way = wrong[places[n].second].y > good.y ? 1 : -1;
                    for (double more : {1.5, 4.0, 8.0}) {
                        double const y = good.y + way * (half + 6 + more);
                        if (!lies(good.x, y, 3, 6)) continue;
                        part.push_back({part::Spike, static_cast<float>(good.x), static_cast<float>(y), way > 0});
                        Simulator const now(part);
                        found = play(now, 0, nullptr) && play(now, -2, nullptr) && play(now, 2, nullptr) && !play(now, late, nullptr);
                        if (found) break;
                        part.pop_back();
                    }
                }
                if (!found) break;
            }
            Simulator const now(part);
            int count = 0;
            for (int k = limit + 1; k <= 30; ++k) count += play(now, k, nullptr) + play(now, -k, nullptr);
            return count <= 4;
        }

        // ------------------------------------------------------------ a tunnel beside the normal one
        bool tunnel(int from) {
            constexpr int out = 150, stay = 120, all = 2 * out + stay + 60;
            int const to = from + all;
            if (to + 40 >= m_size || !steady(from - 20, to + 20)) return false;
            auto const& start = m_main[from];
            double const x0 = start.x, x1 = m_main[to].x;
            if (taken(x0, x1)) return false;
            double const left = x0 - 400, right = x1 + 700;
            auto const old = between(left, right);
            bool const strict = start.mode == Mode::Ship && !m_config.firework;
            for (auto const& o : old) {
                if (!quiet(o.id) && o.x > x0 - 90 && o.x < x1 + 90) return false;
                if (strict && thrower(o.id) && o.x > x0 - 370 && o.x < x1 + 370) return false;
            }
            // To the side with the most room
            float const half = halfOf(start.mode, start.mini), clear = tight(start.mode, start.mini), main = start.mode == Mode::Wave ? 40.f : m_room;
            double lowest = 1e9, highest = -1e9;
            for (int i = from + out; i < from + out + stay; ++i) lowest = std::min(lowest, m_main[i].y), highest = std::max(highest, m_main[i].y);
            double const bottom = half + 16, top = kFlyHeight - half - 16;
            bool const up = top - highest > lowest - bottom;
            double const target = up ? top : bottom, gap = up ? top - highest : lowest - bottom;
            if (gap < main + clear + 14) return false;

            std::vector<double> wish(all + 80);
            for (int i = 0; i < static_cast<int>(wish.size()); ++i) {
                double const w = std::clamp(std::min(i / double(out), (2 * out + stay - i) / double(out)), 0.0, 1.0), soft = w * w * (3 - 2 * w);
                double const y = m_main[std::min(m_size - 1, from + i)].y;
                wish[i] = y + (target - y) * soft;
            }
            // Flies along it in an empty level
            Simulator const empty {Objects {}};
            bool const hard = start.mode == Mode::Wave && m_hard >= 5;
            int const hold = hard ? 34 - 2 * m_hard : 16;
            auto s = start;
            std::vector<char> downs;
            std::vector<Simulator::State> path;
            auto cost = [&](auto&& self, Simulator::State const& at, int i, int depth) -> std::pair<double, bool> {
                std::pair<double, bool> best {1e18, false};
                for (bool down : {false, true}) {
                    auto t = at;
                    for (int k = 0; k < hold; ++k) empty.step(t, down);
                    int const j = std::min(i + hold, static_cast<int>(wish.size()) - 2);
                    double const off = t.y - wish[j], turn = t.v * 0.225 - (wish[j + 1] - wish[j]);
                    double c = off * off + (start.mode == Mode::Wave ? 0 : 60 * turn * turn) + (down != at.down ? 8 : 0);
                    if (t.y < half + 5 || t.y > kFlyHeight - half - 5) c += 4000;
                    if (depth > 1) c += self(self, t, j, depth - 1).first;
                    if (c < best.first) best = {c, down};
                }
                return best;
            };
            while (static_cast<int>(downs.size()) < all) {
                bool const down = cost(cost, s, static_cast<int>(downs.size()), 4).second;
                for (int k = 0; k < hold && static_cast<int>(downs.size()) < all; ++k) {
                    path.push_back(s);
                    downs.push_back(down);
                    empty.step(s, down);
                }
            }
            if (std::abs(s.y - m_main[to].y) > 20) return false;

            // Takes away what is in the way
            Objects part;
            auto hits = [&](double x, double y, double hw, double hh, double room) {
                for (auto const& p : path) if (std::abs(p.x - x) < hw + half + 2 && std::abs(p.y - y) < hh + room) return true;
                return false;
            };
            for (auto const& o : old) {
                auto const size = hitbox(o.id);
                if (wall(o.id) && hits(o.x, o.y, size.w / 2, size.h / 2, clear)) continue;
                part.push_back(o);
            }
            // And builds walls around it, where the normal way is not
            int const first = static_cast<int>(std::ceil(x0 / kCell)), last = static_cast<int>(std::floor(x1 / kCell));
            int divider = 0, open = 0, columns = 0;
            for (int c = first; c < last; ++c) {
                double const x = (c + 0.5) * kCell;
                double low = 1e9, high = -1e9;
                for (auto const& p : path) if (std::abs(p.x - x) < 15 + half) low = std::min(low, p.y), high = std::max(high, p.y);
                if (high < 0) continue;
                for (int side : {-1, 1}) {
                    double const edge = side < 0 ? low - clear : high + clear;
                    bool const counts = x > path[out].x && x < path[out + stay].x;
                    columns += counts;
                    if (edge <= 0 || edge >= kFlyHeight) continue;
                    open += counts;
                    for (int id : {part::Block, part::Plank}) {
                        double const hh = id == part::Block ? 15 : 7, y = edge + side * hh;
                        if (y < 0 || !offMain(x, y, 15, hh, main)) continue;
                        bool const there = std::any_of(part.begin(), part.end(), [&](auto const& o) { return wall(o.id) && std::abs(o.x - x) < 8 && std::abs(o.y - y) < 8; });
                        if (!there) part.push_back({id, static_cast<float>(x), static_cast<float>(y)});
                        open -= counts;
                        if ((side > 0) != up) ++divider;
                        break;
                    }
                }
            }
            if (divider < 3 || (hard && open * 5 > columns)) return false;  // open: no wall on that side
            auto const& middle = path[out + stay / 2];
            BuildObject const coin {part::Coin, static_cast<float>(middle.x), static_cast<float>(middle.y)};
            if (!offMain(coin.x, coin.y, 20, 20, half + 10)) return false;

            auto lies = [&](double x, double y, double hw = 15, double hh = 15) {
                if (y < 6 || y > kFlyHeight - 6 || !offMain(x, y, hw, hh, main) || (std::abs(coin.x - x) < 34 && std::abs(coin.y - y) < 34)) return false;
                for (auto const& p : path) if (std::abs(p.x - x) < hw + half + 1 && std::abs(p.y - y) < hh + half + 1) return false;
                return true;
            };
            if (!narrow(part, start, downs, coin, lies) && (m_picky || hard)) return false;
            Simulator const before(old), after(part);
            auto t = start;
            for (char down : downs) after.step(t, down);
            if (t.dead || std::abs(t.y - s.y) > 1e-6 || !Builder::passes(after, {t}, std::min<double>(x1 + 400, m_level.endX - 5))) return false;
            if (!mainFine(before, after, coin, std::max(0, from - 40), to + 35)) return false;
            accept(part, left, right, coin, from, std::move(downs), false);
            return true;
        }

        // ------------------------------------------------------------ a chain of orbs
        /// Plays on until the normal way is reached again, and returns the clicks for it.
        bool rejoin(Simulator const& sim, Simulator::State const& from, int at, std::vector<char>& downs) const {
            struct Node { Simulator::State s; int parent; char down; int steps; };
            std::vector<Node> nodes {{from, -1, 0, 0}};
            std::vector<int> layer {0};
            for (int depth = 0; depth < 36 && !layer.empty(); ++depth) {
                std::set<std::tuple<int, int, bool, bool, bool>> seen;
                std::vector<int> next;
                for (int n : layer) for (char down : {char(0), char(1)}) {
                    auto t = nodes[n].s;
                    for (int i = 1; i <= 10; ++i) {
                        int const step = at + depth * 10 + i;
                        if (step >= m_size - 10) return false;
                        sim.step(t, down);
                        if (t.dead) break;
                        auto const& m = m_main[step];
                        if (t.ground && m.ground && !t.dash && t.boost == m.boost && t.ramp == m.ramp && t.down == m.down && t.flipped == m.flipped && t.mode == m.mode && t.mini == m.mini && t.speed == m.speed && std::abs(t.y - m.y) < 1e-6 && std::abs(t.v - m.v) < 1e-6) {
                            std::vector<std::pair<char, int>> way {{down, i}};
                            for (int k = n; nodes[k].parent >= 0; k = nodes[k].parent) way.push_back({nodes[k].down, 10});
                            for (size_t k = way.size(); k-- > 0;) downs.insert(downs.end(), way[k].second, way[k].first);
                            return true;
                        }
                    }
                    if (t.dead || next.size() > 160) continue;
                    if (!seen.emplace(static_cast<int>(std::floor(t.y)), static_cast<int>(std::floor(t.v * 2)), t.ground, t.flipped, t.down).second) continue;
                    nodes.push_back({t, n, down, 10});
                    next.push_back(static_cast<int>(nodes.size()) - 1);
                }
                layer = std::move(next);
            }
            return false;
        }

        bool chain(int click) {
            int const from = click - 10;
            for (int i = from; i <= click; ++i) if (m_main[i].ground || m_main[i].flipped || m_main[i].dash || m_main[i].boost) return false;
            if (!steady(from, click + 250)) return false;
            auto const& start = m_main[from];
            double const x0 = start.x, reach = x0 + 900 * Simulator::stepX(start.speed);
            if (taken(x0, x0 + 400 * Simulator::stepX(start.speed))) return false;
            std::vector<int> kinds;
            for (int id : {part::OrbYellow, part::OrbPink, part::OrbRed}) if (allowed(id, start.mode)) kinds.push_back(id);
            if (kinds.empty()) return false;
            double const left = x0 - 300, right = reach;
            auto const old = between(left, right);
            float const half = halfOf(start.mode, start.mini), ceiling = ceilingOf(start.mode, false);
            double const roof = ceiling > 0 ? ceiling - half - 8 : 315;
            for (int attempt = 0; attempt < 6; ++attempt) {
                int const count = std::max(2, 2 + (m_hard >= 5) + (m_hard >= 8) - attempt / 3);
                auto part = old;
                Objects orbs;
                auto s = start;
                std::vector<char> downs;
                std::vector<Simulator::State> path;
                auto go = [&](Simulator const& sim, int steps, bool down) {
                    for (int i = 0; i < steps && !s.dead; ++i) {
                        path.push_back(s);
                        downs.push_back(down);
                        sim.step(s, down);
                        if (s.y > roof || s.ground) return false;
                    }
                    return !s.dead;
                };
                bool fine = go(Simulator(part), 10, false);
                for (int i = 0; fine && i < count; ++i) {
                    BuildObject const orb {kinds[m_rng.below(static_cast<int>(kinds.size()))], static_cast<float>(s.x + m_rng.range(0, 8)), static_cast<float>(s.y + m_rng.range(-4, 8))};
                    fine = orb.y > 30 && std::none_of(part.begin(), part.end(), [&](auto const& o) {
                        auto const size = hitbox(o.id);
                        bool const far = thrower(o.id) || !quiet(o.id);
                        return std::abs(o.x - orb.x) < (far ? 44 : size.w / 2 + 18) && std::abs(o.y - orb.y) < (far ? size.h / 2 + 40 : size.h / 2 + 18);
                    });
                    // Nobody on the normal way clicks or holds near it.
                    for (int k = std::max(0, stepAt(orb.x - 34) - 3), end = std::min(m_size, stepAt(orb.x + 34) + 3); fine && k < end; ++k) {
                        if (m_down[k] && std::abs(m_main[k].y - orb.y) < 18 + half + 6) fine = false;
                    }
                    if (!fine) break;
                    orbs.push_back(orb);
                    part.push_back(orb);
                    Simulator const sim(part);
                    double const v = s.v;
                    fine = go(sim, 6, true) && s.v > v;  // it did something
                    if (fine && i + 1 < count) fine = go(sim, std::max(static_cast<int>(40 / Simulator::stepX(s.speed)), 24) + m_rng.below(46), false);
                }
                if (!fine) continue;
                Simulator const sim(part);
                // The coin is at the highest point behind the last orb.
                for (int i = 0; fine && i < 90 && s.v > 0; ++i) fine = go(sim, 1, false);
                if (!fine) continue;
                BuildObject const coin {part::Coin, static_cast<float>(s.x), static_cast<float>(s.y)};
                if (!offMain(coin.x, coin.y, 20, 20, half + 14)) continue;
                if (std::any_of(part.begin(), part.end(), [&](auto const& o) { auto const size = hitbox(o.id); return std::abs(o.x - coin.x) < size.w / 2 + 20 && std::abs(o.y - coin.y) < size.h / 2 + 20; })) continue;
                size_t const air = path.size();
                if (!rejoin(sim, s, from + static_cast<int>(downs.size()), downs)) continue;
                path.clear();
                s = start;
                for (char down : downs) path.push_back(s), sim.step(s, down);
                int const to = from + static_cast<int>(downs.size());
                if (s.dead || to + 40 >= m_size || m_main[to].x > right - 150 || taken(x0, m_main[to].x)) continue;

                // Others can come to a portal in another way, even upside down, so it stays free around those.
                if (std::any_of(old.begin(), old.end(), [&](auto const& o) { return !quiet(o.id) && !thrower(o.id) && o.x > x0 - 90 && o.x < m_main[to].x + 120; })) continue;

                // Spikes above and below it, until it comes down again
                double const gap = half + 2 + std::max(5.0, 14.0 - m_hard);
                auto const bare = part;
                int placed = 0;
                int const firstColumn = static_cast<int>(std::floor(path[10].x / kCell)) + 1, lastColumn = static_cast<int>(std::floor(path[std::min(path.size() - 1, air + 30)].x / kCell));
                auto lies = [&](double x, double y, double hw = 15, double hh = 15) {  // a free place for a block
                    if (y < 15 || y > 345 || !offMain(x, y, 15, 15, half + 20)) return false;
                    for (auto const& o : bare) {
                        auto const size = hitbox(o.id);
                        if (std::abs(o.x - x) < size.w / 2 + 14 && std::abs(o.y - y) < size.h / 2 + 14) return false;
                    }
                    if (std::abs(coin.x - x) < 34 && std::abs(coin.y - y) < 34) return false;
                    for (auto const& p : path) if (std::abs(p.x - x) < hw + half + 1 && std::abs(p.y - y) < hh + half + 1) return false;
                    return true;
                };
                for (int c = firstColumn; c <= lastColumn; ++c) {
                    double const x = (c + 0.5) * kCell;
                    double low = 1e9, high = -1e9;
                    for (size_t i = 10; i < path.size(); ++i) if (std::abs(path[i].x - x) < 3 + half) low = std::min(low, path[i].y), high = std::max(high, path[i].y);
                    if (high < 0) continue;
                    for (int side : {-1, 1}) {
                        double const spike = side < 0 ? low - gap - 6 : high + gap + 6;
                        if (!lies(x, spike, 3, 6)) continue;
                        size_t const mark = part.size();
                        part.push_back({part::Spike, static_cast<float>(x), static_cast<float>(spike), side > 0});
                        if (lies(x, spike + side * 30)) part.push_back({part::Block, static_cast<float>(x), static_cast<float>(spike + side * 30)});
                        // Only when it does not touch the detour itself
                        auto t = start;
                        Simulator const now(part);
                        for (size_t i = 0; i < downs.size() && !t.dead; ++i) now.step(t, downs[i]);
                        if (t.dead) part.resize(mark);
                        else ++placed;
                    }
                }
                if (placed < 2) continue;
                if (!narrow(part, start, downs, coin, lies) && m_picky) continue;
                Simulator const before(old), after(part);
                auto t = start;
                for (char down : downs) after.step(t, down);
                if (t.dead || std::abs(t.y - m_main[to].y) > 1e-6) continue;
                if (!mainFine(before, after, coin, std::max(0, from - 40), to + 35)) continue;
                accept(part, left, right, coin, from, std::move(downs), true);
                return true;
            }
            return false;
        }
    };

    /// Three coins, each on a difficult way of its own. Where there is no room for one there is no coin: on the normal
    /// way nobody could leave it.
    static void addCoins(BuildResult& level, BuildConfig const& config) {
        CoinRoutes(level, config).run();
    }

    /// When the camera goes further away the ceiling of the game moves up. Walls that hang from it go on above it.
    static void addRoof(BuildResult& level, BuildConfig const& config) {
        constexpr int more = 4;
        std::map<int, float> tops;  // how high the ceiling is at every column
        {
            Simulator const sim(level.objects);
            auto s = startOf(config);
            size_t next = 0;
            bool down = false;
            while (s.x < level.endX && !s.dead) {
                while (next < level.solution.size() && level.solution[next].x <= s.x + 0.01f) down = level.solution[next++].down;
                tops[static_cast<int>(std::floor(s.x / kCell))] = ceilingOf(s.mode, s.dual);
                sim.step(s, down);
            }
        }
        std::map<std::pair<int, int>, float> columns;  // from here up, by column and how far it is shifted
        for (auto const& o : level.objects) {
            if (o.group || o.hidden || o.look || (o.id != part::Block && o.id != part::Plank && o.id != part::Slope && o.id != part::SlopeWide)) continue;
            auto const size = hitbox(o.id);
            for (float x = o.x - size.w / 2 + 15; x < o.x + size.w / 2; x += kCell) {
                auto const top = tops.find(static_cast<int>(std::floor(x / kCell)));
                float const edge = o.y + size.h / 2;
                if (top == tops.end() || top->second <= 0 || edge < top->second - 3 || edge > top->second + 33) continue;
                auto& from = columns[{static_cast<int>(std::floor(x / kCell)), static_cast<int>(std::lround(x))}];
                from = std::max(from, edge);
            }
        }
        for (auto const& [at, from] : columns) for (int i = 0; i < more; ++i) level.objects.push_back({part::Block, static_cast<float>(at.second), from + (i + 0.5f) * kCell});
    }

    int startSpeedOf(BeatMap const& beat, Difficulty difficulty) { return tempoSpeed(beat, 0, kTuning[static_cast<size_t>(difficulty)].speeds, 0); }

    BuildResult buildEverything(BuildConfig const& config) {
        BuildResult result;
        auto missing = [&](BuildResult const& r) { int n = 0; for (int i = 0; i < 3; ++i) n += config.perfect[i] - r.perfect[i]; return n; };
        auto const start = std::chrono::steady_clock::now();
        for (uint64_t i = 0; i < 12; ++i) {
            auto next = config;
            next.seed = Rng(config.seed).fork(i).next();
            auto other = Builder(next).run();
            if (!i || (other.verified && (!result.verified || missing(other) < missing(result)))) result = std::move(other);
            // A few more tries when there was no place for all frame perfect clicks
            if (result.verified && (!missing(result) || i >= 2 || std::chrono::steady_clock::now() - start > std::chrono::seconds(12))) break;
            if (config.stopped()) break;
        }
        if (result.verified) {
            addDashStops(result, config);
            // The game ends a level at its last object, so there is one where the level should end.
            result.objects.push_back({part::DashStop, result.endX, 45});
        }
        if (result.verified && !config.off.contains(part::Coin)) addCoins(result, config);
        if (result.verified) addRoof(result, config);
        return result;
    }
}
