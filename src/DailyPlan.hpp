#pragma once
#include "Effects.hpp"
#include "StylePresets.hpp"
#include <chrono>
#include <cstdio>

namespace yfad::daily {
    /// The level of one day. Everything comes from the date, so every player gets the same one without a server.
    struct Plan {
        int day = 0;  // since 1970, in UTC
        std::string date;
        uint64_t seed = 0;
        Difficulty difficulty = Difficulty::Easy;
        int style = 0, track = 0, seconds = 60;
        BossMode boss = BossMode::None;
        uint32_t bossSeed = 0;  // nobody has seen this boss before
        std::string levelName() const { return "Daily " + date; }
    };

    constexpr int kTracks = 22;  // the main levels, from Stereo Madness to Dash

    inline int64_t secondsNow() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
    inline int today() { return static_cast<int>(secondsNow() / 86400); }

    inline Plan planOf(int day) {
        Plan p;
        p.day = day;
        std::chrono::year_month_day const date {std::chrono::sys_days {std::chrono::days {day}}};
        char text[24];
        std::snprintf(text, sizeof text, "%04d-%02u-%02u", static_cast<int>(date.year()), static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()));
        p.date = text;
        // These steps visit everything before something comes back, and are never the same two days in a row.
        p.style = (day * 7 + 3) % kCommunityStyles;  // only themes that everybody has
        p.difficulty = static_cast<Difficulty>((day * 3 + 1) % kDifficultyCount);
        p.track = (day * 5 + 2) % kTracks;
        Rng rng(static_cast<uint64_t>(day) * 0xD1342543DE82EF95ull + 0xDA11);
        p.seed = rng.next();
        p.seconds = 45 + rng.below(5) * 5;
        p.boss = day % 7 == 0 ? BossMode::Whole : day % 3 == 0 ? BossMode::End : BossMode::None;
        p.bossSeed = 1 + static_cast<uint32_t>(rng.below(999999));
        return p;
    }

    /// Tiny differences in what is heard may not give another level.
    inline void roundBeat(BeatMap& beat) {
        auto all = [](std::vector<float>& v, float step) { for (auto& f : v) f = std::round(f / step) * step; };
        beat.period = 60 / (std::round(beat.bpm() * 100) / 100);
        beat.offset = std::round(beat.offset * 1000) / 1000;
        all(beat.energy, 0.02f), all(beat.shift, 0.001f), all(beat.hits, 0.05f), all(beat.change, 0.05f);
    }

    inline BuildConfig configOf(Plan const& p, BeatMap beat) {
        BuildConfig c;
        c.seed = p.seed;
        c.seconds = p.seconds;
        c.difficulty = p.difficulty;
        c.modes.fill(true);
        c.everything = c.smooth = true;
        c.effects = kAllEffects;
        c.boss = p.boss;
        c.bossStyle = p.style;
        c.bossSeed = p.bossSeed;
        if (beat.found()) {
            roundBeat(beat);
            c.beat = std::move(beat);
            c.tempo = true;
            c.startSpeed = startSpeedOf(c.beat, c.difficulty);
        }
        return c;
    }
}
