#include "LevelAnalyzer.hpp"
#include <set>

namespace yfad {
    static int cellOf(float v) { return static_cast<int>(std::floor(v / kCell)); }

    int Analysis::sectionAt(float x) const {
        auto it = std::upper_bound(sections.begin(), sections.end(), x,
            [](float v, Section const& s) { return v < s.x0; });
        return it == sections.begin() ? 0 : static_cast<int>(it - sections.begin()) - 1;
    }

    /// Calls fn(c, r, coveredFraction) for every grid cell the object's rectangle touches.
    template <class F>
    static void forCells(Analysis const& a, ObjInfo const& o, F&& fn) {
        // A small inset keeps exactly aligned objects out of their neighbours.
        float x0 = o.x - o.w / 2, x1 = o.x + o.w / 2, y0 = o.y - o.h / 2, y1 = o.y + o.h / 2;
        int c0 = std::max(cellOf(x0 + 1.f), a.c0), c1 = std::min(cellOf(x1 - 1.f), a.c0 + a.cols - 1);
        int r0 = std::max(cellOf(y0 + 1.f), a.r0), r1 = std::min(cellOf(y1 - 1.f), a.r0 + a.rows - 1);
        for (int r = r0; r <= r1; ++r) {
            for (int c = c0; c <= c1; ++c) {
                float ox = std::min(x1, (c + 1) * kCell) - std::max(x0, c * kCell);
                float oy = std::min(y1, (r + 1) * kCell) - std::max(y0, r * kCell);
                fn(c, r, std::max(0.f, ox) * std::max(0.f, oy) / (kCell * kCell));
            }
        }
    }

    static void findStructures(Analysis& a) {
        a.owner.assign(a.grid.size(), -1);
        std::vector<Cell> stack;
        for (int c = a.c0; c < a.c0 + a.cols; ++c) {
            for (int r = a.r0; r < a.r0 + a.rows; ++r) {
                if (!a.solid(c, r) || a.owner[a.index(c, r)] >= 0) continue;
                Structure s;
                s.id = static_cast<int>(a.structures.size());
                s.c0 = s.c1 = c;
                s.r0 = s.r1 = r;
                // Very long floors are cut every 64 columns so that they keep following the level.
                int limit = c + 64;
                stack.push_back({c, r});
                a.owner[a.index(c, r)] = s.id;
                while (!stack.empty()) {
                    auto cur = stack.back();
                    stack.pop_back();
                    s.cells.push_back(cur);
                    s.c0 = std::min(s.c0, cur.c); s.c1 = std::max(s.c1, cur.c);
                    s.r0 = std::min(s.r0, cur.r); s.r1 = std::max(s.r1, cur.r);
                    constexpr int dc[] {1, -1, 0, 0}, dr[] {0, 0, 1, -1};
                    for (int i = 0; i < 4; ++i) {
                        int nc = cur.c + dc[i], nr = cur.r + dr[i];
                        if (nc >= limit || !a.solid(nc, nr)) continue;
                        auto& own = a.owner[a.index(nc, nr)];
                        if (own >= 0) continue;
                        own = s.id;
                        stack.push_back({nc, nr});
                    }
                }
                std::sort(s.cells.begin(), s.cells.end(), [](Cell l, Cell r) {
                    return l.r != r.r ? l.r < r.r : l.c < r.c;
                });
                s.symmetric = std::all_of(s.cells.begin(), s.cells.end(), [&](Cell cell) {
                    int m = s.c0 + s.c1 - cell.c;
                    return a.solid(m, cell.r) && a.owner[a.index(m, cell.r)] == s.id;
                });
                a.structures.push_back(std::move(s));
            }
        }
    }

    static void findOpenSpace(Analysis& a) {
        constexpr uint8_t busy = CellSolid | CellPartial | CellHazard | CellInteractive | CellDynamic;
        for (int c = a.c0; c < a.c0 + a.cols; ++c) {
            int start = a.r0;
            for (int r = a.r0; r <= a.r0 + a.rows; ++r) {
                if (r == a.r0 + a.rows || (a.at(c, r) & busy)) {
                    if (r - start >= 3) a.openSpans.push_back({c, start, r - 1});
                    start = r + 1;
                }
            }
        }
        for (int r = a.r0; r < a.r0 + a.rows; ++r) {
            int last = INT32_MIN;
            for (int c = a.c0; c < a.c0 + a.cols; ++c) {
                if (!a.solid(c, r)) continue;
                if (last != INT32_MIN && c - last > 1 && c - last <= 12) a.gaps.push_back({r, last + 1, c - 1});
                last = c;
            }
        }
    }

    static void findSections(Analysis& a, std::vector<float> portals) {
        float x0 = a.c0 * kCell, x1 = (a.c0 + a.cols) * kCell;
        constexpr float minLength = 20 * kCell, maxLength = 70 * kCell;

        std::sort(portals.begin(), portals.end());
        std::vector<float> cuts {x0};
        for (float p : portals) {
            if (p - cuts.back() >= minLength && x1 - p >= minLength) cuts.push_back(p);
        }
        cuts.push_back(x1);
        // Stretches without portals are split evenly.
        for (size_t i = 0; i + 1 < cuts.size(); ++i) {
            float len = cuts[i + 1] - cuts[i];
            int parts = std::max(1, static_cast<int>(std::ceil(len / maxLength)));
            for (int p = 0; p < parts; ++p) {
                a.sections.push_back({cuts[i] + len * p / parts, cuts[i] + len * (p + 1) / parts});
            }
        }

        for (auto& s : a.structures) {
            s.section = a.sectionAt((s.c0 + s.c1 + 1) * kCell / 2);
            a.sections[s.section].solids += static_cast<int>(s.cells.size());
        }
        for (auto const& h : a.hazards) a.sections[a.sectionAt(h.x)].hazards++;

        float densest = 0;
        for (auto const& s : a.sections) densest = std::max(densest, s.hazards / (s.x1 - s.x0));
        for (size_t i = 0; i < a.sections.size(); ++i) {
            auto& s = a.sections[i];
            float progress = a.sections.size() > 1 ? static_cast<float>(i) / (a.sections.size() - 1) : 0.5f;
            float difficulty = densest > 0 ? s.hazards / (s.x1 - s.x0) / densest : 0.5f;
            s.intensity = 0.65f * progress + 0.35f * difficulty;
        }
    }

    Analysis LevelAnalyzer::analyze(std::vector<ObjInfo> const& objects) {
        Analysis a;
        auto gameplay = [](ObjInfo const& o) {
            return o.kind == ObjKind::Solid || o.kind == ObjKind::Slope
                || o.kind == ObjKind::Hazard || o.kind == ObjKind::Interactive;
        };

        // The decorated area follows gameplay only; far away triggers or text do not stretch it.
        constexpr int maxCols = 20000, maxRows = 400;
        int c0 = INT32_MAX, c1 = INT32_MIN, r0 = INT32_MAX, r1 = INT32_MIN;
        for (auto const& o : objects) {
            if (!gameplay(o) || !std::isfinite(o.x) || !std::isfinite(o.y)) continue;
            if (std::abs(o.x) > 1e7f || std::abs(o.y) > 1e6f) continue;
            c0 = std::min(c0, cellOf(o.x - o.w / 2)); c1 = std::max(c1, cellOf(o.x + o.w / 2));
            r0 = std::min(r0, cellOf(o.y - o.h / 2)); r1 = std::max(r1, cellOf(o.y + o.h / 2));
        }
        if (c0 > c1) return a;

        c0 = std::max(c0, -200) - 4;
        c1 += 8;
        r0 = std::clamp(r0, -200, 0);
        r1 = std::max(r1 + 4, 11);  // at least one screen high
        a.clipped = c1 - c0 + 1 > maxCols || r1 - r0 + 1 > maxRows;
        a.c0 = c0;
        a.r0 = r0;
        a.cols = std::clamp(c1 - c0 + 1, 1, maxCols);
        a.rows = std::clamp(r1 - r0 + 1, 1, maxRows);
        a.grid.assign(static_cast<size_t>(a.cols) * a.rows, 0);

        auto mark = [&](ObjInfo const& o, uint8_t flag, float minCover) {
            forCells(a, o, [&](int c, int r, float cover) {
                if (cover >= minCover) a.grid[a.index(c, r)] |= flag;
            });
        };

        std::vector<float> portals;
        for (auto const& o : objects) {
            if (!std::isfinite(o.x) || !std::isfinite(o.y)) continue;
            switch (o.kind) {
                case ObjKind::Solid: {
                    ++a.blockCount;
                    if (o.dynamic || o.hidden) {
                        a.dynamicCount += o.dynamic;
                        mark(o, CellDynamic, 0.01f);
                        break;
                    }
                    bool full = true;
                    forCells(a, o, [&](int, int, float cover) { full &= cover > 0.9f; });
                    if (full && o.w >= 28 && o.h >= 28) {
                        mark(o, CellSolid, 0.9f);
                    } else {
                        ++a.platformCount;
                        a.platforms.push_back(o);
                        mark(o, CellPartial, 0.01f);
                    }
                    break;
                }
                case ObjKind::Slope:
                    ++a.slopeCount;
                    a.dynamicCount += o.dynamic;
                    mark(o, o.dynamic || o.hidden ? CellDynamic : CellPartial | CellSlope, 0.01f);
                    if (!o.dynamic && !o.hidden) a.slopes.push_back(o);
                    break;
                case ObjKind::Hazard:
                    ++a.hazardCount;
                    a.dynamicCount += o.dynamic;
                    mark(o, CellHazard, 0.05f);
                    if (!o.dynamic && !o.hidden) a.hazards.push_back(o);
                    break;
                case ObjKind::Interactive:
                    ++a.interactiveCount;
                    mark(o, CellInteractive, 0.05f);
                    if (o.modePortal) portals.push_back(o.x);
                    if (!o.dynamic && !o.hidden) a.interactives.push_back(o);
                    break;
                case ObjKind::Decoration:
                    ++a.decorationCount;
                    // Large shapes behind the level are background, everything else dresses its cells.
                    if (!o.foreground && o.w * o.h > 9 * kCell * kCell) mark(o, CellBackground, 0.3f);
                    else mark(o, CellDecorated, 0.12f);
                    break;
                case ObjKind::Trigger:
                    ++a.triggerCount;
                    break;
                default:
                    break;
            }
        }

        // Thin decoration such as outlines covers too little of a cell to be noticed above.
        for (auto const& o : objects) {
            if (o.kind != ObjKind::Decoration || o.w * o.h >= 0.12f * kCell * kCell) continue;
            int c = cellOf(o.x), r = cellOf(o.y);
            if (a.inside(c, r)) a.grid[a.index(c, r)] |= CellDecorated;
        }

        findStructures(a);
        findOpenSpace(a);
        findSections(a, std::move(portals));
        return a;
    }

    /// Tells whether an object shares a cell with one of the chosen Deco Blocks.
    template <class F>
    static auto below(std::vector<ObjInfo> const& objects, F&& chosen) {
        std::set<std::tuple<int, int, bool>> marked;  // a Deco Spike is for spikes, all others are for blocks
        for (auto const& o : objects) {
            if (!chosen(o)) continue;
            marked.insert({cellOf(o.x - o.w / 2 + 1), cellOf(o.y), o.kind == ObjKind::Hazard});
            marked.insert({cellOf(o.x + o.w / 2 - 1), cellOf(o.y), o.kind == ObjKind::Hazard});
        }
        return [marked = std::move(marked)](ObjInfo const& o) {
            bool const spike = o.kind == ObjKind::Hazard;
            if (marked.empty() || (o.kind != ObjKind::Solid && o.kind != ObjKind::Slope && !spike) || o.deco || o.dynamic || o.w > 1000 || o.h > 1000) return false;
            for (int c = cellOf(o.x - o.w / 2 + 1); c <= cellOf(o.x + o.w / 2 - 1); ++c) {
                for (int r = cellOf(o.y - o.h / 2 + 1); r <= cellOf(o.y + o.h / 2 - 1); ++r) if (marked.contains({c, r, spike})) return true;
            }
            return false;
        };
    }

    Analysis LevelAnalyzer::analyzeDecoBlocks(std::vector<ObjInfo> objects, int style) {
        auto chosen = [style](ObjInfo const& o) { return o.deco && o.decoStyle == style; };
        // A Deco Block on top of a block decorates that block. All others only take up space.
        std::erase_if(objects, below(objects, chosen));
        for (auto& o : objects) if (!chosen(o)) o.hidden = true;
        return analyze(objects);
    }

    Analysis LevelAnalyzer::analyzeUnstyled(std::vector<ObjInfo> objects) {
        auto styled = [](ObjInfo const& o) { return o.deco && o.decoStyle >= 0; };
        auto covered = below(objects, styled);
        for (auto& o : objects) if (styled(o) || covered(o)) o.hidden = true;
        return analyze(objects);
    }
}
