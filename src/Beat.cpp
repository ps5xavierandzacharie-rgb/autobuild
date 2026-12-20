#include "Beat.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <cstdlib>
#include <string>

namespace yfad {
namespace {
    using Complex = std::complex<float>;
    constexpr int kWindow = 512, kHop = 64, kBins = kWindow / 2;

    void fft(std::array<Complex, kWindow>& a) {
        for (int i = 1, j = 0; i < kWindow; ++i) {
            int bit = kWindow >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(a[i], a[j]);
        }
        static auto const roots = [] {
            std::array<Complex, kWindow / 2> r;
            for (int i = 0; i < kWindow / 2; ++i) r[i] = std::polar(1.f, -2 * std::numbers::pi_v<float> * i / kWindow);
            return r;
        }();
        for (int size = 2; size <= kWindow; size <<= 1) {
            for (int i = 0; i < kWindow; i += size) for (int k = 0; k < size / 2; ++k) {
                auto u = a[i + k], v = a[i + k + size / 2] * roots[k * (kWindow / size)];
                a[i + k] = u + v;
                a[i + k + size / 2] = u - v;
            }
        }
    }
}

    /// The fine work: where every sound starts to within a few milliseconds, songs that shuffle, songs whose
    /// tempo is not quite steady, and at which quarters of a beat there is something to hear.
    static void followAttacks(BeatMap& map, float const* samples, size_t count) {
        constexpr int hop = 32, window = 128;
        constexpr double late = 0.0037;  // a click is seen this much before its time
        int const frames = static_cast<int>((count - window) / hop);
        std::vector<double> sum(count + 1);
        for (size_t i = 0; i < count; ++i) {
            double const d = samples[i] - (i ? samples[i - 1] : 0.f);  // high sounds have the sharpest start
            sum[i + 1] = sum[i] + d * d;
        }
        std::vector<float> loud(frames), attack(frames);
        for (int f = 0; f < frames; ++f) loud[f] = static_cast<float>(std::log(sum[static_cast<size_t>(f) * hop + window] - sum[static_cast<size_t>(f) * hop] + 1e-4));
        for (int f = 3; f < frames; ++f) attack[f] = std::max(0.f, loud[f] - loud[f - 3]);
        auto heard = [&](double time, int wide) {
            int const f = static_cast<int>(std::lround((time - late) * kBeatRate / hop));
            float most = 0;
            for (int i = std::max(0, f - wide); i <= std::min(frames - 1, f + wide); ++i) most = std::max(most, attack[i]);
            return most;
        };
        int const bars = static_cast<int>(map.energy.size());
        if (bars < 4) return;
        auto phase = [&](double place, double moved) {
            double out = 0;
            for (int b = 0; b < bars * 4; ++b) out += heard(map.offset + (b + place) * map.period + moved, 1);
            return out / (bars * 4);
        };
        // The shuffle: the second half of a beat comes at two thirds.
        double half = 0, third = 0, early = 0;
        for (double d = -0.012; d <= 0.0121; d += 0.004) half = std::max(half, phase(0.5, d)), third = std::max(third, phase(2 / 3.0, d)), early = std::max(early, phase(1 / 3.0, d));
        // The long note of a shuffle comes first, so then the short one was taken for the beat.
        if (early > half * 2 && early > third * 2) map.offset += map.period / 3, third = early;
        if (third > half * 2) map.swing = {0, 1 / 3.0, 2 / 3.0, 5 / 6.0};

        // Everything at once
        double best = 0, moved = 0;
        for (double d = -0.028; d <= 0.0281; d += 0.002) {
            double const v = phase(0, d) + 0.7 * phase(map.swing[2], d) - std::abs(d) * 0.5;
            if (v > best) best = v, moved = d;
        }
        map.offset += moved;

        // Every bar on its own, where a jump from one bar to the next has to be worth it
        constexpr int reach = 26;
        constexpr double step = 0.003;
        std::vector<std::array<float, reach * 2 + 1>> fits(bars);
        for (int b = 0; b < bars; ++b) for (int k = -reach; k <= reach; ++k) {
            float v = 0;
            for (int i = 0; i < 4; ++i) {
                double const t = map.offset + (b * 4 + i) * map.period + k * step;
                v += heard(t, 1) + 0.7f * heard(t + map.swing[2] * map.period, 1);
            }
            fits[b][k + reach] = v;
        }
        auto total = fits;
        std::vector<std::array<int, reach * 2 + 1>> came(bars);
        for (int b = 1; b < bars; ++b) for (int k = 0; k <= reach * 2; ++k) {
            float most = -1e9f;
            for (int from = std::max(0, k - 12); from <= std::min(reach * 2, k + 12); ++from) {
                float const v = total[b - 1][from] - 1.3f * static_cast<float>(std::abs(from - k));
                if (v > most) most = v, came[b][k] = from;
            }
            total[b][k] += most;
        }
        int at = static_cast<int>(std::max_element(total.back().begin(), total.back().end()) - total.back().begin());
        float steady = 0, moving = 0;
        std::vector<float> shift(bars);
        for (int b = bars; b-- > 0;) {
            shift[b] = static_cast<float>((at - reach) * step);
            steady += fits[b][reach], moving += fits[b][at];
            at = came[b][at];
        }
        // A steady song stays exactly steady.
        if (moving > steady * 1.12f) map.shift = std::move(shift);

        int const ticks = bars * 16;
        std::vector<float> raw(ticks);
        for (int q = 0; q < ticks; ++q) raw[q] = heard(map.at(q), 4);
        map.hits.resize(ticks);
        std::vector<float> around;
        for (int q = 0; q < ticks; ++q) {
            around.assign(raw.begin() + std::max(0, q - 32), raw.begin() + std::min(ticks, q + 32));
            auto const high = around.begin() + static_cast<std::ptrdiff_t>(around.size() * 85 / 100);
            std::nth_element(around.begin(), high, around.end());
            map.hits[q] = *high > 0.6f ? std::min(1.f, raw[q] / *high) : 0.5f;  // nothing to hear: no opinion
        }
    }

    BeatMap findBeat(float const* samples, size_t count) {
        BeatMap map;
        if (count < kBeatRate * 8) return map;
        int frames = static_cast<int>((count - kWindow) / kHop);
        // How much louder every moment is than the one before it, over all frequencies
        std::vector<float> onset(frames), bass(frames), power(frames);
        std::array<std::array<float, kBins>, 3> history {};
        std::array<Complex, kWindow> buffer;
        for (int f = 0; f < frames; ++f) {
            for (int i = 0; i < kWindow; ++i) {
                float hann = 0.5f - 0.5f * std::cos(2 * std::numbers::pi_v<float> * i / kWindow);
                buffer[i] = samples[static_cast<size_t>(f) * kHop + i] * hann;
            }
            fft(buffer);
            auto& now = history[f % 3];
            auto const& before = history[(f + 1) % 3];  // two frames ago
            for (int b = 0; b < kBins; ++b) {
                float size = std::abs(buffer[b]);
                now[b] = std::log1p(size * 400 / kWindow);
                power[f] += size * size;
                if (f < 2) continue;
                float rise = std::max(0.f, now[b] - before[b]);
                onset[f] += rise;
                if (b < 8) bass[f] += rise;
            }
        }
        // Compared with the half second around it, so loud parts do not count more than quiet ones
        int half = kBeatRate / kHop / 4;
        std::vector<double> sum(frames + 1);
        for (int f = 0; f < frames; ++f) sum[f + 1] = sum[f] + onset[f];
        double total = 0;
        std::vector<float> peaks(frames);
        for (int f = 0; f < frames; ++f) {
            int a = std::max(0, f - half), b = std::min(frames, f + half);
            peaks[f] = std::max(0.f, onset[f] - static_cast<float>((sum[b] - sum[a]) / (b - a)));
            total += peaks[f];
        }
        if (total <= 0) return map;

        // A peak is seen when the sound fills a part of the window.
        constexpr double bias = 0.030;
        auto time = [](int f) { return static_cast<double>(f) * kHop / kBeatRate + bias; };
        auto wave = [&](double frequency) {
            std::complex<double> turn = std::polar(1.0, -2 * std::numbers::pi * frequency * kHop / kBeatRate), at = std::polar(1.0, -2 * std::numbers::pi * frequency * bias), out;
            for (int f = 0; f < frames; ++f) out += at * static_cast<double>(peaks[f]), at *= turn;
            return out / total;
        };
        auto score = [&](double f) { return std::abs(wave(f)) + 0.7 * std::abs(wave(2 * f)) + 0.4 * std::abs(wave(4 * f)); };
        double seconds = static_cast<double>(count) / kBeatRate, step = 0.15 / seconds, best = 0, frequency = 2;
        for (double f = 1.5; f < 3.4; f += step) {
            double s = score(f);
            if (s > best) best = s, frequency = f;
        }
        for (double d = step / 2; d > 1e-5; d /= 2) {
            for (double f : {frequency - d, frequency + d}) {
                double s = score(f);
                if (s > best) best = s, frequency = f;
            }
        }
        // Nearly all electronic music has a whole number of beats per minute.
        double whole = std::round(frequency * 60) / 60;
        if (std::abs(whole - frequency) * seconds < 0.2 && score(whole) > best * 0.9) frequency = whole;
        map.period = 1 / frequency;
        map.confidence = static_cast<float>(std::min(1.0, score(frequency) / 1.4));

        // Where the beats are: the moment in a beat with the most and the deepest attacks
        constexpr int slots = 96;
        std::array<double, slots> all {}, low {};
        for (int f = 0; f < frames; ++f) {
            double phase = time(f) * frequency;
            int slot = static_cast<int>((phase - std::floor(phase)) * slots) % slots;
            all[slot] += peaks[f];
            low[slot] += bass[f];
        }
        double lowTotal = 1e-9, most = -1;
        for (double v : low) lowTotal += v;
        int at = 0;
        auto around = [&](std::array<double, slots> const& v, int s) {
            double out = 0;
            for (int d = -3; d <= 3; ++d) out += v[(s + d + slots) % slots] * (4 - std::abs(d));
            return out;
        };
        for (int s = 0; s < slots; ++s) {
            double v = around(all, s) / total + 0.6 * around(low, s) / lowTotal;
            if (v > most) most = v, at = s;
        }
        double first = (at + 0.5) / slots * map.period;

        // Where the bars are: new sounds start on the first beat of one.
        int beats = static_cast<int>((seconds - first) / map.period);
        auto mean = [&](std::vector<float> const& v, double from, double to) {
            int a = std::clamp(static_cast<int>((from - bias) * kBeatRate / kHop), 0, frames - 1);
            int b = std::clamp(static_cast<int>((to - bias) * kBeatRate / kHop), a + 1, frames);
            double out = 0;
            for (int f = a; f < b; ++f) out += v[f];
            return out / (b - a);
        };
        std::array<double, 4> bar {};
        for (int b = 4; b + 4 < beats; ++b) {
            double t = first + b * map.period;
            double before = std::log(mean(power, t - 4 * map.period, t) + 1e-3), after = std::log(mean(power, t, t + 4 * map.period) + 1e-3);
            bar[b % 4] += std::abs(after - before);
        }
        map.offset = first + (std::max_element(bar.begin(), bar.end()) - bar.begin()) * map.period;

        float loudest = 1e-9f;
        for (double t = map.offset; t + 4 * map.period <= seconds; t += 4 * map.period) {
            map.energy.push_back(static_cast<float>(std::sqrt(mean(power, t, t + 4 * map.period))));
            loudest = std::max(loudest, map.energy.back());
        }
        for (auto& e : map.energy) e /= loudest;
        for (int b = 0; b < static_cast<int>(map.energy.size()); ++b) {
            double const t = map.offset + b * 4 * map.period, part = std::min(t, 8 * map.period);
            if (part < map.period) { map.change.push_back(1); continue; }
            double const before = std::log(mean(power, t - part, t) + 1e-3), after = std::log(mean(power, t, t + 8 * map.period) + 1e-3);
            map.change.push_back(static_cast<float>(std::min(1.0, std::abs(after - before) / 1.6)));
        }
        followAttacks(map, samples, count);
        return map;
    }

    void BeatMap::startAt(double start) {
        double const bar = period * 4;
        int const skipped = std::max(0, static_cast<int>(std::ceil((start - offset) / bar)));
        offset += skipped * bar - start;
        auto cut = [](std::vector<float>& v, size_t n) { v.erase(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(std::min(n, v.size()))); };
        size_t const n = static_cast<size_t>(skipped);
        float const last = shift.empty() ? 0 : shift.back();
        cut(energy, n), cut(change, n), cut(shift, n), cut(hits, n * 16);
        if (shift.empty() && last != 0) shift.push_back(last);
    }
}

namespace yfad {
    BeatMap beatFromBpm(double bpm, double first) {
        BeatMap m;
        if (!(bpm >= 20 && bpm <= 400)) return m;
        m.period = 60 / bpm;
        m.offset = first;
        m.confidence = 1;
        return m;
    }

    BeatMap beatFromTaps(std::vector<double> times) {
        std::sort(times.begin(), times.end());
        std::vector<double> t;
        for (double v : times) if (v >= 0 && (t.empty() || v - t.back() > 0.06)) t.push_back(v);
        if (t.size() < 4) return {};
        std::vector<double> gaps;
        for (size_t i = 1; i < t.size(); ++i) gaps.push_back(t[i] - t[i - 1]);
        std::nth_element(gaps.begin(), gaps.begin() + gaps.size() / 2, gaps.end());
        double period = gaps[gaps.size() / 2];
        if (period < 0.15 || period > 2) return {};
        // Which beat every tap is, then the straight line through them
        std::vector<long> beat(t.size());
        for (int round = 0; round < 3; ++round) {
            // Counted from tap to tap, so a small error in the tempo does not add up
            beat[0] = 0;
            for (size_t i = 1; i < t.size(); ++i) beat[i] = beat[i - 1] + std::max(1L, std::lround((t[i] - t[i - 1]) / period));
            double n = 0, sk = 0, st = 0, skk = 0, skt = 0;
            for (size_t i = 0; i < t.size(); ++i) n += 1, sk += beat[i], st += t[i], skk += double(beat[i]) * beat[i], skt += beat[i] * t[i];
            double const div = n * skk - sk * sk;
            if (div <= 0) break;
            period = (n * skt - sk * st) / div;
            if (period < 0.15 || period > 2) return {};
        }
        BeatMap m;
        m.period = period;
        m.offset = t[0];
        m.confidence = 1;
        // Where the taps are later or earlier than a steady tempo, the level follows them.
        long const last = beat.back();
        size_t const bars = static_cast<size_t>(last / 4 + 1);
        std::vector<double> sum(bars, 0), count(bars, 0);
        for (size_t i = 0; i < t.size(); ++i) {
            auto const bar = static_cast<size_t>(beat[i] / 4);
            sum[bar] += t[i] - (t[0] + beat[i] * period);
            count[bar] += 1;
        }
        m.shift.resize(bars, 0);
        float carry = 0;
        for (size_t b = 0; b < bars; ++b) m.shift[b] = carry = count[b] ? static_cast<float>(sum[b] / count[b]) : carry;
        // The clicks go where the taps are.
        m.hits.assign(bars * 16, 0.3f);
        for (long b : beat) if (b >= 0 && static_cast<size_t>(b * 4) < m.hits.size()) m.hits[static_cast<size_t>(b * 4)] = 1;
        return m;
    }

    std::vector<double> guidelineTimes(char const* text) {
        std::vector<double> out;
        if (!text) return out;
        std::string s(text);
        size_t at = 0;
        for (int field = 0; at < s.size(); ++field) {
            size_t end = s.find('~', at);
            if (end == std::string::npos) end = s.size();
            if (field % 2 == 0 && end > at) out.push_back(std::atof(s.substr(at, end - at).c_str()));
            at = end + 1;
        }
        return out;
    }
}
