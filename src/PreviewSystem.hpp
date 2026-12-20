#pragma once
#include "DecorationGenerator.hpp"
#include <Geode/Geode.hpp>

namespace yfad {
    /// Shows a generation with loose sprites. They are not level objects and are never saved.
    class PreviewSystem {
    public:
        static size_t show(LevelEditorLayer* layer, GenerationConfig const& config);
        static void clear();
        static bool isActive();
    };
}
