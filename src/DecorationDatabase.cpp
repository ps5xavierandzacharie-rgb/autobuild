#include "DecorationDatabase.hpp"

namespace yfad {
    static constexpr std::array<char const*, 12> kCategoryNames {
        "Block", "Slope", "Gradient", "Orb", "Tile", "Motif", "Surface", "Hanging",
        "Skyline", "BgLarge", "BgSmall", "Accent"
    };

    char const* categoryName(Category c) { return kCategoryNames[static_cast<size_t>(c)]; }

    bool categoryFromName(std::string const& name, Category& out) {
        for (size_t i = 0; i < kCategoryNames.size(); ++i) {
            if (name == kCategoryNames[i]) {
                out = static_cast<Category>(i);
                return true;
            }
        }
        return false;
    }

    DecorationDatabase::DecorationDatabase() : m_objects {
#include "ObjectTable.inc"
    } {}

    DecorationDatabase& DecorationDatabase::get() {
        static DecorationDatabase instance;
        return instance;
    }

    std::vector<ObjectDef const*> DecorationDatabase::query(Category category, int styleIndex) const {
        std::vector<ObjectDef const*> out;
        for (auto const& o : m_objects) {
            if (o.category == category && (o.styles >> styleIndex & 1)) out.push_back(&o);
        }
        return out;
    }

    ObjectDef const* DecorationDatabase::find(int id, Category category) const {
        for (auto const& o : m_objects) {
            if (o.id == id && o.category == category) return &o;
        }
        return nullptr;
    }

    bool DecorationDatabase::contains(int id) const {
        return std::any_of(m_objects.begin(), m_objects.end(), [id](auto const& o) { return o.id == id; });
    }

    void DecorationDatabase::add(ObjectDef def) {
        for (auto& o : m_objects) {
            if (o.id == def.id && o.category == def.category) {
                o = def;
                return;
            }
        }
        m_objects.push_back(def);
    }

    size_t DecorationDatabase::verify(std::function<bool(int)> const& exists) {
        return std::erase_if(m_objects, [&](ObjectDef const& o) { return !exists(o.id); });
    }
}
