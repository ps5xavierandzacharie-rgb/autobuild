#include "BackupManager.hpp"
#include <ctime>
#include <fstream>

using namespace geode::prelude;
namespace fs = std::filesystem;

namespace yfad {
    static std::string escapeXml(std::string const& text) {
        std::string out;
        for (char c : text) {
            switch (c) {
                case '&': out += "&amp;"; break;
                case '<': out += "&lt;"; break;
                case '>': out += "&gt;"; break;
                case '"': out += "&quot;"; break;
                default: out += c;
            }
        }
        return out;
    }

    static std::string safeName(std::string const& name) {
        std::string out;
        for (char c : name) out += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
        if (out.size() > 40) out.resize(40);
        return out.empty() ? "level" : out;
    }

    fs::path BackupManager::folder() {
        return fs::path(Mod::get()->getSaveDir().string()) / "backups";
    }

    Result<fs::path> BackupManager::create(LevelEditorLayer* layer) {
        std::string data = layer->getLevelString();
        if (data.empty()) return Err("the level data is empty");
        // Level files hold compressed data; the editor returns the raw text.
        #if GEODE_COMP_GD_VERSION >= 22091
        if (!data.starts_with("H4sI")) data = ZipUtils::compressString(data, false, 0, 0);
#else
        if (!data.starts_with("H4sI")) data = ZipUtils::compressString(data, false, 0);
#endif

        auto level = layer->m_level;
        std::error_code ec;
        fs::create_directories(folder(), ec);
        if (ec) return Err("cannot create the backup folder");

        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
        std::tm local {};
#ifdef _WIN32
        localtime_s(&local, &time);
#else
        localtime_r(&time, &local);
#endif
        char stamp[32];
        std::strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M-%S", &local);
        std::string prefix = safeName(level->m_levelName) + "__";
        auto path = folder() / fmt::format("{}{}-{:03}.gmd", prefix, stamp, ms);

        {
            std::ofstream file(path, std::ios::binary);
            file << R"(<?xml version="1.0"?><plist version="1.0" gjver="2.0"><dict><k>kCEK</k><i>4</i><k>k2</k><s>)"
                 << escapeXml(level->m_levelName) << "</s><k>k4</k><s>" << data << "</s>";
            if (level->m_songID > 0) file << "<k>k45</k><i>" << level->m_songID << "</i>";
            else if (level->m_audioTrack > 0) file << "<k>k8</k><i>" << level->m_audioTrack << "</i>";
            file << "<k>k13</k><t /><k>k21</k><i>2</i><k>k50</k><i>45</i></dict></plist>";
            file.flush();
            if (!file) return Err("cannot write " + path.filename().string());
        }
        if (fs::file_size(path, ec) < data.size() || ec) return Err("the backup file is incomplete");

        prune(prefix);
        log::info("Backup: {}", path.filename().string());
        return Ok(path);
    }

    void BackupManager::prune(std::string const& prefix) {
        std::error_code ec;
        std::vector<fs::path> files;
        for (auto const& entry : fs::directory_iterator(folder(), ec)) {
            if (entry.path().filename().string().starts_with(prefix)) files.push_back(entry.path());
        }
        auto keep = static_cast<size_t>(Mod::get()->getSettingValue<int64_t>("backups-per-level"));
        std::sort(files.begin(), files.end());  // names contain the time
        for (size_t i = 0; i + keep < files.size(); ++i) fs::remove(files[i], ec);
    }
}
