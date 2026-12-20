#pragma once
#include <Geode/Geode.hpp>

namespace yfad {
    /// Writes the level to a .gmd file before anything is changed.
    class BackupManager {
    public:
        static std::filesystem::path folder();
        /// Returns the path of the new backup.
        static geode::Result<std::filesystem::path> create(LevelEditorLayer* layer);
    private:
        static void prune(std::string const& prefix);
    };
}
