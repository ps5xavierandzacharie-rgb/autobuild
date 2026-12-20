#pragma once
#include "Core.hpp"
#include <functional>

namespace yfad {
    enum class Category : uint8_t {
        Block, Slope, Gradient, Orb, Tile, Motif, Surface, Hanging, Skyline, BgLarge, BgSmall, Accent
    };
    constexpr uint64_t AllStyles = ~uint64_t {0};

    struct ObjectDef {
        int id;
        Category category;       // suitable placement
        uint64_t styles;         // bit per built-in style
        Role base, detail;       // colour channel roles
        float w, h;              // size at scale 1
        float minScale, maxScale;
        float minRot, maxRot;
    };

    char const* categoryName(Category c);
    bool categoryFromName(std::string const& name, Category& out);

    /// The list of objects the generator may use.
    class DecorationDatabase {
        std::vector<ObjectDef> m_objects;
        DecorationDatabase();
    public:
        static DecorationDatabase& get();

        std::vector<ObjectDef> const& all() const { return m_objects; }
        std::vector<ObjectDef const*> query(Category category, int styleIndex) const;
        ObjectDef const* find(int id, Category category) const;
        bool contains(int id) const;
        void add(ObjectDef def);

        /// Removes every entry the running game does not know. Returns the number removed.
        size_t verify(std::function<bool(int)> const& exists);
    };
}
