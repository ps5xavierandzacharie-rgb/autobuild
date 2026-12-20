#pragma once
// Drawing primitives shared by the block decoration and the background scenes.
#include "DecorationDatabase.hpp"
#include "LevelAnalyzer.hpp"
#include "StylePresets.hpp"
#include <climits>

namespace yfad {
    constexpr float kPi = 3.14159265f;
    constexpr int kBlock = 211, kSlope = 693, kSlopeWide = 694, kDisc = 3637, kRing = 3636;
    constexpr int kGradient = 503, kGradientCorner = 504, kGradientTall = 1011;
    constexpr int kOrbS = 1887, kOrbM = 1886, kOrbL = 1888;
    /// While playing, the game stops drawing an object once its centre is 100-200 units off screen,
    /// in both directions (measured in 2.2091). Anything larger would pop in and out of view.
    constexpr float kMaxSize = 190.f;

    struct Vec { float x, y; };
    inline int cellOf(float v) { return static_cast<int>(std::floor(v / kCell)); }

    /// Picks objects from a pool without repeating itself.
    class Picker {
        std::vector<ObjectDef const*> m_pool;
        int m_last = -1, m_prev = -1;
    public:
        explicit Picker(std::vector<ObjectDef const*> pool) : m_pool(std::move(pool)) {}
        bool empty() const { return m_pool.empty(); }
        std::vector<ObjectDef const*> const& pool() const { return m_pool; }
        ObjectDef const* pick(Rng& rng) {
            if (m_pool.empty()) return nullptr;
            int n = static_cast<int>(m_pool.size()), i = rng.below(n);
            for (int tries = 0; tries < 4 && ((i == m_last && n > 1) || (i == m_prev && n > 2)); ++tries) i = rng.below(n);
            m_prev = m_last;
            m_last = i;
            return m_pool[i];
        }
    };

    class Canvas {
    public:
        std::vector<Placement> out;

        Placement& put(int id, Vec p, float sx, float sy, Role role, int8_t z, int order, uint8_t priority) {
            Placement o;
            o.id = id;
            o.x = p.x; o.y = p.y;
            o.sx = sx; o.sy = sy;
            o.base = role;
            o.zLayer = z;
            o.zOrder = static_cast<int16_t>(order);
            o.priority = priority;
            o.highDetail = priority >= 2;  // hidden by the game's Low Detail Mode
            return out.emplace_back(o);
        }

        Placement& put(ObjectDef const& d, Vec p, float scale, int8_t z, int order, uint8_t priority) {
            auto& o = put(d.id, p, scale, scale, d.base, z, order, priority);
            o.detail = d.detail;
            return o;
        }

        Placement& rect(float x0, float y0, float x1, float y1, Role role, int8_t z, int order, uint8_t priority) {
            return put(kBlock, {(x0 + x1) / 2, (y0 + y1) / 2}, (x1 - x0) / kCell, (y1 - y0) / kCell, role, z, order, priority);
        }

        Placement& disc(Vec p, float diameter, Role role, int8_t z, int order, uint8_t priority) {
            return put(kDisc, p, diameter / 50, diameter / 50, role, z, order, priority);
        }
        Placement& ring(Vec p, float diameter, Role role, int8_t z, int order, uint8_t priority) {
            return put(kRing, p, diameter / 50, diameter / 50, role, z, order, priority);
        }
        Placement& orb(Vec p, float diameter, Role role, int8_t z, int order, uint8_t priority) {
            return put(kOrbL, p, diameter / 60, diameter / 60, role, z, order, priority);
        }

        /// A heart of square pixels
        void heart(Vec p, float size, Role role, int8_t z, int order, uint8_t priority) {
            float const u = size / 7;
            auto row = [&](float c0, float c1, float r0, float r1) { rect(p.x + c0 * u, p.y + r0 * u, p.x + c1 * u, p.y + r1 * u, role, z, order, priority); };
            row(-2.5f, -0.5f, 2, 3), row(0.5f, 2.5f, 2, 3), row(-3.5f, 3.5f, 0, 2);
            row(-2.5f, 2.5f, -1, 0), row(-1.5f, 1.5f, -2, -1), row(-0.5f, 0.5f, -3, -2);
        }

        /// Right triangle in a w x h box. Solid corner: lower right, or lower left when mirrored.
        Placement& triangle(float x0, float y0, float w, float h, bool mirrored, bool upsideDown, Role role, int8_t z, int order, uint8_t priority) {
            auto& o = put(kSlope, {x0 + w / 2, y0 + h / 2}, w / 30, h / 30, role, z, order, priority);
            o.flipX = mirrored;
            o.flipY = upsideDown;
            return o;
        }

        /// Stretches an object along p0-p1 so that it extends `depth` in the direction of n.
        Placement& strip(int id, float w, float h, Vec p0, Vec p1, Vec n, float depth, Role role, int8_t z, int order, uint8_t priority) {
            float len = std::hypot(p1.x - p0.x, p1.y - p0.y);
            Vec centre {(p0.x + p1.x) / 2 + n.x * depth / 2, (p0.y + p1.y) / 2 + n.y * depth / 2};
            auto& o = put(id, centre, len / w, depth / h, role, z, order, priority);
            o.rot = std::atan2(n.x, n.y) * 180.f / kPi;
            return o;
        }

        /// A straight line with its centre on p0-p1.
        Placement& stroke(Vec p0, Vec p1, float width, Role role, int8_t z, int order, uint8_t priority) {
            float len = std::max(0.01f, std::hypot(p1.x - p0.x, p1.y - p0.y));
            Vec n {-(p1.y - p0.y) / len, (p1.x - p0.x) / len}, s {n.x * width / 2, n.y * width / 2};
            return strip(kBlock, 30, 30, {p0.x - s.x, p0.y - s.y}, {p1.x - s.x, p1.y - s.y}, n, width, role, z, order, priority);
        }

        /// Gradient that is strongest at y and fades out over `height` (negative = downwards).
        void fade(float x0, float x1, float y, float height, Role role, int8_t z, int order, uint8_t priority) {
            strip(kGradient, 30, 20, {x0, y}, {x1, y}, {0, height > 0 ? 1.f : -1.f}, std::abs(height), role, z, order, priority);
        }

        /// Cuts everything that is too wide or too high into equal parts.
        void splitLarge() {
            std::vector<Placement> parts;
            parts.reserve(out.size());
            for (auto const& o : out) {
                bool block = o.id == kBlock, gradient = o.id == kGradient || o.id == kGradientTall;
                float rad = o.rot * kPi / 180, cs = std::cos(rad), sn = std::sin(rad), reach = std::max(std::abs(cs), std::abs(sn));
                auto count = [&](float size) { return std::max(1, static_cast<int>(std::ceil(size * reach / kMaxSize - 0.001f))); };
                float w = o.sx * 30, h = o.sy * 30;
                // Only a plain block can be cut across; a gradient would start again in every part.
                int nx = block || gradient ? count(w) : 1, ny = block ? count(h) : 1;
                for (int i = 0; i < nx; ++i) {
                    for (int k = 0; k < ny; ++k) {
                        auto part = o;
                        float lx = (i - (nx - 1) / 2.f) * w / nx, ly = (k - (ny - 1) / 2.f) * h / ny;
                        part.sx = o.sx / nx;
                        part.sy = o.sy / ny;
                        part.x = o.x + lx * cs + ly * sn;
                        part.y = o.y - lx * sn + ly * cs;
                        parts.push_back(part);
                    }
                }
            }
            out = std::move(parts);
        }
    };
}
