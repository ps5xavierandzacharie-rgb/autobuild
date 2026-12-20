#include "Interiors.hpp"
#include <algorithm>
#include <cmath>

namespace yfad {
namespace {
    /// Draws in coordinates relative to the lower left corner of a box and takes care of mirroring.
    class Pen {
        Canvas& g;
        Box const& b;
    public:
        float w, h;

        Pen(Canvas& canvas, Box const& box) : g(canvas), b(box), w(box.w()), h(box.h()) {}

        template <class F>
        void draw(F&& fn) {
            size_t first = g.out.size();
            fn(g);
            size_t last = g.out.size();
            float axis = b.x0 + b.x1;
            for (size_t i = first; i < last; ++i) {
                auto& o = g.out[i];
                o.x += b.x0;
                o.y += b.y0;
                auto turned = o;
                turned.x = axis - o.x;
                turned.rot = -o.rot;
                turned.flipX = !o.flipX;
                if (b.flipped) o = turned;
                else if (b.symmetric && std::abs(turned.x - o.x) > 0.4f) g.out.push_back(turned);
            }
        }
        /// Right end of what has to be drawn by hand
        float reach() const { return b.symmetric ? w / 2 : w; }
        bool symmetric() const { return b.symmetric; }

        void rect(float x0, float y0, float x1, float y1, Role role, int order, uint8_t priority = 2) {
            x0 = std::max(x0, 0.f); y0 = std::max(y0, 0.f);
            x1 = std::min(x1, w); y1 = std::min(y1, h);
            if (x1 - x0 < 0.5f || y1 - y0 < 0.5f) return;
            draw([&](Canvas& c) { c.rect(x0, y0, x1, y1, role, ZT1, order, priority); });
        }
        void frame(float x0, float y0, float x1, float y1, float t, Role role, int order, uint8_t priority = 2) {
            rect(x0, y1 - t, x1, y1, role, order, priority);
            rect(x0, y0, x1, y0 + t, role, order, priority);
            rect(x0, y0 + t, x0 + t, y1 - t, role, order, priority);
            rect(x1 - t, y0 + t, x1, y1 - t, role, order, priority);
        }
        void disc(float x, float y, float d, Role role, int order, uint8_t priority = 3) {
            if (x - d / 2 < 0 || y - d / 2 < 0 || x + d / 2 > w || y + d / 2 > h) return;
            draw([&](Canvas& c) { c.disc({x, y}, d, role, ZT1, order, priority); });
        }
        void triangle(float x, float y, float tw, float th, bool mirrored, bool down, Role role, int order, uint8_t priority = 2) {
            if (x < -0.1f || y < -0.1f || x + tw > w + 0.1f || y + th > h + 0.1f) return;
            draw([&](Canvas& c) { c.triangle(x, y, tw, th, mirrored, down, role, ZT1, order, priority); });
        }
        void stroke(Vec p, Vec q, float t, Role role, int order, uint8_t priority = 2) {
            draw([&](Canvas& c) { c.stroke(p, q, t, role, ZT1, order, priority); });
        }
        void light(float x, float y, float d, Role role, uint8_t priority = 3) {
            draw([&](Canvas& c) { c.orb({x, y}, d, role, ZT2, 1, priority); });
        }
        bool inside(Vec p, float margin) const { return p.x >= margin && p.y >= margin && p.x <= w - margin && p.y <= h - margin; }
    };

    /// Metal or plastic panels of different sizes with bevelled edges, screws, vents and lamps
    void panels(Pen& p, float detail, float glow, Rng& rng) {
        float reach = p.reach();
        struct Area { float x0, y0, x1, y1; };
        std::vector<Area> todo {{0, 0, reach, p.h}}, done;
        while (!todo.empty()) {
            auto r = todo.back();
            todo.pop_back();
            float w = r.x1 - r.x0, h = r.y1 - r.y0, limit = rng.range(44, 96);
            if (std::max(w, h) <= limit || done.size() > 400) {
                done.push_back(r);
                continue;
            }
            // Cuts are on a 15 unit grid, so the panels line up with the blocks.
            float cut = std::round(rng.range(0.32f, 0.68f) * std::max(w, h) / 15) * 15;
            if (w >= h) { todo.push_back({r.x0, r.y0, r.x0 + cut, r.y1}); todo.push_back({r.x0 + cut, r.y0, r.x1, r.y1}); }
            else { todo.push_back({r.x0, r.y0, r.x1, r.y0 + cut}); todo.push_back({r.x0, r.y0 + cut, r.x1, r.y1}); }
        }
        for (auto const& r : done) {
            // A panel against the axis of symmetry continues on the other side.
            bool middle = p.symmetric() && r.x1 > reach - 0.5f;
            float x0 = r.x0 + 2.5f, y0 = r.y0 + 2.5f, x1 = middle ? p.w - r.x0 - 2.5f : r.x1 - 2.5f, y1 = r.y1 - 2.5f;
            float w = x1 - x0, h = y1 - y0;
            if (w < 8 || h < 8) continue;
            int kind = rng.below(6);
            bool raised = kind != 5;
            if (raised) {
                p.rect(x0, y0, x1, y1, Role::Tile, 10);
                p.rect(x0, y1 - 1.3f, x1, y1, Role::Shine, 12, 3);
                p.rect(x0, y0, x1, y0 + 1.6f, Role::Shade, 12, 3);
            } else {
                p.rect(x0, y0, x1, y1, Role::Shade, 10);
            }
            if (detail < 0.25f || w < 18 || h < 18) continue;
            bool room = w >= 30 && h >= 24;
            if (kind == 0 && room) {  // ventilation slots
                float m = std::min(10.f, w * 0.2f);
                for (float y = y0 + 8; y < y1 - 7; y += 5.5f) p.rect(x0 + m, y, x1 - m, y + 2.2f, Role::Shade, 12, 3);
            } else if (kind == 1 && room) {  // recessed screen
                p.rect(x0 + 5, y0 + 5, x1 - 5, y1 - 5, Role::Shade, 11);
                p.frame(x0 + 5, y0 + 5, x1 - 5, y1 - 5, 1, Role::Detail, 12, 3);
            } else if (kind == 2) {  // lamp strip
                bool tall = h > w;
                float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
                if (tall) p.rect(cx - 1.6f, y0 + 7, cx + 1.6f, y1 - 7, Role::Detail, 13);
                else p.rect(x0 + 7, cy - 1.6f, x1 - 7, cy + 1.6f, Role::Detail, 13);
                if (glow > 0.2f) p.light(cx, cy, std::min({w, h, 60.f}) * 1.1f, Role::Glow);
            } else if (kind == 3) {  // screws
                for (float x : {x0 + 4.5f, x1 - 4.5f}) for (float y : {y0 + 5, y1 - 5}) p.disc(x, y, 3.2f, Role::Detail, 13);
            } else if (kind == 4 && room) {  // corner cut
                p.triangle(x1 - 14, y0, 14, 14, false, false, Role::Detail, 11, 3);
            }
        }
    }

    void bricks(Pen& p, Rng& rng, float density) {
        constexpr float course = 10, length = 24;
        int row = 0;
        for (float y = 1; y + course - 2 <= p.h; y += course, ++row) {
            for (float x = row % 2 ? -length / 2 : 0.f; x < p.reach(); x += length) {
                float x0 = std::max(x, 0.f) + 1, x1 = x + length - 1;
                // The brick on the axis of symmetry belongs to both halves.
                if (p.symmetric() && x1 > p.reach()) x1 = p.w - x0;
                float pick = rng.unit();
                if (pick > 0.55f + 0.45f * density) continue;
                p.rect(x0, y, x1, y + course - 2, pick < 0.1f ? Role::Shade : Role::Tile, 10);
                if (pick > 0.6f) p.rect(x0, y + course - 3, x1, y + course - 2, Role::Shine, 11, 3);
                if (pick > 0.16f && pick < 0.3f) p.rect(x0, y, x1, y + course - 2, Role::Shade, 11, 3);
            }
        }
    }

    /// Low poly surface: every square is split into triangles that catch the light differently
    void facets(Pen& p, Rng& rng, float density) {
        int nx = std::max(1, static_cast<int>(std::lround(p.w / 38))), ny = std::max(1, static_cast<int>(std::lround(p.h / 38)));
        if (p.symmetric() && nx % 2) nx += 1;
        float sx = p.w / nx, sy = p.h / ny;
        constexpr Role shades[] {Role::Tile, Role::Shine, Role::Shade, Role::Tile, Role::None};
        for (int iy = 0; iy < ny; ++iy) {
            for (int ix = 0; ix < (p.symmetric() ? nx / 2 : nx); ++ix) {
                bool rising = rng.chance(0.5f);
                for (int half = 0; half < 2; ++half) {
                    Role role = shades[rng.below(5)];
                    if (role == Role::None || !rng.chance(0.35f + 0.65f * density)) continue;
                    // Lower and upper triangle of the same square share the diagonal.
                    bool up = half == 1;
                    p.triangle(ix * sx, iy * sy, sx, sy, rising ? up : !up, up, role, 10 + half);
                }
            }
        }
    }

    void circuit(Pen& p, float detail, float glow, Rng& rng) {
        int n = std::max(1, static_cast<int>(p.reach() * p.h / 1500 * (0.4f + detail)));
        for (int i = 0; i < std::min(n, 300); ++i) {
            Vec at {std::round(rng.range(6, p.reach() - 4) / 7.5f) * 7.5f, rng.chance(0.5f) ? 2.f : p.h - 2};
            float up = at.y < p.h / 2 ? 1.f : -1.f, turn = rng.chance(0.5f) ? 1.f : -1.f;
            Vec a {at.x, at.y + up * rng.range(0.15f, 0.5f) * p.h};
            float bend = std::min(rng.range(8, 26), p.h * 0.3f);
            Vec b {a.x + turn * bend, a.y + up * bend}, c {b.x + turn * rng.range(6, 34), b.y};
            bool hot = rng.chance(0.3f);
            if (!p.inside(a, 5) || !p.inside(b, 5) || !p.inside(c, 6)) continue;
            p.stroke(at, a, 1.5f, Role::Detail, 11);
            p.stroke(a, b, 1.5f, Role::Detail, 11);
            p.stroke(b, c, 1.5f, Role::Detail, 11);
            p.disc(c.x, c.y, 6, hot ? Role::Line : Role::Detail, 12, 2);
            p.disc(c.x, c.y, 3, Role::Fill, 13);
            if (hot && glow > 0.2f) p.light(c.x, c.y, 26, Role::Glow);
        }
        if (p.w >= 75 && p.h >= 45) {  // processor in the middle
            float s = std::min(22.f, p.h * 0.28f), cx = p.w / 2, cy = p.h / 2;
            for (float t = -s + 3; t < s - 1; t += 6) {
                p.rect(cx - s - 5, cy + t, cx + s + 5, cy + t + 2, Role::Detail, 14, 3);
                p.draw([&](Canvas& g) { g.rect(cx + t, cy - s - 5, cx + t + 2, cy + s + 5, Role::Detail, ZT1, 14, 3); });
            }
            p.rect(cx - s, cy - s, cx + s, cy + s, Role::Tile, 15);
            p.frame(cx - s, cy - s, cx + s, cy + s, 1.5f, Role::Line, 16);
            p.rect(cx - s * 0.45f, cy - s * 0.45f, cx + s * 0.45f, cy + s * 0.45f, Role::Detail, 16);
            if (glow > 0.2f) p.light(cx, cy, s * 4, Role::Glow, 2);
        }
    }

    /// Vertical pillars with a round, shaded look
    void ribs(Pen& p, Rng& rng) {
        int n = std::max(1, static_cast<int>(std::lround(p.w / rng.range(22, 34))));
        float w = p.w / n;
        for (int i = 0; i < (p.symmetric() ? (n + 1) / 2 : n); ++i) {
            float x = i * w;
            p.rect(x + 2, 0, x + w - 2, p.h, Role::Tile, 10);
            p.rect(x + w * 0.2f, 0, x + w * 0.34f, p.h, Role::Shine, 11, 3);
            p.rect(x + w * 0.66f, 0, x + w - 2, p.h, Role::Shade, 11, 3);
        }
        if (p.h >= 50) {
            for (float y : {p.h * 0.14f, p.h * 0.86f - 5}) {
                p.rect(0, y, p.w, y + 5, Role::Fill, 12);
                p.rect(0, y + 2, p.w, y + 3.4f, Role::Detail, 13, 3);
            }
        }
    }

    /// Glowing cracks that branch through the block
    void cracks(Pen& p, float detail, float glow, Rng& rng) {
        int n = std::max(1, static_cast<int>(p.reach() * p.h / 3600 * (0.5f + detail)));
        for (int i = 0; i < std::min(n, 160); ++i) {
            Vec v {rng.range(3, p.reach() - 3), rng.chance(0.6f) ? 1.f : p.h - 1};
            float up = v.y < p.h / 2 ? 1.f : -1.f, t = rng.range(2.2f, 3.6f);
            for (int k = 0, steps = 3 + rng.below(4); k < steps; ++k) {
                Vec q {v.x + rng.range(-13, 13), v.y + up * rng.range(8, 19)};
                if (!p.inside(q, 4) || (p.symmetric() && q.x > p.reach() - 1)) break;
                p.stroke(v, q, t + 1.6f, Role::Detail, 11, 3);
                p.stroke(v, q, t * 0.55f, Role::Line, 12);
                if (k == 1 && glow > 0.2f) p.light(q.x, q.y, 34, Role::Glow);
                if (rng.chance(0.4f)) {
                    Vec s {q.x + rng.range(-15, 15), q.y + up * rng.range(-3, 8)};
                    if (p.inside(s, 4)) p.stroke(q, s, t * 0.6f, Role::Detail, 11, 3);
                }
                v = q;
                t *= 0.82f;
            }
        }
    }

    /// Nested outlines that fade towards the middle
    void frames(Pen& p, float glow, Rng& rng) {
        float step = rng.range(7, 11), inset = step;
        int count = 0;
        for (; count < 5 && std::min(p.w, p.h) - 2 * inset > 10; ++count, inset += step) {
            Role role = count == 0 ? Role::Line : count < 3 ? Role::Detail : Role::Tile;
            p.frame(inset, inset, p.w - inset, p.h - inset, count == 0 ? 1.2f : 2.f, role, 11, count < 2 ? 2 : 3);
            step *= 1.12f;
        }
        float rest = std::min(p.w, p.h) - 2 * inset;
        if (count && rest > 6) {
            p.rect(inset, inset, p.w - inset, p.h - inset, Role::Tile, 10);
            if (glow > 0.2f) p.light(p.w / 2, p.h / 2, std::min({p.w, p.h, 150.f}), Role::Glow, 2);
        }
    }

    /// Plates with a band of warning stripes
    void stripes(Pen& p, float detail, Rng& rng) {
        float band = std::min(13.f, p.h * 0.3f), y = p.h > 70 ? p.h * rng.range(0.1f, 0.3f) : 2;
        p.rect(0, y - 2, p.w, y + band + 2, Role::Shade, 10);
        for (float x = 2; x + band * 2 <= (p.symmetric() ? p.w / 2 : p.w); x += band * 2) {
            // Two triangles form a slanted stripe.
            p.triangle(x, y, band, band, false, false, Role::Line, 12);
            p.triangle(x + band, y, band, band, true, true, Role::Line, 12);
        }
        float y0 = y + band + 6;
        if (p.h - y0 < 16 || detail < 0.2f) return;
        int n = std::max(1, static_cast<int>(std::lround(p.w / 52)));
        float w = p.w / n;
        for (int i = 0; i < (p.symmetric() ? (n + 1) / 2 : n); ++i) {
            p.rect(i * w + 3, y0, (i + 1) * w - 3, p.h - 5, Role::Tile, 10);
            p.rect(i * w + 3, p.h - 6.4f, (i + 1) * w - 3, p.h - 5, Role::Shine, 12, 3);
            p.rect(i * w + 3, y0, (i + 1) * w - 3, y0 + 2, Role::Shade, 12, 3);
            for (float x : {i * w + 8, (i + 1) * w - 8}) for (float by : {y0 + 6, p.h - 11}) p.disc(x, by, 3.4f, Role::Detail, 13);
        }
    }

    /// Earth: layers, stones and roots
    void soil(Pen& p, float detail, float density, Rng& rng) {
        for (float y = p.h * 0.6f; y > 14; y -= rng.range(20, 34)) p.rect(0, y - 9, p.w, y, Role::Shade, 9, 3);
        int n = std::max(2, static_cast<int>(p.reach() * p.h / 620 * (0.3f + density)));
        for (int i = 0; i < std::min(n, 500); ++i) {
            float s = rng.range(4, 15), x = rng.range(s, std::max(s + 1, p.reach() - s)), y = rng.range(s, std::max(s + 1, p.h - s - 7));
            float flat = rng.range(0.6f, 0.95f);
            if (x + s / 2 > p.w || y + s / 2 > p.h - 4) continue;
            auto stone = [&](float dx, float dy, float k, Role role, int order) {
                p.draw([&](Canvas& g) {
                    auto& o = g.disc({x + dx, y + dy}, s * k, role, ZT1, order, 2);
                    o.sy *= flat;
                });
            };
            stone(0.8f, -1.f, 1.05f, Role::Shade, 10);
            stone(0, 0, 1, Role::Tile, 11);
            if (s > 8) stone(-s * 0.12f, s * 0.14f, 0.5f, Role::Shine, 12);
        }
        for (int i = static_cast<int>(p.reach() / 45 * detail); i > 0; --i) {  // roots
            Vec v {rng.range(6, p.reach() - 4), p.h - 2};
            float t = 2.6f;
            for (int k = 0; k < 4; ++k, t *= 0.75f) {
                Vec q {v.x + rng.range(-7, 7), v.y - rng.range(6, 13)};
                if (!p.inside(q, 3)) break;
                p.stroke(v, q, t, Role::Detail, 13, 3);
                v = q;
            }
        }
    }

    /// A line through the middle of every row, with a cross in every cell
    void rails(Pen& p, Rng rng) {
        int const gold = p.h >= 85 ? 1 + rng.below(static_cast<int>(p.h / 30) - 2 > 0 ? static_cast<int>(p.h / 30) - 2 : 1) : -1;
        for (int row = 0; row * 30 + 29 < p.h; ++row) {
            float const y = row * 30 + 15.f;
            Role const role = row == gold ? Role::Accent : Role::Detail;
            p.rect(9, y - 1.3f, p.w - 9, y + 1.3f, role, 12, 1);
            for (float x = 15; x < p.reach() + 1; x += 30) {
                if (row == gold) p.rect(x - 4, y - 4, x + 4, y + 4, role, 13, 2);
                else p.rect(x - 1.3f, y - 7, x + 1.3f, y + 7, role, 13, 2), p.rect(x - 3, y - 3, x + 3, y + 3, role, 13, 3);
            }
        }
    }

    void hearts(Pen& p, float detail, Rng rng) {
        if (detail < 0.1f) return;
        float const size = std::min({p.w - 10, p.h - 10, 46.f});
        if (size < 16) return;
        float const step = size > 40 ? 90.f : 60.f;
        bool const centre = p.symmetric();
        for (float x = centre ? p.w / 2 : step / 2; x > size / 2 - 1 && x < p.w - size / 2 + 1; x += centre ? -step : step) {
            float const s = size * rng.range(0.6f, 1.f);
            p.draw([&](Canvas& c) { c.heart({x, p.h / 2}, s, Role::Detail, ZT1, 12, 2); });
        }
    }

    /// Old masonry: stones of every length, some of them missing or overgrown
    void stones(Pen& p, Rng& rng, float density) {
        for (float y = 1.5f; y + 9 < p.h;) {
            float const high = std::min(rng.range(12, 19), p.h - 1.5f - y);
            for (float x = 1.5f; x < p.reach();) {
                float x0 = x, x1 = std::min(x + rng.range(15, 38), p.w - 1.5f);
                float const pick = rng.unit();
                x = x1 + 1.6f;
                if (p.symmetric() && x1 > p.reach()) x1 = p.w - x0;
                if (pick > 0.72f + 0.3f * density || x1 - x0 < 4) continue;
                p.rect(x0, y, x1, y + high - 1.6f, Role::Tile, 10);
                p.rect(x0, y + high - 3, x1, y + high - 1.6f, Role::Shine, 12, 3), p.rect(x0, y, x1, y + 1.8f, Role::Shade, 12, 3);
                if (pick < 0.16f) p.rect(x0, y, x1, y + high - 1.6f, Role::Shade, 11, 3);
                else if (pick < 0.3f) p.disc((x0 + x1) / 2 - 3, y + high * 0.45f, 3, Role::Shade, 12, 4);
                else if (pick > 0.62f) p.rect(x0 + 2, y + high - 4, x0 + 2 + (x1 - x0) * 0.5f, y + high - 1.6f, Role::Detail, 13, 3);  // moss
            }
            y += high;
        }
    }

    /// Cut stones that light up inside the rock
    void gems(Pen& p, float detail, float glow, Rng& rng) {
        int const n = std::max(1, static_cast<int>(p.reach() * p.h / 2400 * (0.4f + detail)));
        for (int i = 0; i < std::min(n, 120); ++i) {
            float const w = rng.range(5, 10), up = w * rng.range(1.2f, 1.9f), down = w * 0.8f, x = rng.range(w + 3, std::max(w + 4, p.reach() - w)), y = rng.range(down + 3, std::max(down + 4, p.h - up - 3));
            if (x + w > p.w - 2 || y + up > p.h - 2) continue;
            Role const colour = rng.chance(0.4f) ? Role::Line : Role::Detail;
            p.triangle(x - w, y, w, up, false, false, colour, 12), p.triangle(x, y, w, up, true, false, colour, 12), p.triangle(x, y, w, up, true, false, Role::Shade, 13, 3);
            p.triangle(x - w, y - down, w, down, false, true, colour, 12), p.triangle(x, y - down, w, down, true, true, colour, 12), p.triangle(x - w, y - down, w, down, false, true, Role::Shade, 13, 3);
            if (glow > 0.2f && i % 2 == 0) p.light(x, y, 38, Role::Glow);
        }
    }

    /// Wheels that fit into each other, behind a row of rivets
    void gears(Pen& p, float detail, Rng& rng) {
        int const n = std::max(1, static_cast<int>(p.reach() * p.h / 3800 * (0.5f + detail)));
        std::vector<std::array<float, 3>> placed;
        for (int i = 0; i < std::min(n * 4, 160) && static_cast<int>(placed.size()) < n; ++i) {
            float const size = std::min(rng.range(24, 60), std::min(p.w, p.h) - 10), half = size * 0.56f;
            float const x = rng.range(half + 2, std::max(half + 3, p.reach() - half * 0.4f)), y = rng.range(half + 2, std::max(half + 3, p.h - half - 2)), turn = rng.range(0, 45);
            if (x + half > p.w || y + half > p.h) continue;
            if (p.symmetric() && x + half > p.reach()) continue;
            if (std::any_of(placed.begin(), placed.end(), [&](auto const& o) { return std::hypot(o[0] - x, o[1] - y) < o[2] + half * 0.9f; })) continue;
            placed.push_back({x, y, half});
            int const order = 10;
            for (int k = 0; k < 4; ++k) {  // one bar is two teeth
                float const a = (turn + k * 45) * 3.14159265f / 180, c = std::cos(a) * half, s = std::sin(a) * half;
                p.stroke({x - c, y - s}, {x + c, y + s}, size * 0.16f, Role::Detail, order);
            }
            p.disc(x, y, size * 0.86f, Role::Detail, order + 1, 2), p.disc(x, y, size * 0.6f, Role::Fill, order + 2, 2), p.disc(x, y, size * 0.5f, Role::Tile, order + 3, 2), p.disc(x, y, size * 0.2f, Role::Line, order + 4, 3), p.disc(x, y, size * 0.1f, Role::Fill, order + 5, 3);
        }
        for (float x = 9; x < p.reach() + 1; x += 15) for (float y : {6.f, p.h - 6}) p.disc(x, y, 2.6f, Role::Tile, 15, 4);
    }

    /// Squares like on an old screen; there are more of them near the ground
    void pixelRain(Pen& p, float density, Rng& rng) {
        constexpr float u = 7.5f;
        for (float y = u / 2; y + u < p.h; y += u) {
            float const chance = (0.1f + 0.5f * std::pow(1 - y / p.h, 1.6f)) * (0.4f + 0.6f * density);
            for (float x = u / 2; x < p.reach() - 1; x += u) {
                int n = 0;
                while (n < 4 && rng.chance(chance)) ++n;
                if (!n) continue;
                float const x1 = std::min(x + n * u, p.symmetric() ? p.reach() : p.w - u / 2);
                p.rect(x + 0.5f, y + 0.5f, x1 - 0.5f, y + u - 0.5f, rng.chance(0.14f) ? Role::Detail : Role::Tile, 10, rng.chance(0.5f) ? 2 : 3);
                x = x1;
            }
        }
    }

    /// Something boils in the lower half
    void bubbles(Pen& p, float glow, Rng& rng) {
        float const level = p.h * rng.range(0.3f, 0.5f);
        p.rect(0, 0, p.w, level, Role::Tile, 9);
        for (float x = 8; x < p.reach() + 4; x += 13) p.disc(x, level, rng.range(9, 17), Role::Tile, 9, 2);
        p.rect(0, level - 3, p.w, level - 1.6f, Role::Shine, 12, 3);
        int const n = static_cast<int>(p.reach() * p.h / 520);
        for (int i = 0; i < std::min(n, 160); ++i) {
            float const size = rng.range(3, 11), x = rng.range(size, std::max(size + 1, p.reach() - size / 2)), y = rng.range(size, std::max(size + 1, p.h - size));
            if (y + size > p.h || x + size > p.w) continue;
            p.draw([&](Canvas& c) { c.ring({x, y}, size, Role::Detail, ZT1, 12, 2); });
            if (size > 6) p.disc(x - size * 0.16f, y + size * 0.18f, size * 0.24f, Role::Line, 13, 3);
        }
        if (glow > 0.2f) p.light(p.w / 2, level * 0.5f, std::min({p.w, p.h, 150.f}), Role::Glow, 2);
    }

    /// Wooden planks with grain and nails between two beams
    void planks(Pen& p, float detail, Rng& rng) {
        int const n = std::max(2, static_cast<int>(std::lround(p.w / 15)));
        float const w = p.w / n;
        for (int i = 0; i < (p.symmetric() ? (n + 1) / 2 : n); ++i) {
            float const x = i * w;
            p.rect(x + 0.7f, 0, x + w - 0.7f, p.h, Role::Tile, 10);
            p.rect(x + 0.7f, 0, x + 2, p.h, Role::Shine, 11, 3);
            if (rng.chance(0.4f)) p.rect(x + 0.7f, 0, x + w - 0.7f, p.h, Role::Shade, 11, 3);
            if (detail < 0.2f) continue;
            float const y = rng.range(12, std::max(13.f, p.h - 30)), long_ = rng.range(10, 26);
            p.rect(x + w * 0.45f, y, x + w * 0.45f + 0.9f, y + long_, Role::Shade, 12, 3), p.disc(x + w * 0.45f, y - 3, 3.4f, Role::Shade, 12, 4);
        }
        if (p.h < 50) return;
        for (float y : {p.h * 0.13f, p.h * 0.87f - 7}) {
            p.rect(0, y, p.w, y + 7, Role::Fill, 13), p.rect(0, y + 5.4f, p.w, y + 6.6f, Role::Detail, 14, 3);
            for (float x = w / 2; x < p.reach() + 1; x += w) p.disc(x, y + 3, 2.2f, Role::Line, 14, 3);
        }
    }

    /// Diamonds in two colours with a button where they meet
    void diamonds(Pen& p, float detail) {
        int const nx = std::max(1, static_cast<int>(std::lround(p.w / 30))), ny = std::max(1, static_cast<int>(std::lround(p.h / 30)));
        float const sx = p.w / nx, sy = p.h / ny, side = std::min(sx, sy) * 0.66f;
        for (int y = 0; y < ny; ++y) for (int x = 0; x < (p.symmetric() ? (nx + 1) / 2 : nx); ++x) {
            float const cx = (x + 0.5f) * sx, cy = (y + 0.5f) * sy;
            auto tilted = [&](float size, Role role, int order, uint8_t priority) { p.draw([&](Canvas& c) { c.put(kBlock, {cx, cy}, size / 30, size / 30, role, ZT1, order, priority).rot = 45; }); };
            tilted(side, (x + y) % 2 ? Role::Detail : Role::Tile, 10, 2);
            if (detail > 0.3f) tilted(side * 0.62f, Role::Fill, 11, 3), tilted(side * 0.4f, (x + y) % 2 ? Role::Tile : Role::Detail, 12, 3);
            if (x && y) p.disc(x * sx, y * sy, 4, Role::Line, 12, 3);
        }
    }

    /// Lightning that is caught in the block
    void bolts(Pen& p, float detail, float glow, Rng& rng) {
        for (float y = 10; y < p.h - 12; y += rng.range(17, 30)) p.rect(5, y, p.w - 5, y + rng.range(5, 11), Role::Tile, 9, 3);  // clouds of rain
        int const n = std::max(1, static_cast<int>(p.reach() / 70 * (0.6f + detail)));
        for (int i = 0; i < std::min(n, 12); ++i) {
            float const step = std::max(9.f, p.h / 6);
            Vec v {p.reach() * (i + rng.range(0.25f, 0.75f)) / n, p.h - 4};
            for (int k = 0; v.y - step > 4; ++k) {
                Vec const q {v.x + (k % 2 ? -1.f : 1.f) * rng.range(5, 13), v.y - step * (k % 2 ? 0.6f : 1.1f)};
                if (!p.inside(q, 4) || (p.symmetric() && q.x > p.reach() - 1)) break;
                p.stroke(v, q, 4.2f, Role::Detail, 11), p.stroke(v, q, 1.7f, Role::Line, 12);
                if (k == 2 && glow > 0.2f) p.light(q.x, q.y, 46, Role::Glow);
                v = q;
            }
        }
    }

    /// Soft round clouds, piled up from the ground
    void cloudy(Pen& p, Rng& rng) {
        for (int row = 0; row < 3; ++row) {
            float const y = p.h * (0.16f + row * 0.28f);
            for (float x = rng.range(12, 30); x < p.reach() + 4; x += rng.range(20, 34) + row * 14) {
                float const size = std::min(rng.range(20, 38), 2 * std::min(y, p.h - y) - 2);
                p.disc(x, y, size, Role::Tile, 10 + row % 2, 2), p.disc(x - size * 0.1f, y + size * 0.12f, size * 0.6f, Role::Shine, 12, 3);
            }
        }
    }

    /// Claws went over it: long scratches, three at a time
    void slashes(Pen& p, float detail, float glow, Rng& rng) {
        int const n = std::max(1, static_cast<int>(p.reach() / 85 * (0.6f + detail)));
        for (int i = 0; i < n; ++i) {
            float const h = std::min(p.h - 14, rng.range(30, 74)), lean = h * rng.range(0.35f, 0.6f), y = rng.range(7, p.h - 7 - h), x = p.reach() * (i + rng.range(0.2f, 0.6f)) / n;
            for (int k = 0; k < 3; ++k) {
                float const cut = k == 1 ? 0.f : h * 0.14f;
                Vec const a {x + k * 9.f + lean * cut / h, y + cut}, b {x + k * 9.f + lean * (1 - cut / h), y + h - cut}, m {(a.x + b.x) / 2, (a.y + b.y) / 2};
                if (!p.inside(a, 5) || !p.inside(b, 5) || (p.symmetric() && b.x > p.reach() - 2)) continue;
                p.stroke(a, b, 1.6f, Role::Detail, 11), p.stroke({(a.x + m.x) / 2, (a.y + m.y) / 2}, {(b.x + m.x) / 2, (b.y + m.y) / 2}, 3.4f, Role::Line, 12);
                if (k == 1 && glow > 0.2f) p.light(m.x, m.y, 60, Role::Glow);
            }
        }
    }

    /// Rows of rolling waves, lighter towards the top
    void swell(Pen& p, float detail, Rng& rng) {
        float const length = 30;
        int row = 0;
        for (float y = 13; y < p.h - 12; y += 17, ++row) {
            float const phase = rng.range(0, 6.28f);
            auto at = [&](float x) { return Vec {x, y + std::sin(phase + x * 2 * kPi / length) * 3.4f}; };
            Role const role = row % 3 == 1 ? Role::Detail : Role::Tile;
            for (float x = 7; x + 7.5f < p.reach() + 1; x += 7.5f) p.stroke(at(x), at(x + 7.5f), row % 3 == 1 ? 2.f : 4.5f, role, 10 + row % 2, 2);
            if (rng.chance(0.3f + 0.5f * detail)) p.disc(rng.range(12, std::max(13.f, p.reach() - 8)), y + 8, rng.range(2.5f, 5), Role::Line, 12);
        }
    }

    /// What every large block gets: small corners, and light that falls across it
    void finish(Pen& p, Interior design, float detail, Rng rng) {
        if (detail < 0.35f) return;
        bool const calm = design == Interior::Plain || design == Interior::Tiles || design == Interior::Facets || design == Interior::Cracks || design == Interior::Hearts || design == Interior::Clouds || design == Interior::Gems;
        if (calm) for (bool top : {false, true}) {
            float const y = top ? p.h - 8.6f : 7.4f, length = std::min(13.f, p.w * 0.2f);
            p.rect(7.4f, y, 7.4f + length, y + 1.2f, Role::Detail, 16, 3), p.rect(7.4f, top ? p.h - 7.4f - length : 7.4f, 8.6f, top ? p.h - 7.4f : 7.4f + length, Role::Detail, 16, 3);
            p.disc(11.6f, top ? p.h - 11.6f : 11.6f, 2.4f, Role::Line, 16, 4);
            if (!p.symmetric()) p.rect(p.w - 7.4f - length, y, p.w - 7.4f, y + 1.2f, Role::Detail, 16, 3), p.rect(p.w - 8.6f, top ? p.h - 7.4f - length : 7.4f, p.w - 7.4f, top ? p.h - 7.4f : 7.4f + length, Role::Detail, 16, 3);
        }
        if (design == Interior::Soil || design == Interior::Stones || design == Interior::Bricks) return;
        float const slant = (p.h - 18) * 0.5f;
        for (float x = rng.range(10, 60); x + slant < p.reach() - 10; x += rng.range(110, 240)) {
            p.stroke({x, 9}, {x + slant, p.h - 9}, 9, Role::Shine, 16, 3);
            if (x + slant + 12 < p.reach() - 10) p.stroke({x + 12, 9}, {x + slant + 12, p.h - 9}, 3, Role::Shine, 16, 4);
        }
    }

    /// Calm surface: one thin inset line and a field of dots
    void lattice(Pen& p, float detail, Rng& rng) {
        if (std::min(p.w, p.h) > 34) p.frame(7, 7, p.w - 7, p.h - 7, 1, Role::Tile, 10);
        if (detail < 0.2f || p.h < 44) return;
        bool top = rng.chance(0.5f);
        int rows = std::min(4, static_cast<int>((p.h - 30) / 9));
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < 5 && 15 + c * 9 < p.reach() - 8; ++c) {
                p.disc(15.f + c * 9, top ? p.h - 15 - r * 9 : 15.f + r * 9, 3, Role::Detail, 11);
            }
        }
    }
}

    void drawInterior(Canvas& canvas, Box const& box, Interior design, float detail, float density, float glow, Rng rng) {
        Pen p(canvas, box);
        if (detail <= 0.01f) return;
        if (std::min(p.w, p.h) < 45 && design != Interior::Bricks && design != Interior::Facets && design != Interior::Stripes && design != Interior::Stones && design != Interior::Pixels && design != Interior::Diamonds) {
            // A single row or column: one long inset panel reads better than a tiny pattern.
            if (design != Interior::Soil && design != Interior::Cracks) {
                p.rect(6, 6, p.w - 6, p.h - 6, Role::Tile, 10);
                p.rect(6, p.h - 7.2f, p.w - 6, p.h - 6, Role::Shine, 12, 3), p.rect(6, 6, p.w - 6, 7.8f, Role::Shade, 12, 3);
                float const mid = p.h / 2;
                // Every design has a small drawing of its own
                if (p.w > 50) for (float x = 15; x < p.reach() + 1; x += 30) switch (static_cast<int>(design) % 5) {
                    case 0: p.disc(x, mid, 4, Role::Detail, 13); break;
                    case 1: p.rect(x - 6, mid - 1.2f, x + 6, mid + 1.2f, Role::Detail, 13), p.disc(x, mid, 4.4f, Role::Line, 14); break;
                    case 2: p.draw([&](Canvas& c) { c.put(kBlock, {x, mid}, 0.26f, 0.26f, Role::Detail, ZT1, 13, 3).rot = 45; }), p.disc(x, mid, 2.6f, Role::Fill, 14); break;
                    case 3: for (float k : {-4.5f, 0.f, 4.5f}) p.rect(x + k - 1, mid - 4, x + k + 1, mid + 4, Role::Detail, 13, 3); break;
                    default: p.disc(x, mid, 7, Role::Detail, 13), p.disc(x, mid, 4, Role::Fill, 14), p.rect(x + 9, mid - 0.7f, x + 21, mid + 0.7f, Role::Detail, 13);
                }
                else if (p.h <= 45 && p.w <= 45) p.disc(p.w / 2, mid, 8, Role::Detail, 13), p.disc(p.w / 2, mid, 4.5f, Role::Fill, 14), p.disc(p.w / 2, mid, 2, Role::Line, 15);
                else if (p.h > 50) for (float y = 15; y < p.h - 8; y += 30) p.rect(p.w / 2 - 1, y - 5, p.w / 2 + 1, y + 5, Role::Detail, 13), p.disc(p.w / 2, y, 4.4f, Role::Line, 14);
                return;
            }
        }
        switch (design) {
            case Interior::Panels: panels(p, detail, glow, rng); break;
            case Interior::Bricks: bricks(p, rng, density); break;
            case Interior::Facets: facets(p, rng, density); break;
            case Interior::Circuit: circuit(p, detail, glow, rng); break;
            case Interior::Ribs: ribs(p, rng); break;
            case Interior::Cracks: cracks(p, detail, glow, rng); break;
            case Interior::Frames: frames(p, glow, rng); break;
            case Interior::Stripes: stripes(p, detail, rng); break;
            case Interior::Soil: soil(p, detail, density, rng); break;
            case Interior::Lattice: lattice(p, detail, rng); break;
            case Interior::Rails: rails(p, rng); break;
            case Interior::Hearts: hearts(p, detail, rng); break;
            case Interior::Stones: stones(p, rng, density); break;
            case Interior::Gems: facets(p, rng, density * 0.5f), gems(p, detail, glow, rng); break;
            case Interior::Gears: gears(p, detail, rng); break;
            case Interior::Pixels: pixelRain(p, density, rng); break;
            case Interior::Bubbles: bubbles(p, glow, rng); break;
            case Interior::Planks: planks(p, detail, rng); break;
            case Interior::Diamonds: diamonds(p, detail); break;
            case Interior::Bolts: bolts(p, detail, glow, rng); break;
            case Interior::Clouds: cloudy(p, rng); break;
            case Interior::Slashes: slashes(p, detail, glow, rng); break;
            case Interior::Swell: swell(p, detail, rng); break;
            case Interior::Tiles:
            case Interior::Plain: break;
        }
        if (std::min(p.w, p.h) >= 45) finish(p, design, detail, rng.fork(99));
        // Light from above: brighter at the top, darker at the bottom
        if (p.h >= 45) {
            p.draw([&](Canvas& g) { g.fade(0, p.w, 0, std::min(p.h * 0.6f, 120.f), Role::Shade, ZT1, 17, 1); });
            p.draw([&](Canvas& g) { g.fade(0, p.w, p.h, -std::min(p.h * 0.35f, 46.f), Role::Shine, ZT1, 17, 2); });
        }
    }
}
