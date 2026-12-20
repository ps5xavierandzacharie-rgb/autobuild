#pragma once
#include "Canvas.hpp"

namespace yfad {
    /// Draws complete background scenes: sky, light source and three layers of scenery with haze
    /// in between. Everything is on the B5-B3 layers, behind the gameplay.
    void drawScenes(Canvas& canvas, Analysis const& analysis, GenerationConfig const& config, Rng root);
}
