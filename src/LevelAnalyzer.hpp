#pragma once
#include "Core.hpp"

namespace yfad {
    /// Grid cell flags
    enum CellFlag : uint8_t {
        CellSolid = 1,         // completely filled by a static block
        CellPartial = 2,       // touched by a slab, slope or off-grid block
        CellHazard = 4,
        CellInteractive = 8,
        CellDecorated = 16,    // existing decoration of block size
        CellDynamic = 32,      // gameplay that is moved or toggled by triggers
        CellBackground = 64,   // existing large background decoration
        CellSlope = 128
    };

    struct Cell { int c, r; };

    /// A connected group of solid cells
    struct Structure {
        int id = 0;
        int c0 = 0, r0 = 0, c1 = 0, r1 = 0;  // inclusive bounds
        std::vector<Cell> cells;
        bool symmetric = false;              // left/right mirrored
        int section = 0;
        int width() const { return c1 - c0 + 1; }
        int height() const { return r1 - r0 + 1; }
    };

    /// Vertical stretch without gameplay in one column
    struct OpenSpan { int c, r0, r1; };

    /// Horizontal hole between two structures
    struct Gap { int r, c0, c1; };

    struct Section {
        float x0 = 0, x1 = 0;
        int solids = 0, hazards = 0;
        float intensity = 0;  // 0 at the start of the level, 1 at the end, corrected for difficulty
    };

    struct Analysis {
        int c0 = 0, r0 = 0, cols = 0, rows = 0;
        std::vector<uint8_t> grid;
        std::vector<int> owner;  // structure id per cell, -1 = none

        std::vector<Structure> structures;
        std::vector<ObjInfo> platforms;  // static solids that do not fill grid cells
        std::vector<ObjInfo> slopes;
        std::vector<ObjInfo> interactives;
        std::vector<ObjInfo> hazards;
        std::vector<OpenSpan> openSpans;
        std::vector<Gap> gaps;
        std::vector<Section> sections;

        int blockCount = 0, hazardCount = 0, slopeCount = 0, platformCount = 0;
        int decorationCount = 0, interactiveCount = 0, triggerCount = 0, dynamicCount = 0;
        bool clipped = false;

        bool inside(int c, int r) const { return c >= c0 && r >= r0 && c < c0 + cols && r < r0 + rows; }
        size_t index(int c, int r) const { return static_cast<size_t>(r - r0) * cols + (c - c0); }
        uint8_t at(int c, int r) const { return inside(c, r) ? grid[index(c, r)] : 0; }
        bool solid(int c, int r) const { return at(c, r) & CellSolid; }
        int sectionAt(float x) const;
        bool empty() const { return cols == 0; }
    };

    class LevelAnalyzer {
    public:
        static Analysis analyze(std::vector<ObjInfo> const& objects);
        /// The same level and size, but only the Deco Blocks with this style are there to decorate.
        static Analysis analyzeDecoBlocks(std::vector<ObjInfo> objects, int style = -1);
        /// Everything but the Deco Blocks with a style of their own, and what is below them.
        static Analysis analyzeUnstyled(std::vector<ObjInfo> objects);
    };
}
