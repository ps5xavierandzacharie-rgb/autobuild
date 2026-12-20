#pragma once
#include "Canvas.hpp"
#include "Effects.hpp"

namespace yfad {
    /// Everything a boss fight adds to look at, and the triggers that make it move.
    /// What can be touched (lasers and blocks) is in the level itself, so the simulator knows it.
    struct BossPlan {
        struct Part { Placement look; std::vector<int> groups; };  // groups count from 0
        std::vector<Part> parts;
        std::vector<EffectTrigger> triggers;
        /// How far an object of the level starts from its place, for every group that is thrown
        struct Throw { int group; float dx, dy; };
        std::vector<Throw> throws;
        int groups = 0;
        float from = 0, to = 0;    // seconds
        int lasers = 0, blocks = 0;
        std::string name;
    };

    /// Colours of the boss, for the roles its parts use
    constexpr std::array kBossRoles {Role::Fill, Role::Line, Role::Detail, Role::Accent, Role::Glow, Role::Light};
    RoleLook bossLook(int style, uint32_t seed, Role role);
    std::string bossName(int style, uint32_t seed = 0);

    /// The boss on its own, around 0, 0
    std::vector<Placement> bossBody(int style, uint32_t seed);
    Vec bossEye(int style, uint32_t seed);  // the right one; the left one is on the other side

    /// Adds the fight that config.boss asks for to a level that works. The way through the level stays the same.
    void addBoss(BuildResult& level, BuildConfig const& config);

    /// The level builder, and the boss when there is one
    BuildResult buildWithBoss(BuildConfig const& config);
}
