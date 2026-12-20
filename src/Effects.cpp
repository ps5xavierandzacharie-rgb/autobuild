#include "Effects.hpp"
#ifdef YFAD_TESTS
#include <cstdio>
#include <cstdlib>
#endif

namespace yfad {
    std::array<EffectInfo, kEffectCount> const kEffects {{
        {"pulse", "Beat pulse", "The sky and the ground light up on the beat."},
        {"colors", "Color shift", "Every part gets its own shade."},
        {"enter", "Moving blocks", "Blocks slide into place before you get there."},
        {"zoom", "Zoom", "The camera goes closer or further away."},
        {"tilt", "Tilt", "The camera leans over a little."},
        {"shake", "Shake", "The screen shakes when a new part starts."},
        {"trail", "Ghost trail", "The player leaves a trail in the fast parts."},
        {"glitch", "Glitch", "The screen glitches for a moment."},
        {"blur", "Blur", "A blur towards the middle for a moment."},
        {"grayscale", "Grayscale", "The colors fade away and come back."},
        {"invert", "Invert", "The colors turn around in a flash."},
    }};

    std::vector<EffectTrigger> planEffects(BuildResult const& level, BuildConfig const& config) {
        std::vector<EffectTrigger> out;
        auto has = [&](Effect e) { return config.effects >> static_cast<int>(e) & 1; };
        if (!config.effects) return out;
        auto rng = Rng(config.seed).fork(0xEFFEC7);

        // Where the player is at every step
        std::vector<float> at;
        at.reserve(static_cast<size_t>(config.seconds) * 260);
        std::vector<int> speeds;
        std::vector<char> roofed;  // is there a ceiling?
        {
            Simulator const sim(level.objects);
            Simulator::State s;
            s.mode = config.startMode;
            s.speed = config.startSpeed;
            s.mini = config.startMini;
            s.y = halfOf(s.mode, s.mini);
            size_t next = 0;
            bool down = false;
            while (s.x < level.endX && !s.dead) {
                while (next < level.solution.size() && level.solution[next].x <= s.x + 0.01f) down = level.solution[next++].down;
                sim.step(s, down);
                at.push_back(static_cast<float>(s.x));
                speeds.push_back(s.speed);
                roofed.push_back(ceilingOf(s.mode, s.dual) > 0);
            }
        }
        if (at.size() < 480) return out;
        float const total = at.size() / 240.f;
        auto xAt = [&](float time) { return at[std::clamp(static_cast<int>(time * 240), 0, static_cast<int>(at.size()) - 1)]; };
        auto timeAt = [&](float x) { return static_cast<float>(std::lower_bound(at.begin(), at.end(), x) - at.begin()) / 240; };
        // High above the level, each kind on its own line
        auto add = [&](int id, int row, float time, float value = 0, float in = 0, float hold = 0, float fade = 0, int channel = 0) {
            if (time < 0.3f || time > total - 0.2f) return;
#ifdef YFAD_TESTS
            if (std::getenv("YFAD_FX")) std::printf("fx %.3f id %d row %d value %.2f\n", time, id, row, value);
#endif
            out.push_back({id, xAt(time), 435.f + row * 30, value, in, hold, fade, channel});
        };

        // A part starts at its portals; a long part gets something new in the middle.
        std::vector<float> marks;
        for (auto const& o : level.objects) {
            bool const portal = std::find(part::Modes.begin(), part::Modes.end(), o.id) != part::Modes.end() || std::find(part::Speeds.begin(), part::Speeds.end(), o.id) != part::Speeds.end();
            if (portal) marks.push_back(timeAt(o.x));
        }
        std::sort(marks.begin(), marks.end());
        double const beat = config.beat.period, offset = config.beat.at(0);
        bool const song = config.beat.found();
        // How loud the song is at a time, and where it changes (a drop, a new part)
        auto barOf = [&](double t) { return static_cast<int>(std::floor((t - offset) / (beat * 4))); };
        auto loud = [&](double t) {
            int const b = barOf(t);
            return song && b >= 0 && b < static_cast<int>(config.beat.energy.size()) ? config.beat.energy[static_cast<size_t>(b)] : 0.6f;
        };
        // On the first beat of the nearest bar, so the effects go with the music
        auto onBar = [&](float t) {
            if (!song) return t;
            int const b = static_cast<int>(std::lround((t - offset) / (beat * 4)));
            float const snapped = static_cast<float>(config.beat.at(b * 16));
            return std::abs(snapped - t) < beat * 2.5 ? snapped : t;
        };
        if (song) {
            auto const& e = config.beat.energy;
            for (size_t b = 1; b < e.size(); ++b) {
                bool const changes = b < config.beat.change.size() && config.beat.change[b] > 0.55f;
                if (e[b] - e[b - 1] > 0.22f || changes) marks.push_back(static_cast<float>(config.beat.at(static_cast<int>(b) * 16)));
            }
            std::sort(marks.begin(), marks.end());
        }
        std::vector<float> parts {0.35f};
        for (float m : marks) {
            m = onBar(m);
            while (m - parts.back() > 16) parts.push_back(onBar(parts.back() + static_cast<float>(beat * 16)));
            if (m - parts.back() > 2) parts.push_back(m);
        }
        while (total - parts.back() > 16) parts.push_back(onBar(parts.back() + static_cast<float>(beat * 16)));

        if (has(Effect::Pulse)) {
            int i = 0;
            for (double t = offset; t < total - 0.3; t = config.beat.at(++i * 4)) {
                bool const strong = i % 4 == 0;
                float const e = loud(t);
                // Quiet parts only on the first beat of a bar, loud ones on every beat and brighter
                if (!strong && e < 0.35f) continue;
                float const fade = static_cast<float>(std::min(0.5, beat * 0.9));
                add(trigger::Pulse, 0, static_cast<float>(t), (strong ? 1.4f : 1.15f) + 0.5f * e, 0, 0.02f, fade, 1000);
                if (strong || e > 0.75f) add(trigger::Pulse, 1, static_cast<float>(t), 1.4f + 0.6f * e, 0, 0.02f, fade, 1001);
            }
        }

        std::array const enters {23, 24, 25, 26, 27, 28, 55, 56, 57, 58, 59};
        // One of these at a time, or it becomes a mess
        std::vector<std::pair<int, Effect>> flashes;
        for (auto [id, effect] : {std::pair {trigger::Glitch, Effect::Glitch},
                {trigger::RadialBlur, Effect::Blur}, {trigger::Grayscale, Effect::Grayscale}, {trigger::Invert, Effect::Invert}}) {
            if (has(effect)) flashes.push_back({id, effect});
        }
        int lastFlash = -1, lastEnter = -1;
        float hue = 0, tilt = 0;
        bool trail = false;
        for (size_t i = 0; i < parts.size(); ++i) {
            float const t = parts[i], length = (i + 1 < parts.size() ? parts[i + 1] : total) - t;
            int const speed = speeds[std::min(at.size() - 1, static_cast<size_t>((t + 0.5f) * 240))];
            if (has(Effect::Colors) && i) {
                hue = std::fmod(hue + rng.range(35, 110), 360.f);
                float const turn = hue > 180 ? hue - 360 : hue;
                for (int channel : {1000, 1001}) add(trigger::Pulse, 2 + (channel == 1001), t, turn, 0.4f, std::max(0.1f, length - 0.4f), 0.4f, channel);
            }
            if (has(Effect::Enter)) {
                int pick = rng.below(static_cast<int>(enters.size()) + 1);
                if (pick == lastEnter) pick = (pick + 1) % static_cast<int>(enters.size());
                lastEnter = pick;
                add(pick < static_cast<int>(enters.size()) ? enters[pick] : trigger::EnterNormal, 4, t);
            }
            if (has(Effect::Zoom) && i) {
                // Zooming moves the ceiling of the game as well, and then a level plays differently. So only where there
                // is no ceiling for a while, and it is back to normal well before the next one.
                auto const step = [&](float time) { return std::clamp(static_cast<int>(time * 240), 0, static_cast<int>(at.size()) - 1); };
                auto const ceiling = std::find(roofed.begin() + step(t - 0.2f), roofed.end(), char {1});
                float const open = static_cast<float>(ceiling - roofed.begin()) / 240 - t;
                if (open > 3.5f && rng.chance(0.8f)) {
                    constexpr std::array zooms {0.8f, 0.85f, 0.9f, 1.1f};
                    add(trigger::Zoom, 5, t + 0.1f, zooms[rng.below(4)], 0.8f);
                    add(trigger::Zoom, 5, t + std::min(open, length) - 1.4f, 1, 0.8f);
                }
            }
            if (has(Effect::Tilt) && i && (tilt != 0 || rng.chance(0.35f))) {
                float const next = tilt != 0 ? 0.f : (rng.chance(0.5f) ? -1 : 1) * rng.range(3, 6);
                add(trigger::Rotate, 6, t, next, 1.f);
                tilt = next;
            }
            if (has(Effect::Shake) && i && loud(t) > 0.4f) add(trigger::Shake, 7, t, (speed >= 2 && speed < 4 ? 2.f : 1.2f) + 1.5f * loud(t), 0.3f);
            if (has(Effect::Trail)) {
                bool const on = speed >= 2 && speed < 4;
                if (on != trail) add(on ? trigger::TrailOn : trigger::TrailOff, 8, t);
                trail = on;
            }
            if (!flashes.empty() && i && loud(t) > 0.5f) {
                int pick = rng.below(static_cast<int>(flashes.size()));
                if (pick == lastFlash) pick = (pick + 1) % static_cast<int>(flashes.size());
                lastFlash = pick;
                add(flashes[pick].first, 9, t, 1, 0.1f);
                add(flashes[pick].first, 10, t + 0.45f, 0, 0.3f);
            }
        }
        return out;
    }
}
