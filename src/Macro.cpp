#include "Macro.hpp"
#include <Geode/Geode.hpp>
#include <fstream>

using namespace geode::prelude;

namespace yfad::macro {
    namespace {
        /// Plays the level with these ways to coins; false when the player does not reach the end
        bool play(BuildResult const& level, BuildConfig const& config, std::vector<Detour const*> const& ways, std::vector<Press>& out, uint32_t& frames) {
            out.clear();
            Simulator const sim(level.objects);
            Simulator::State s;
            s.mode = config.startMode;
            s.speed = config.startSpeed;
            s.mini = config.startMini;
            s.y = halfOf(s.mode, s.mini);
            bool down = false;
            uint32_t step = 0;
            size_t way = 0;
            int in = -1;  // step inside the way to a coin
            for (size_t next = 0; s.x < level.endX && !s.dead; ++step) {
                bool const was = down;
                if (in < 0 && way < ways.size() && static_cast<int>(step) == ways[way]->from) in = 0;
                if (in >= 0) {
                    down = ways[way]->downs[static_cast<size_t>(in)] != 0;
                    if (++in >= static_cast<int>(ways[way]->downs.size())) in = -1, ++way;
                    while (next < level.solution.size() && level.solution[next].x <= s.x + 0.01f) ++next;
                } else {
                    while (next < level.solution.size() && level.solution[next].x <= s.x + 0.01f) down = level.solution[next++].down;
                    // Back on the normal way: the button as it is there
                    if (next > 0 && way > 0 && step == static_cast<uint32_t>(ways[way - 1]->from + ways[way - 1]->downs.size())) down = level.solution[next - 1].down;
                }
                if (down != was) out.push_back({frameOf(step), 1, down});
                sim.step(s, down);
            }
            if (down) out.push_back({frameOf(step), 1, false});
            frames = frameOf(step) + 480;  // and a second to cross the end
            return !s.dead && s.x >= level.endX;
        }
    }

    std::vector<Press> pressesOf(BuildResult const& level, BuildConfig const& config, uint32_t& frames, int* coins) {
        std::vector<Press> out;
        std::vector<Detour const*> ways;
        if (coins) {
            std::vector<Detour const*> all;
            for (auto const& d : level.detours) all.push_back(&d);
            std::sort(all.begin(), all.end(), [](auto a, auto b) { return a->from < b->from; });
            // One at a time: a way that does not end well is left out
            for (auto d : all) {
                if (!ways.empty() && d->from < ways.back()->from + static_cast<int>(ways.back()->downs.size())) continue;
                ways.push_back(d);
                if (!play(level, config, ways, out, frames)) ways.pop_back();
            }
            *coins = static_cast<int>(ways.size());
        }
        play(level, config, ways, out, frames);
        return out;
    }

    namespace {
        // Just enough of msgpack for a replay
        struct Pack {
            std::vector<uint8_t> b;
            void byte(uint8_t v) { b.push_back(v); }
            void be(uint64_t v, int n) { for (int i = n - 1; i >= 0; --i) b.push_back(static_cast<uint8_t>(v >> (8 * i))); }
            void map(size_t n) { if (n < 16) byte(static_cast<uint8_t>(0x80 | n)); else byte(0xde), be(n, 2); }
            void array(size_t n) { if (n < 16) byte(static_cast<uint8_t>(0x90 | n)); else if (n < 65536) byte(0xdc), be(n, 2); else byte(0xdd), be(n, 4); }
            void str(std::string const& s) {
                if (s.size() < 32) byte(static_cast<uint8_t>(0xa0 | s.size()));
                else if (s.size() < 256) byte(0xd9), be(s.size(), 1);
                else byte(0xda), be(s.size(), 2);
                b.insert(b.end(), s.begin(), s.end());
            }
            void uint(uint64_t v) {
                if (v < 128) byte(static_cast<uint8_t>(v));
                else if (v < 256) byte(0xcc), be(v, 1);
                else if (v < 65536) byte(0xcd), be(v, 2);
                else byte(0xce), be(v, 4);
            }
            void boolean(bool v) { byte(v ? 0xc3 : 0xc2); }
            void real(double v) { uint64_t bits; std::memcpy(&bits, &v, 8); byte(0xcb), be(bits, 8); }
        };
    }

    std::vector<uint8_t> gdr(std::vector<Press> const& presses, std::string const& levelName, uint32_t frames) {
        Pack p;
        p.map(13);
        p.str("gameVersion"), p.real(2.2091);
        p.str("description"), p.str("Made by Autobuild from the way it found through the level");
        p.str("version"), p.real(1.0);
        p.str("duration"), p.real(frames / 480.0);
        p.str("bot"), p.map(2), p.str("name"), p.str("Autobuild"), p.str("version"), p.str(Mod::get()->getVersion().toVString());
        p.str("level"), p.map(2), p.str("id"), p.uint(0), p.str("name"), p.str(levelName);
        p.str("author"), p.str("Autobuild");
        p.str("seed"), p.uint(0);
        p.str("coins"), p.uint(0);
        p.str("ldm"), p.boolean(false);
        p.str("framerate"), p.real(240.0);
        p.str("inputs"), p.array(presses.size());
        for (auto const& i : presses) {
            p.map(4);
            p.str("frame"), p.uint(i.frame);
            p.str("btn"), p.uint(static_cast<uint64_t>(i.button));
            p.str("2p"), p.boolean(false);
            p.str("down"), p.boolean(i.down);
        }
        p.str("platformer"), p.boolean(false);  // 13 keys with this one
        return p.b;
    }

    std::vector<uint8_t> gdr2(std::vector<Press> const& presses, std::string const& levelName, uint32_t frames, int coins) {
        std::vector<uint8_t> b {'G', 'D', 'R'};
        auto varint = [&](uint64_t v) {
            do { uint8_t byte = v & 0x7f; v >>= 7; if (v) byte |= 0x80; b.push_back(byte); } while (v);
        };
        auto str = [&](std::string const& s) { varint(s.size()); b.insert(b.end(), s.begin(), s.end()); };
        auto be = [&](void const* p, size_t n) { auto c = static_cast<uint8_t const*>(p); for (size_t i = n; i-- > 0;) b.push_back(c[i]); };
        varint(2);                 // format
        str("");                   // no extra input data
        str("Autobuild");
        str("Made by Autobuild from the way it found through the level");
        float const seconds = frames / 480.f;
        be(&seconds, 4);
        varint(22091);             // 2.2091
        double const rate = 240.0;
        be(&rate, 8);
        varint(0);                 // seed
        varint(static_cast<uint64_t>(coins));
        b.push_back(0);            // no low detail
        b.push_back(0);            // not a platformer
        str("Autobuild");
        varint(2);                 // version of the bot
        varint(0);                 // level id
        str(levelName);
        varint(0);                 // no extension
        varint(0);                 // no deaths
        varint(presses.size());
        varint(presses.size());    // all of player 1
        uint64_t last = 0;
        for (auto const& p : presses) {
            uint64_t const frame = p.frame / 2;  // steps: the counter of the game is twice as fast
            varint(((frame - last) << 1) | (p.down ? 1 : 0));
            last = frame;
        }
        return b;
    }

    std::filesystem::path folder() { return std::filesystem::path(Mod::get()->getSaveDir().string()) / "macros"; }

    Result<std::filesystem::path> save(BuildResult const& level, BuildConfig const& config, std::string const& levelName, bool coins, int* got) {
        if (level.solution.empty()) return Err("This level has no known way through it.");
        uint32_t frames = 0;
        int taken = 0;
        auto presses = pressesOf(level, config, frames, coins ? &taken : nullptr);
        if (got) *got = taken;
        if (coins && !taken) return Err("This level has no coins that the bot could get.");
        std::string name;
        for (char c : levelName.empty() ? std::string("Autobuild level") : levelName) name += std::string("<>:\"/\\|?*").find(c) == std::string::npos && static_cast<unsigned char>(c) >= 32 ? c : '_';
        std::error_code ec;
        std::filesystem::create_directories(folder(), ec);
        auto path = folder() / (name + (coins ? " (coins).gdr" : ".gdr"));
        std::ofstream f(path, std::ios::binary);
        if (!f) return Err("Could not write " + path.filename().string());
        auto data = gdr(presses, levelName, frames);
        f.write(reinterpret_cast<char const*>(data.data()), static_cast<std::streamsize>(data.size()));
        if (!f) return Err("Could not write " + path.filename().string());
        auto two = gdr2(presses, levelName, frames, taken);
        auto write2 = [&](std::filesystem::path const& to) {
            std::ofstream g(to, std::ios::binary);
            g.write(reinterpret_cast<char const*>(two.data()), static_cast<std::streamsize>(two.size()));
        };
        auto file2 = path;
        file2.replace_extension(".gdr2");
        write2(file2);
        // Mega Hack only lists .gdr2 files in its own folder
        auto mega = std::filesystem::path(Mod::get()->getSaveDir().string()).parent_path() / "absolllute.megahack" / "replays";
        if (std::filesystem::is_directory(mega, ec)) write2(mega / file2.filename());
        return Ok(path);
    }
}
