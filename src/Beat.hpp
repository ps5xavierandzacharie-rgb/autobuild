#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace yfad {
    /// The beats of a song. Times are in seconds from the start of the song.
    struct BeatMap {
        double offset = 0;              // the first beat of a bar
        double period = 60.0 / 128;     // one beat; four beats are a bar
        float confidence = 0;           // 0 = no song or no steady beat, 1 = a metronome
        std::vector<float> energy;      // loudness of every bar, from 0 to 1 within the song
        std::array<double, 4> swing {0, 0.25, 0.5, 0.75};  // where the quarters of a beat are; later in songs with a shuffle
        std::vector<float> shift;       // how many seconds later every bar starts than a steady tempo says
        std::vector<float> hits;        // how clearly something is heard at every quarter of a beat, from 0 to 1
        std::vector<float> change;      // how different the music is from this bar on, from 0 to 1

        /// Time of a quarter of a beat, counted from the first bar
        double at(int quarter) const {
            int const beat = quarter >= 0 ? quarter / 4 : -((3 - quarter) / 4);
            double const place = beat + swing[static_cast<size_t>(quarter - beat * 4)];
            return offset + place * period + shiftAt(place / 4);
        }
        double shiftAt(double bar) const {
            if (shift.empty()) return 0;
            if (bar <= 0) return shift.front();
            size_t const i = static_cast<size_t>(bar);
            if (i + 1 >= shift.size()) return shift.back();
            return shift[i] + (shift[i + 1] - shift[i]) * (bar - static_cast<double>(i));
        }
        float hit(int quarter) const { return quarter < 0 || quarter >= static_cast<int>(hits.size()) ? 0.5f : hits[quarter]; }
        /// Leaves out the first bars, and starts counting this many seconds later
        void startAt(double start);
        bool found() const { return confidence >= 0.2f; }
        double bpm() const { return 60 / period; }
    };

    constexpr int kBeatRate = 11025;
    /// Finds the tempo of mono samples at kBeatRate. Meant for music with a constant tempo.
    BeatMap findBeat(float const* samples, size_t count);
}

namespace yfad {
    /// A steady beat typed in: beats per minute, and the time of the first beat in the song
    BeatMap beatFromBpm(double bpm, double first);
    /// The beat somebody tapped, as times in seconds. Taps may skip beats; the clicks of the level follow the taps.
    BeatMap beatFromTaps(std::vector<double> times);
    /// Times of the guidelines of a level, made in the song settings of the game ("time~colour~time~colour~...")
    std::vector<double> guidelineTimes(char const* text);
}
