#include "DecorationGenerator.hpp"
#include "Interiors.hpp"
#include "Scenes.hpp"
#include <map>
#include <set>

namespace yfad {
namespace {
    constexpr int kNone = INT32_MIN;

    class Builder : Canvas {
        Analysis const& a;      // what is decorated
        Analysis const& whole;  // what the background is made for
        GenerationConfig const& cfg;
        StyleDef const& style;
        Rng root;
        std::vector<uint8_t> used;  // open cells that already hold generated decoration

        float density, detail, glow, background, randomness;

    public:
        Builder(Analysis const& analysis, Analysis const& level, GenerationConfig const& config)
            : a(analysis), whole(level), cfg(config), style(config.styleDef()), root(config.seed), used(analysis.grid.size(), 0) {
            auto pct = [](float v) { return std::clamp(v, 0.f, 100.f) / 100.f; };
            density = pct(cfg.density);
            detail = pct(cfg.detail);
            glow = pct(cfg.glow);
            background = pct(cfg.background);
            randomness = pct(cfg.randomness);
        }

        std::vector<Placement> run() {
            if (a.empty()) return {};
            structures();
            platforms();
            slopes();
            spikes();
            if (!cfg.onlyBackground) {
                groundSurface();
                gameplayHighlights();
            }
            size_t first = out.size();
            if (background > 0.01f) drawScenes(*this, whole, cfg, root.fork(0xBAC));
            for (size_t i = first; i < out.size(); ++i) out[i].backdrop = true;
            if (!cfg.onlyBackground) floating();
            splitLarge();
            return std::move(out);
        }

    private:
        // ---------------------------------------------------------------- helpers
        Picker pool(Category category) const {
            auto objects = DecorationDatabase::get().query(category, cfg.style);
            std::erase_if(objects, [&](auto* o) { return cfg.disabledObjects.contains(o->id); });
            return Picker(std::move(objects));
        }

        float pace(float x) const {  // decoration builds up along with the level
            return 0.75f + 0.5f * a.sections[a.sectionAt(x)].intensity;
        }

        /// A block cell that may be covered: static, visible and not decorated by the user.
        bool paintable(int c, int r) const {
            return (a.at(c, r) & (CellSolid | CellHazard | CellDecorated | CellDynamic)) == CellSolid;
        }

        /// An open cell without gameplay, existing or generated decoration.
        bool free(int c, int r) const {
            return a.inside(c, r) && !(a.at(c, r) & ~CellBackground) && !used[a.index(c, r)];
        }

        bool gameplayNear(int c, int r) const {
            for (int dc = -1; dc <= 1; ++dc) if (a.at(c + dc, r) & (CellHazard | CellInteractive)) return true;
            return false;
        }

        void occupy(float x, float y, float w, float h) {
            for (int r = cellOf(y - h / 2 + 2); r <= cellOf(y + h / 2 - 2); ++r) {
                for (int c = cellOf(x - w / 2 + 2); c <= cellOf(x + w / 2 - 2); ++c) {
                    if (a.inside(c, r)) used[a.index(c, r)] = 1;
                }
            }
        }

        bool clear(Vec p, float size) const {
            for (int r = cellOf(p.y - size / 2); r <= cellOf(p.y + size / 2); ++r) {
                for (int c = cellOf(p.x - size / 2); c <= cellOf(p.x + size / 2); ++c) if (!free(c, r)) return false;
            }
            return true;
        }

        void line(Vec p0, Vec p1, Vec inward, float width, Role role, int16_t order, uint8_t priority) {
            strip(kBlock, 30, 30, p0, p1, inward, width, role, ZT1, order, priority);
        }
        void outerGlow(Vec p0, Vec p1, Vec outward, float depth) {
            strip(kGradient, 30, 20, p0, p1, outward, depth, Role::Glow, ZB2, -5, 1);
        }

        float glowDepth() const { return style.outerGlow * (8.f + 34.f * glow); }

        // ---------------------------------------------------------------- structures
        /// Random stream of one cell. Mirrored cells share it, which makes the result symmetric.
        static Rng cellRng(Rng const& base, Structure const& s, int c, int r, bool mirror) {
            int cc = c - s.c0;
            if (mirror) cc = std::min(cc, s.c1 - c);
            return base.fork(static_cast<uint64_t>(cc) * 7919 + static_cast<uint64_t>(r - s.r0) * 104729 + 17);
        }
        static bool mirroredSide(Structure const& s, int c, bool mirror) { return mirror && c - s.c0 > s.c1 - c; }

        void structures() {
            auto tiles = pool(Category::Tile);
            auto motifs = pool(Category::Motif);
            auto surface = pool(Category::Surface);
            auto hanging = pool(Category::Hanging);
            size_t lastDesign = 99, designs = style.interiors.size();

            for (auto const& s : a.structures) {
                Rng rng = root.fork(static_cast<uint64_t>(s.c0 + 100000) * 4099 + static_cast<uint64_t>(s.r0 + 1000) * 31 + s.cells.size());
                bool mirror = cfg.symmetry && s.symmetric && s.width() > 1;
                float amount = pace((s.c0 + s.c1 + 1) * kCell / 2);

                // The design follows the section; randomness allows deviations. Never twice in a row.
                size_t design = static_cast<size_t>(s.section) % designs;
                if (rng.chance(0.35f + 0.6f * randomness)) design = static_cast<size_t>(rng.below(static_cast<int>(designs)));
                if (design == lastDesign && designs > 1) design = (design + 1) % designs;
                lastDesign = design;
                auto interior = style.interiors[design];

                for (auto const& b : boxes(s, mirror)) {
                    rect(b.x0, b.y0, b.x1, b.y1, Role::Fill, ZT1, 8, 0);
                    // Boxes that mirror each other share their random numbers.
                    float side = mirror ? std::min(b.x0 - s.c0 * kCell, (s.c1 + 1) * kCell - b.x1) : b.x0 - s.c0 * kCell;
                    auto salt = static_cast<uint64_t>(std::lround(side)) * 31 + static_cast<uint64_t>(std::lround(b.y0 - s.r0 * kCell)) * 8191;
                    drawInterior(*this, b, interior, detail, std::min(1.f, density * amount), glow, rng.fork(salt + 7));
                }
                if (interior == Interior::Tiles || interior == Interior::Cracks) texture(s, style.patterns[rng.below(static_cast<int>(style.patterns.size()))], tiles, rng.fork(1), mirror, amount);

                edges(s, rng.fork(2), mirror, amount, surface, hanging);
                bool calm = interior == Interior::Plain || interior == Interior::Tiles || interior == Interior::Facets || interior == Interior::Cracks || interior == Interior::Lattice;
                if (calm) centrepieces(s, motifs, rng.fork(3), mirror, amount);
                supports(s, rng.fork(4));
            }
        }

        /// Takes the largest part that is left, until nothing is.
        std::vector<Box> pieces(Structure const& s) const {
            constexpr int kWide = 9, kHigh = 5;
            int w = s.width(), h = s.height();
            std::vector<uint8_t> left(static_cast<size_t>(w * h));
            for (int r = 0; r < h; ++r) for (int c = 0; c < w; ++c) {
                int x = s.c0 + c, y = s.r0 + r;
                left[r * w + c] = paintable(x, y) && a.owner[a.index(x, y)] == s.id;
            }
            std::vector<Box> out;
            for (int goal = kWide * kHigh; goal > 0;) {
                // All parts of the best size in one go; the next size is whatever was the best of the rest.
                int rest = 0;
                for (int r = 0; r < h; ++r) for (int c = 0; c < w; ++c) {
                    int width = kWide, best = 0, bw = 0, bh = 0;
                    for (int k = 0; k < kHigh && r + k < h; ++k) {
                        int free = 0;
                        while (free < width && c + free < w && left[(r + k) * w + c + free]) ++free;
                        width = std::min(width, free);
                        if (!width) break;
                        if (width * (k + 1) > best) best = width * (k + 1), bw = width, bh = k + 1;
                    }
                    if (best < goal) { rest = std::max(rest, best); continue; }
                    for (int k = 0; k < bh; ++k) std::fill_n(left.begin() + (r + k) * w + c, bw, uint8_t {0});
                    float x = (s.c0 + c) * kCell, y = (s.r0 + r) * kCell;
                    out.push_back({x, y, x + bw * kCell, y + bh * kCell, cfg.symmetry, false});
                }
                goal = std::min(rest, goal - 1);
            }
            return out;
        }

        /// Divides the blocks into rectangles. The result is symmetric when the structure is.
        std::vector<Box> boxes(Structure const& s, bool mirror) const {
            struct Run { int c0, c1, r0, r1; };
            std::vector<Run> open, done;
            for (int r = s.r0; r <= s.r1 + 1; ++r) {
                std::vector<Run> next;
                for (int c = s.c0; r <= s.r1 && c <= s.c1; ++c) {
                    auto mine = [&](int x) { return x <= s.c1 && paintable(x, r) && a.owner[a.index(x, r)] == s.id; };
                    if (!mine(c)) continue;
                    int e = c;
                    while (mine(e + 1)) ++e;
                    next.push_back({c, e, r, r});
                    c = e;
                }
                for (auto const& o : open) {
                    auto it = std::find_if(next.begin(), next.end(), [&](Run const& n) { return n.c0 == o.c0 && n.c1 == o.c1; });
                    if (it != next.end() && it->r1 - o.r0 < 40) it->r0 = o.r0;
                    else done.push_back(o);
                }
                open = std::move(next);
            }
            std::vector<Box> out;
            // Rugged terrain falls apart in rows of one block; large parts look better there.
            size_t flat = 0;
            for (auto const& d : done) if (d.r0 == d.r1 && d.c1 - d.c0 >= 2) flat += d.c1 - d.c0 + 1;
            if (!mirror && s.height() > 2 && s.cells.size() <= 6000 && flat * 4 > s.cells.size()) return pieces(s);
            for (auto const& d : done) {
                int left = d.c0 - s.c0, right = s.c1 - d.c1;
                // Very long blocks are divided, which also gives every part its own drawing.
                int parts = std::max(1, (d.c1 - d.c0 + 1) / 24);
                if (mirror && parts > 1 && parts % 2 == 0) ++parts;
                float x0 = d.c0 * kCell, w = (d.c1 - d.c0 + 1) * kCell / parts;
                for (int i = 0; i < parts; ++i) {
                    bool same = mirror && left == right;
                    bool centre = same && i * 2 + 1 == parts;
                    bool flipped = mirror && !centre && (same ? i * 2 + 1 > parts : left > right);
                    out.push_back({x0 + w * i, d.r0 * kCell, x0 + w * (i + 1), (d.r1 + 1) * kCell, centre || (cfg.symmetry && !mirror && parts == 1), flipped});
                }
            }
            return out;
        }

        /// Pillars, chains or light behind floating structures. They explain why a block is where it is.
        void supports(Structure const& s, Rng rng) {
            if (cfg.onlyBackground || style.support == Support::None || density < 0.1f || s.width() < 2) return;
            int c0 = kNone, c1 = kNone;
            for (int c = s.c0; c <= s.c1; ++c) if (a.solid(c, s.r0) && paintable(c, s.r0)) { if (c0 == kNone) c0 = c; c1 = c; }
            if (c0 == kNone) return;
            float left = c0 * kCell, right = (c1 + 1) * kCell, bottom = s.r0 * kCell, roof = (s.r1 + 1) * kCell;
            auto pair = [&](auto&& fn) {
                float inset = std::min(22.f, (right - left) * 0.22f);
                fn(left + inset);
                fn(right - inset);
                if (right - left > 260) fn((left + right) / 2);
            };
            switch (style.support) {
                case Support::Pillar: {
                    int r = s.r0 - 1;
                    while (r >= 0 && s.r0 - r < 14 && !a.solid(c0, r)) --r;
                    float foot = r < 0 ? 0 : (r + 1) * kCell;
                    if (s.r0 <= 0 || bottom - foot < 20 || bottom - foot > 400) return;
                    pair([&](float x) {
                        rect(x - 6, foot, x + 6, bottom + 2, Role::Near, ZB3, 30, 1);
                        rect(x - 4.5f, foot, x - 3, bottom, Role::BgA, ZB3, 31, 3);
                        rect(x + 2, foot, x + 6, bottom, Role::Shade, ZB3, 31, 3);
                        rect(x - 11, bottom - 7, x + 11, bottom + 1, Role::Near, ZB3, 32, 2);
                        for (float y = foot + 24; y < bottom - 14; y += 34) rect(x - 7.5f, y, x + 7.5f, y + 3, Role::BgA, ZB3, 32, 3);
                    });
                    if (right - left < 260) {
                        float inset = std::min(22.f, (right - left) * 0.22f), l = left + inset, e = right - inset;
                        for (float y = foot; y + 30 < bottom; y += 60) {
                            float t = std::min(y + 60, bottom);
                            stroke({l, y}, {e, t}, 2.5f, Role::Near, ZB3, 29, 3);
                            stroke({e, y}, {l, t}, 2.5f, Role::Near, ZB3, 29, 3);
                        }
                    }
                    break;
                }
                case Support::Chains: {
                    if (s.r0 <= 1) return;
                    int r = s.r1 + 1;
                    while (r - s.r1 < 9 && !a.solid((c0 + c1) / 2, r)) ++r;
                    float up = std::min(r * kCell, roof + 240);
                    pair([&](float x) {
                        for (float y = roof + 5; y < up; y += 12) {
                            auto& o = ring({x, y}, 10, Role::BgA, ZB3, 30, 2);
                            o.sx *= 0.6f;
                            o.sy *= 1.5f;
                        }
                        disc({x, roof + 2}, 9, Role::BgA, ZB3, 31, 2);
                    });
                    break;
                }
                case Support::Light: {
                    if (s.r0 <= 0 || glow < 0.05f) return;
                    float depth = std::min(bottom, rng.range(90, 150));
                    fade(left + 4, right - 4, bottom, -depth, Role::Haze, ZB2, -8, 2);
                    break;
                }
                case Support::None: break;
            }
        }

        static bool patternHas(Pattern p, Structure const& s, int c, int r, bool mirror, Rng& rng) {
            int x = c - s.c0, y = r - s.r0;
            if (mirror) x = std::min(x, s.c1 - c);
            int edge = std::min({c - s.c0, s.c1 - c, r - s.r0, s.r1 - r});
            switch (p) {
                case Pattern::Plain: return false;
                case Pattern::Full: return true;
                case Pattern::Checker: return (x + y) % 2 == 0;
                case Pattern::Diagonal: return (x + y) % 3 == 0;
                case Pattern::Rows: return y % 3 == 1 || s.height() == 1;
                case Pattern::Columns: return x % 3 == 1 || s.width() == 1;
                case Pattern::Frame: return edge == 0;
                case Pattern::Core: return edge >= 1;
                case Pattern::Scatter: return rng.chance(0.45f);
            }
            return false;
        }

        void texture(Structure const& s, Pattern pattern, Picker& tiles, Rng rng, bool mirror, float amount) {
            if (tiles.empty() || pattern == Pattern::Plain || detail <= 0.f || density <= 0.f) return;
            // One family per structure: neighbouring ids with the same colours belong together.
            auto const* lead = tiles.pick(rng);
            std::vector<ObjectDef const*> family;
            for (auto* t : tiles.pool()) {
                if (std::abs(t->id - lead->id) <= 8 && t->base == lead->base && t->detail == lead->detail) family.push_back(t);
            }
            // The style's preference and the sliders decide how much of the pattern remains.
            float keep = std::min(1.f, (0.15f + 1.1f * detail) * (0.35f + 0.65f * style.tiles) * (0.6f + 0.6f * density) * amount);
            for (auto cell : s.cells) {
                if (!paintable(cell.c, cell.r)) continue;
                Rng r = cellRng(rng, s, cell.c, cell.r, mirror);
                if (!patternHas(pattern, s, cell.c, cell.r, mirror, r) || !r.chance(keep)) continue;
                auto const& t = *family[r.below(static_cast<int>(family.size()))];
                auto& o = put(t, {(cell.c + 0.5f) * kCell, (cell.r + 0.5f) * kCell}, 1, ZT1, 10, 2);
                o.flipX = r.chance(randomness * 0.5f) != mirroredSide(s, cell.c, mirror);
            }
        }

        struct Side { int dc, dr; };

        bool exposed(int c, int r, Side d) const {
            if (!paintable(c, r)) return false;
            int nc = c + d.dc, nr = r + d.dr;
            if (nr < 0 && r >= 0) return false;  // rests on the ground
            return !(a.at(nc, nr) & (CellSolid | CellSlope));
        }

        void edges(Structure const& s, Rng rng, bool mirror, float amount, Picker& surface, Picker& hanging) {
            constexpr Side sides[] {{0, 1}, {0, -1}, {-1, 0}, {1, 0}};
            auto mine = [&](int c, int r) { return a.inside(c, r) && a.owner[a.index(c, r)] == s.id; };
            for (auto d : sides) {
                bool horizontal = d.dr != 0;
                int outer0 = horizontal ? s.r0 : s.c0, outer1 = horizontal ? s.r1 : s.c1;
                int inner0 = horizontal ? s.c0 : s.r0, inner1 = horizontal ? s.c1 : s.r1;
                for (int u = outer0; u <= outer1; ++u) {
                    int start = kNone;
                    for (int v = inner0; v <= inner1 + 1; ++v) {
                        int c = horizontal ? v : u, r = horizontal ? u : v;
                        bool on = v <= inner1 && mine(c, r) && exposed(c, r, d);
                        if (on && start == kNone) start = v;
                        if (!on && start != kNone) {
                            edgeRun(s, d, u, start, v - 1, rng, mirror, amount, surface, hanging);
                            start = kNone;
                        }
                    }
                }
            }
        }

        /// One uninterrupted stretch of outline. u is the row (or column), v0-v1 the cells along it.
        void edgeRun(Structure const& s, Side d, int u, int v0, int v1, Rng const& rng, bool mirror, float amount, Picker& surface, Picker& hanging) {
            bool horizontal = d.dr != 0;
            Vec n {static_cast<float>(d.dc), static_cast<float>(d.dr)}, in {-n.x, -n.y};
            float fixed = (u + (d.dc + d.dr > 0 ? 1 : 0)) * kCell;
            auto at = [&](float v, float inset) {
                return horizontal ? Vec {v, fixed + in.y * inset} : Vec {fixed + in.x * inset, v};
            };
            float a0 = v0 * kCell, a1 = (v1 + 1) * kCell;
            // Does the block end here (outer corner) or does it continue?
            auto solidAt = [&](int v) { return horizontal ? a.solid(v, u) : a.solid(u, v); };
            bool end0 = !solidAt(v0 - 1), end1 = !solidAt(v1 + 1);

            line(at(a0, 0), at(a1, 0), in, style.lineWidth, Role::Line, 20, 0);

            if (detail > 0.15f) {
                // Thicker pieces around the corners give the outline weight.
                float length = std::min(13.f, (a1 - a0) * 0.3f), t = style.lineWidth + 2.2f;
                if (end0) line(at(a0, 0), at(a0 + length, 0), in, t, Role::Line, 21, 1);
                if (end1) line(at(a1 - length, 0), at(a1, 0), in, t, Role::Line, 21, 1);
            }
            if (d.dr > 0) trim(s, at, v0, v1, rng.fork(static_cast<uint64_t>(u - s.r0) + 900), mirror, amount);

            if (d.dr > 0 && style.trim == Trim::None && detail > 0.4f) {  // small studs under the top edge
                float const y = fixed - style.lineWidth - 1.6f;
                for (int v = v0; v <= v1; ++v) for (float k : {7.5f, 22.5f}) rect(v * kCell + k - 2.5f, y - 1.6f, v * kCell + k + 2.5f, y, Role::Line, ZT1, 19, 3);
            }
            if (style.innerLine && detail > 0.3f) {
                float inset = style.lineWidth + 3.f;
                float b0 = a0 + (end0 ? inset : 0), b1 = a1 - (end1 ? inset : 0);
                if (b1 - b0 > 8) line(at(b0, inset), at(b1, inset), in, 1.f, Role::Detail, 18, 2);
            }
            if (style.innerGlow > 0 && glow > 0.05f) {
                // The gradient is bright at its base, so it is turned to shine inwards from the edge.
                float depth = (6.f + 16.f * glow) * style.innerGlow;
                strip(kGradient, 30, 20, at(a0, 0), at(a1, 0), in, depth, Role::Detail, ZT1, 15, 2);
            }

            outerGlowRun(d, u, v0, v1, end0, end1, at);

            if (d.dr > 0) garnish(s, u + 1, v0, v1, true, rng, mirror, amount * style.surface, surface);
            if (d.dr < 0) garnish(s, u - 1, v0, v1, false, rng, mirror, amount * style.hanging, hanging);
        }

        /// Decoration along the top edge, inside the block: grass, lava drips, snow or tabs.
        template <class At>
        void trim(Structure const& s, At const& at, int v0, int v1, Rng const& rng, bool mirror, float amount) {
            float chance = std::min(1.f, (0.25f + 0.75f * detail) * (0.4f + 0.8f * density) * amount);
            if (style.trim == Trim::None || detail < 0.1f) return;
            float y = at(0, 0).y;
            for (int v = v0; v <= v1; ++v) {
                // The cell on the axis of symmetry is drawn twice, each time only the outer half.
                bool axis = mirror && v - s.c0 == s.c1 - v;
                for (int pass = 0; pass < (axis ? 2 : 1); ++pass) trimCell(v, y, pass == 1 || mirroredSide(s, v, mirror), axis ? 14.f : 31.f, chance, cellRng(rng, s, v, s.r0, mirror));
            }
        }

        void trimCell(int v, float y, bool flip, float limit, float chance, Rng r) {
            {
                // Positions are measured from the side that the mirror image shares.
                auto px = [&](float x) { return flip ? (v + 1) * kCell - x : v * kCell + x; };
                auto bar = [&](float l, float e, float top, float bottom, Role role, int order) { rect(std::min(px(l), px(e)), y - bottom, std::max(px(l), px(e)), y - top, role, ZT1, order, 2); };
                switch (style.trim) {
                    case Trim::Teeth:
                        for (int i = 0; i < 4; ++i) {
                            float h = r.range(4, 13), w = 3.75f;
                            if (!r.chance(chance) || (i + 1) * 7.5f > limit + 2) continue;
                            for (int side : {0, 1}) {
                                float l = i * 7.5f + side * w, e = l + w, x = std::min(px(l), px(e));
                                triangle(x, y - h - 1, w, h, (side == 1) != flip, true, Role::Line, ZT1, 19, 2);
                            }
                        }
                        break;
                    case Trim::Drips:
                        for (int i = 0; i < 3; ++i) {
                            float w = r.range(2.6f, 5), h = r.range(4, 17), c = i * 10 + r.range(3, 7);
                            if (!r.chance(chance) || c > limit) continue;
                            bar(c - w / 2, c + w / 2, 0, h, Role::Line, 19);
                            disc({px(c), y - h}, w * 1.25f, Role::Line, ZT1, 19, 3);
                        }
                        break;
                    case Trim::Tabs: {
                        float l = r.range(3, 11), e = l + r.range(8, 16);
                        if (limit < 30) l = 8, e = 22;
                        if (r.chance(chance)) bar(l, e, 0, style.lineWidth + 3.5f, Role::Line, 19);
                        if (r.chance(chance * 0.6f)) bar(l + 2, e - 2, style.lineWidth + 5, style.lineWidth + 6.5f, Role::Detail, 19);
                        break;
                    }
                    case Trim::Snow:
                        bar(0, 30, 0, 5, Role::Line, 19);
                        for (int i = 0; i < 3; ++i) {
                            float size = r.range(7, 12);
                            if (5.f + i * 10 > limit) continue;
                            disc({px(5.f + i * 10), y - 5}, size * 0.8f, Role::Line, ZT1, 19, 2);
                            if (r.chance(chance * 0.5f)) bar(4.f + i * 10, 6.f + i * 10, 5, 5 + r.range(5, 12), Role::Line, 19);
                        }
                        break;
                    case Trim::None: break;
                }
            }
        }

        template <class At>
        void outerGlowRun(Side d, int u, int v0, int v1, bool end0, bool end1, At const& at) {
            float depth = glowDepth();
            if (glow <= 0.02f || depth < 4) return;
            bool horizontal = d.dr != 0;
            Vec n {static_cast<float>(d.dc), static_cast<float>(d.dr)};
            auto blocked = [&](int v) {
                int c = (horizontal ? v : u) + d.dc, r = (horizontal ? u : v) + d.dr;
                return (a.at(c, r) & (CellDecorated | CellSolid)) != 0;
            };
            int start = kNone;
            for (int v = v0; v <= v1 + 1; ++v) {
                bool on = v <= v1 && !blocked(v);
                if (on && start == kNone) start = v;
                if (!on && start != kNone) {
                    outerGlow(at(start * kCell, 0), at(v * kCell, 0), n, depth);
                    start = kNone;
                }
            }
            if (!horizontal) return;
            // Quarter circles close the gap at outer corners.
            auto corner = [&](int v, bool left) {
                int c = v + (left ? -1 : 1);
                if (blocked(v)) return;
                if (a.at(c, u + d.dr) & (CellSolid | CellSlope | CellDecorated)) return;
                if (a.at(c, u) & (CellSlope | CellDecorated)) return;
                Vec p = at((left ? v : v + 1) * kCell, 0);
                auto& o = put(kGradientCorner, {p.x + (left ? -1 : 1) * depth / 2, p.y + n.y * depth / 2}, depth / 20, depth / 20, Role::Glow, ZB2, -5, 2);
                o.flipX = !left;
                o.flipY = d.dr < 0;
            };
            if (end0) corner(v0, true);
            if (end1) corner(v1, false);
        }

        /// Small objects standing on a surface or hanging from a ceiling.
        void garnish(Structure const& s, int row, int c0, int c1, bool standing, Rng const& base, bool mirror, float amount, Picker& objects) {
            float y = (standing ? row : row + 1) * kCell;
            bool centred = mirror && c0 - s.c0 == s.c1 - c1;
            auto salt = static_cast<uint64_t>(row - s.r0 + 2) * 613 + static_cast<uint64_t>(c0 - s.c0) * 7 + (standing ? 1 : 2);
            garnishRun(row, y, c0, c1, standing, base.fork(salt), centred, amount, objects);
        }

        void garnishRun(int row, float y, int c0, int c1, bool standing, Rng rng, bool mirror, float amount, Picker& objects) {
            float chance = std::min(0.9f, 1.5f * density * (0.35f + 0.65f * detail) * amount);
            if (objects.empty() || chance <= 0.01f) return;
            float x = c0 * kCell, end = mirror ? (c0 + c1 + 1) * kCell / 2 : (c1 + 1) * kCell;
            while (x < end - 6) {
                auto const* d = objects.pick(rng);
                float scale = d->minScale + (d->maxScale - d->minScale) * (0.5f + (rng.unit() - 0.5f) * (0.3f + 0.7f * randomness));
                float w = d->w * scale, h = d->h * scale;
                float next = x + std::max(w, 10.f) + rng.range(2.f, 14.f + 60.f * (1.f - chance));
                bool flip = rng.chance(0.5f), wanted = rng.chance(chance);
                if (wanted && x + w <= end && roomFor(x, w, h, row, standing)) {
                    auto place = [&](float px, bool fx) {
                        auto& o = put(*d, {px, y + (standing ? h / 2 : -h / 2)}, scale, ZB2, 5, 3);
                        o.flipX = fx;
                        o.flipY = !standing;
                        occupy(px, o.y, w, h);
                    };
                    float cx = x + w / 2, mx = (c0 + c1 + 1) * kCell - cx;
                    place(cx, flip);
                    if (mirror && roomFor(mx - w / 2, w, h, row, standing)) place(mx, !flip);
                }
                x = next;
            }
        }

        bool roomFor(float x, float w, float h, int row, bool standing) const {
            int rows = std::max(1, static_cast<int>(std::ceil((h - 4) / kCell)));
            for (int c = cellOf(x + 1); c <= cellOf(x + w - 1); ++c) {
                if (gameplayNear(c, row)) return false;
                for (int i = 0; i < rows; ++i) {
                    int r = standing ? row + i : row - i;
                    if (!a.inside(c, r) || (a.at(c, r) & ~CellBackground)) return false;
                }
            }
            return true;
        }

        /// Half size of the largest paintable square around a point.
        float paintableRoom(float x, float y) const {
            float best = 0;
            for (float half = 15; half <= 75; half += 15) {
                for (float py = y - half + 1; py < y + half; py += 14) {
                    for (float px = x - half + 1; px < x + half; px += 14) {
                        if (!paintable(cellOf(px), cellOf(py))) return best;
                    }
                }
                best = half;
            }
            return best;
        }

        /// Large ornaments, only where they fit completely inside the structure.
        void centrepieces(Structure const& s, Picker& motifs, Rng rng, bool mirror, float amount) {
            if (motifs.empty() || detail < 0.1f || s.width() < 2 || s.height() < 2) return;
            float chance = std::min(1.f, density * (0.5f + 1.2f * detail) * style.motifs * amount);

            auto place = [&](ObjectDef const& d, float x, float y, float half, float rot, bool flip) {
                float size = std::max(d.w, d.h) * (d.maxRot > 0 ? 1.12f : 1.f);
                float scale = std::min(d.maxScale, (half * 2 - 8) / size);
                if (scale < d.minScale * 0.7f) return;
                // A backing in the block colour keeps the ornament readable on top of textures.
                put(kDisc, {x, y}, size * scale * 1.15f / 50.f, size * scale * 1.15f / 50.f, Role::Fill, ZT1, 13, 2);
                auto& o = put(d, {x, y}, scale, ZT1, 14, 2);
                o.rot = flip ? -rot : rot;
                o.flipX = flip;
                if (glow > 0.2f) put(kOrbL, {x, y}, size * scale / 60.f, size * scale / 60.f, Role::Glow, ZT2, 1, 3);
            };

            float left = s.c0 * kCell, width = s.width() * kCell, bottom = s.r0 * kCell, height = s.height() * kCell;
            constexpr float spacing = 7 * kCell;
            int nx = std::max(1, static_cast<int>(width / spacing)), ny = std::max(1, static_cast<int>(height / spacing));
            for (int iy = 0; iy < ny; ++iy) {
                float y = bottom + height * (iy + 0.5f) / ny;
                for (int ix = 0; ix < (mirror ? (nx + 1) / 2 : nx); ++ix) {
                    float x = left + width * (ix + 0.5f) / nx, mx = 2 * left + width - x;
                    auto const* d = motifs.pick(rng);
                    float rot = d->maxRot > 0 ? rng.range(d->minRot, d->maxRot) * std::max(0.3f, randomness) : 0.f;
                    bool wanted = rng.chance(chance);
                    float half = paintableRoom(x, y);
                    if (!wanted || half < 30) continue;
                    place(*d, x, y, half, rot, false);
                    if (mirror && mx - x > 1) {
                        float other = paintableRoom(mx, y);
                        if (other >= 30) place(*d, mx, y, other, rot, true);
                    }
                }
            }
        }

        // ---------------------------------------------------------------- slabs and slopes
        bool decorated(ObjInfo const& o) const { return a.at(cellOf(o.x), cellOf(o.y)) & CellDecorated; }

        void platforms() {
            auto list = a.platforms;
            std::erase_if(list, [&](ObjInfo const& o) {
                float turn = std::fmod(std::abs(o.rot), 90.f);
                return decorated(o) || (turn > 0.5f && turn < 89.5f);
            });
            std::sort(list.begin(), list.end(), [](ObjInfo const& l, ObjInfo const& r) {
                if (l.y != r.y) return l.y < r.y;
                if (l.h != r.h) return l.h < r.h;
                return l.x < r.x;
            });
            for (size_t i = 0; i < list.size();) {
                // Touching slabs of the same height become one platform.
                float x0 = list[i].x - list[i].w / 2, x1 = list[i].x + list[i].w / 2;
                float y0 = list[i].y - list[i].h / 2, y1 = list[i].y + list[i].h / 2;
                size_t j = i + 1;
                while (j < list.size() && std::abs(list[j].y - list[i].y) < 0.1f && std::abs(list[j].h - list[i].h) < 0.1f
                    && list[j].x - list[j].w / 2 <= x1 + 1.f && x1 - x0 < 50 * kCell) {
                    x1 = std::max(x1, list[j].x + list[j].w / 2);
                    ++j;
                }
                i = j;
                float t = std::min(style.lineWidth, (y1 - y0) * 0.25f);
                rect(x0, y0, x1, y1, Role::Fill, ZT1, 8, 0);
                line({x0, y1}, {x1, y1}, {0, -1}, t, Role::Line, 20, 0);
                line({x0, y0}, {x1, y0}, {0, 1}, t, Role::Line, 20, 0);
                line({x0, y0}, {x0, y1}, {1, 0}, t, Role::Line, 20, 0);
                line({x1, y0}, {x1, y1}, {-1, 0}, t, Role::Line, 20, 0);
                if (glow > 0.02f && glowDepth() >= 4) {
                    float depth = glowDepth() * 0.7f;
                    outerGlow({x0, y1}, {x1, y1}, {0, 1}, depth);
                    if (y0 > 1) outerGlow({x0, y0}, {x1, y0}, {0, -1}, depth);
                    for (bool left : {true, false}) {
                        float x = left ? x0 : x1, side = left ? -1.f : 1.f;
                        if (a.at(cellOf(x + side * 8), cellOf((y0 + y1) / 2)) & (CellSolid | CellPartial)) continue;
                        outerGlow({x, y0}, {x, y1}, {side, 0}, depth);
                        for (bool up : {true, false}) {
                            if (!up && y0 <= 1) continue;
                            auto& o = put(kGradientCorner, {x + side * depth / 2, up ? y1 + depth / 2 : y0 - depth / 2}, depth / 20, depth / 20, Role::Glow, ZB2, -5, 2);
                            o.flipX = !left;
                            o.flipY = !up;
                        }
                    }
                }
                // A light running through the middle and solid ends
                float h = y1 - y0, my = (y0 + y1) / 2;
                if (detail > 0.15f && h >= 8 && x1 - x0 >= 24) {
                    rect(x0 + 8, my - 0.9f, x1 - 8, my + 0.9f, Role::Detail, ZT1, 18, 2);
                    for (float x = x0 + 15; x < x1 - 6; x += 30) disc({x, my}, std::min(5.f, h * 0.4f), Role::Line, ZT1, 19, 3);
                    fade(x0, x1, y1, -h * 0.8f, Role::Detail, ZT1, 15, 3);
                }
            }
        }

        void slopes() {
            for (auto const& o : a.slopes) {
                if (decorated(o)) continue;
                bool wide = o.rawW > o.rawH * 1.5f;
                auto& f = put(wide ? kSlopeWide : kSlope, {o.x, o.y}, o.rawW / (wide ? 60.f : 30.f), o.rawH / 30.f, Role::Fill, ZT1, 8, 0);
                f.rot = o.rot;
                f.flipX = o.flipX;
                f.flipY = o.flipY;

                float rad = o.rot * kPi / 180.f, cs = std::cos(rad), sn = std::sin(rad);
                auto turned = [&](float x, float y) {  // object -> level space, rotation is clockwise
                    if (o.flipX) x = -x;
                    if (o.flipY) y = -y;
                    return Vec {x * cs + y * sn, -x * sn + y * cs};
                };
                // An unrotated slope rises from the lower left to the upper right corner.
                Vec p0 = turned(-o.rawW / 2, -o.rawH / 2), p1 = turned(o.rawW / 2, o.rawH / 2);
                float len = std::hypot(o.rawW, o.rawH);
                Vec outward = turned(-o.rawH / len, o.rawW / len);
                p0.x += o.x; p1.x += o.x; p0.y += o.y; p1.y += o.y;
                line(p0, p1, {-outward.x, -outward.y}, style.lineWidth, Role::Line, 20, 0);
                if (detail > 0.3f && len > 36) {  // a second line, and light along the slope
                    float const in = style.lineWidth + 3, cut = 12 / len;
                    Vec const q0 {p0.x + (p1.x - p0.x) * cut - outward.x * in, p0.y + (p1.y - p0.y) * cut - outward.y * in}, q1 {p1.x - (p1.x - p0.x) * cut - outward.x * in, p1.y - (p1.y - p0.y) * cut - outward.y * in};
                    line(q0, q1, {-outward.x, -outward.y}, 1.2f, Role::Detail, 18, 2);
                }
                if (glow > 0.02f && glowDepth() >= 4) outerGlow(p0, p1, outward, glowDepth());
            }
        }

        /// Draws spikes in the style. The shape stays exactly the same, so it is still clear what is dangerous.
        void spikes() {
            static std::set<int> const ids {8, 39, 103, 392, 177, 178, 179, 216, 217, 218, 458, 191, 198};
            for (auto const& o : a.hazards) {
                if (!ids.contains(o.id) || (!o.deco && (!cfg.spikes || decorated(o)))) continue;
                float const w = o.rawW / 2, h = o.rawH / 2, t = std::min(style.lineWidth, std::min(w, h) * 0.2f);
                if (w < 1 || h < 1) continue;
                float rad = o.rot * kPi / 180.f, cs = std::cos(rad), sn = std::sin(rad);
                auto turned = [&](float x, float y) {  // object -> level space, rotation is clockwise
                    if (o.flipX) x = -x;
                    if (o.flipY) y = -y;
                    return Vec {x * cs + y * sn, -x * sn + y * cs};
                };
                auto at = [&](float x, float y) { auto v = turned(x, y); return Vec {o.px + v.x, o.py + v.y}; };
                auto half = [&](float scale, Role role, int order, uint8_t priority) {  // both halves of a triangle
                    for (bool right : {false, true}) {
                        float const y = -h + h * scale + (scale < 1 ? t * 1.6f : 0);
                        auto& f = put(kSlope, at((right ? 1 : -1) * w * scale / 2, y), w * scale / 30, h * 2 * scale / 30, role, ZT1, order, priority);
                        f.rot = o.rot;
                        f.flipX = o.flipX != right;
                        f.flipY = o.flipY;
                    }
                };
                half(1, Role::Fill, 8, 0);
                float const len = std::hypot(w, 2 * h);
                for (float side : {-1.f, 1.f}) line(at(side * w, -h), at(0, h), turned(-side * 2 * h / len, -w / len), t, Role::Line, 20, 0);
                line(at(-w, -h), at(w, -h), turned(0, 1), t, Role::Line, 20, 1);
                if (detail > 0.15f && o.rawH > 18) half(0.45f, Role::Detail, 15, 2);
                if (detail > 0.35f && o.rawH > 18) {  // the light comes from one side
                    auto& f = put(kSlope, at(-w / 2, 0), w / 30, h * 2 / 30, Role::Shine, ZT1, 9, 3);
                    f.rot = o.rot, f.flipX = o.flipX, f.flipY = o.flipY;
                }
            }
        }

        void groundSurface() {
            auto surface = pool(Category::Surface);
            int start = kNone, last = a.c0 + a.cols;
            for (int c = std::max(a.c0, 0); c <= last; ++c) {
                bool on = c < last && free(c, 0) && !a.solid(c, -1);
                if (on && start == kNone) start = c;
                if (start != kNone && (!on || c - start >= 40)) {
                    garnishRun(0, 0, start, c - 1, true, root.fork(0x6000000ull + c), false, 0.45f * style.surface * pace(c * kCell), surface);
                    start = on ? c : kNone;
                }
            }
        }

        // ---------------------------------------------------------------- gameplay accents
        void gameplayHighlights() {
            if (glow <= 0.1f) return;
            // Light behind hazards keeps them readable in dark styles.
            auto list = a.hazards;
            std::sort(list.begin(), list.end(), [](auto const& l, auto const& r) { return l.x != r.x ? l.x < r.x : l.y < r.y; });
            std::vector<Vec> recent;
            for (auto const& h : list) {
                std::erase_if(recent, [&](Vec v) { return h.x - v.x > 45; });
                if (std::any_of(recent.begin(), recent.end(), [&](Vec v) { return std::abs(v.y - h.y) < 25; })) continue;
                recent.push_back({h.x, h.y});
                float size = std::clamp(std::max(h.w, h.h), 20.f, 120.f) * (1.1f + 0.7f * glow);
                put(kOrbM, {h.x, h.y}, size / 36, size / 36, Role::Glow, ZB3, -6, 2);
            }
            for (auto const& i : a.interactives) {
                float size = std::clamp(std::max(i.w, i.h), 24.f, 110.f) * (1.3f + 0.9f * glow);
                put(kOrbL, {i.x, i.y}, size / 60, size / 60, Role::Accent, ZB3, -6, 2);
            }
        }

        // ---------------------------------------------------------------- open space
        void floating() {
            auto small = pool(Category::BgSmall);
            auto accent = pool(Category::Accent);
            Rng rng = root.fork(0xF10A7);
            float smallChance = 0.4f * density * detail * style.particles;
            float accentChance = 0.3f * density * style.accents;
            int lastAccent = -1000000;
            for (auto const& span : a.openSpans) {
                float amount = pace((span.c + 0.5f) * kCell);
                // Keep one cell distance from gameplay above and below.
                int r0 = span.r0 + 1, r1 = span.r1 - 1, r = r0 + rng.below(r1 - r0 + 1);
                Vec p {(span.c + 0.5f) * kCell + rng.range(-8, 8) * randomness, (r + 0.5f) * kCell + rng.range(-8, 8) * randomness};
                bool wantAccent = rng.chance(accentChance * amount), wantSmall = rng.chance(smallChance * amount);

                if (wantAccent && !accent.empty() && span.r1 - span.r0 >= 5 && span.c - lastAccent >= 9) {
                    auto const& d = *accent.pick(rng);
                    float scale = rng.range(d.minScale, d.maxScale), size = std::max(d.w, d.h) * scale;
                    if (clear(p, size)) {
                        put(d, p, scale, ZB4, 6, 3).rot = rng.range(d.minRot, d.maxRot);
                        if (glow > 0.2f) put(kOrbL, p, size * 1.4f / 60, size * 1.4f / 60, Role::Glow, ZB4, 5, 3);
                        occupy(p.x, p.y, size, size);
                        lastAccent = span.c;
                        continue;
                    }
                }
                if (wantSmall && !small.empty() && free(span.c, r)) {
                    auto const& d = *small.pick(rng);
                    float scale = rng.range(d.minScale, d.maxScale);
                    put(d, p, scale, ZB4, 5, 4).rot = rng.range(d.minRot, d.maxRot);
                    occupy(p.x, p.y, d.w * scale, d.h * scale);
                }
            }
        }
    };

    /// Drops the least important objects, evenly spread over the whole level.
    size_t limitPart(std::vector<Placement>& objects, size_t limit) {
        if (objects.size() <= limit) return 0;
        std::array<size_t, 256> count {}, take {}, seen {};
        for (auto const& o : objects) ++count[o.priority];
        size_t before = objects.size(), left = limit;
        for (size_t p = 0; p < 256; ++p) {
            take[p] = std::min(count[p], left);
            left -= take[p];
        }
        std::erase_if(objects, [&](Placement const& o) {
            size_t i = seen[o.priority]++, t = take[o.priority], n = count[o.priority];
            return (i + 1) * t / n == i * t / n;
        });
        return before - objects.size();
    }

    /// The background has its own part of the limit, so more detail in front never takes pieces out of it.
    size_t applyLimit(std::vector<Placement>& objects, size_t limit) {
        if (objects.size() <= limit) return 0;
        auto const middle = std::stable_partition(objects.begin(), objects.end(), [](Placement const& o) { return o.backdrop; });
        std::vector<Placement> front(middle, objects.end());
        objects.erase(middle, objects.end());
        size_t dropped = limitPart(objects, limit * 7 / 10);
        dropped += limitPart(front, limit - objects.size());
        objects.insert(objects.end(), front.begin(), front.end());
        return dropped;
    }
}

    static GenerationResult finish(std::vector<Placement> objects, GenerationConfig const& config) {
        GenerationResult result;
        result.objects = std::move(objects);
        std::erase_if(result.objects, [](Placement const& o) {
            return !std::isfinite(o.x) || !std::isfinite(o.y) || std::abs(o.sx) < 0.005f || std::abs(o.sy) < 0.005f;
        });
        result.dropped = applyLimit(result.objects, static_cast<size_t>(std::max(0, config.maxObjects)));
        return result;
    }

    GenerationResult DecorationGenerator::generate(Analysis const& analysis, GenerationConfig const& config) {
        return finish(Builder(analysis, analysis, config).run(), config);
    }

    GenerationResult DecorationGenerator::generate(std::vector<ObjInfo> const& objects, GenerationConfig const& config) {
        auto level = LevelAnalyzer::analyze(objects);
        auto main = config.onlyBackground ? LevelAnalyzer::analyzeDecoBlocks(objects) : LevelAnalyzer::analyzeUnstyled(objects);
        auto all = Builder(main, level, config).run();

        // Deco Blocks with a style of their own
        std::set<int> styles;
        for (auto const& o : objects) if (o.deco && o.decoStyle >= 0 && o.decoStyle < kBuiltinStyles) styles.insert(o.decoStyle);
        for (int style : styles) {
            auto own = config;
            auto fresh = GenerationConfig::forStyle(style);
            own.style = style;
            own.palette = fresh.palette;
            own.disabledObjects.clear();
            own.onlyBackground = true;
            own.background = 0;
            auto marked = LevelAnalyzer::analyzeDecoBlocks(objects, style);
            for (auto o : Builder(marked, level, own).run()) {
                o.style = static_cast<int8_t>(style);
                all.push_back(o);
            }
        }
        // What moves gets its own decoration, that moves along.
        std::map<std::vector<int>, std::vector<ObjInfo>> movers;
        if (!config.onlyBackground) for (auto const& o : objects) {
            if (o.moves.empty() || o.hidden || o.deco || (o.kind != ObjKind::Solid && o.kind != ObjKind::Slope && o.kind != ObjKind::Hazard)) continue;
            auto still = o;
            still.dynamic = false;
            movers[o.moves].push_back(still);
        }
        std::vector<std::vector<int>> follows;
        for (auto const& [groups, parts] : movers) {
            if (follows.size() >= 400) break;
            auto own = config;
            own.background = 0;
            own.levelColors = false;
            own.scene = -1;
            own.seed = config.seed + follows.size() + 1;
            auto const only = LevelAnalyzer::analyze(parts);
            for (auto o : Builder(only, only, own).run()) if (!o.backdrop) {
                o.follow = static_cast<int16_t>(follows.size());
                all.push_back(o);
            }
            follows.push_back(groups);
        }
        auto result = finish(std::move(all), config);
        result.follows = std::move(follows);
        return result;
    }
}
