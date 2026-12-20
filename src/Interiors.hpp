#pragma once
#include "Canvas.hpp"

namespace yfad {
    /// A rectangular part of a structure, in level units.
    struct Box {
        float x0, y0, x1, y1;
        bool symmetric;  // draw the left half and mirror it
        bool flipped;    // the mirror image of another box
        float w() const { return x1 - x0; }
        float h() const { return y1 - y0; }
    };

    /// Draws the inside of a box. Everything stays inside the box, on the T1 and T2 layers.
    void drawInterior(Canvas& canvas, Box const& box, Interior design, float detail, float density, float glow, Rng rng);
}
