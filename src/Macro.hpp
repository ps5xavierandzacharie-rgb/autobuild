#pragma once
// A macro of a built level in the .gdr format (msgpack), for bots such as xdBot and Eclipse.
#include "LevelBuilder.hpp"
#include <Geode/Result.hpp>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace yfad::macro {
    struct Press { uint32_t frame; int button; bool down; };
    /// Every change of the button, at 240 frames a second, from the solution of the level
    /// With coins: also every way to a coin that still ends well in the simulator; coins says how many.
    std::vector<Press> pressesOf(BuildResult const& level, BuildConfig const& config, uint32_t& frames, int* coins = nullptr);
    /// The file itself
    std::vector<uint8_t> gdr(std::vector<Press> const& presses, std::string const& levelName, uint32_t frames);
    /// The same in the newer .gdr2 format (Mega Hack v9, newer Eclipse): its frames are physics steps, so half of the ones above
    std::vector<uint8_t> gdr2(std::vector<Press> const& presses, std::string const& levelName, uint32_t frames, int coins);
    /// Saves <level name>.gdr and .gdr2 in the macro folder of the mod, and the .gdr2 also in the replays of Mega Hack when it is there
    geode::Result<std::filesystem::path> save(BuildResult const& level, BuildConfig const& config, std::string const& levelName, bool coins = false, int* got = nullptr);
    std::filesystem::path folder();
    /// The counter of the game (m_currentProgress) goes up by 2 every physics step; bots such as xdBot and Eclipse
    /// use it as the frame. Measured in 2.2091: a click of the simulator in step n is frame 2n + 2.
    constexpr uint32_t frameOf(uint32_t step) { return 2 * step + 2; }
}
