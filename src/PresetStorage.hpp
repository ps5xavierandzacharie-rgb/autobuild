#pragma once
#include "StylePresets.hpp"
#include <Geode/Geode.hpp>

namespace yfad {
    /// User presets: one JSON file each in <config>/presets.
    namespace presets {
        std::filesystem::path folder();
        matjson::Value toJson(GenerationConfig const& config);
        geode::Result<GenerationConfig> fromJson(matjson::Value const& json);

        std::vector<GenerationConfig> list();
        geode::Result<> save(GenerationConfig const& config);
        void remove(std::string const& name);

        /// Copies the example presets to the preset folder on the first launch.
        void installExamples();
        /// Adds the entries of <config>/objects.json to the object database.
        void loadObjectExtensions();
    }
}
