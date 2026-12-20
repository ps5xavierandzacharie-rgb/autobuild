#include "PresetStorage.hpp"
#include "DecorationDatabase.hpp"
#include <fstream>

using namespace geode::prelude;
namespace fs = std::filesystem;

namespace yfad {
    static constexpr std::array<char const*, kPaletteRoles> kRoleNames {
        "fill", "tile", "line", "detail", "accent", "glow", "background-far", "background-light"
    };

    static std::string toHex(RGB c) { return fmt::format("#{:02x}{:02x}{:02x}", c.r, c.g, c.b); }

    static bool fromHex(std::string text, RGB& out) {
        if (!text.empty() && text[0] == '#') text.erase(0, 1);
        if (text.size() != 6 || text.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return false;
        auto v = std::strtoul(text.c_str(), nullptr, 16);
        out = {static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v)};
        return true;
    }

    static int roleFromName(std::string const& name) {
        for (int i = 0; i < kPaletteRoles; ++i) if (name == kRoleNames[i]) return i;
        return -1;
    }

    static Result<matjson::Value> readFile(fs::path const& path) {
        std::ifstream file(path, std::ios::binary);
        if (!file) return Err("cannot open the file");
        std::string text {std::istreambuf_iterator<char>(file), {}};
        auto parsed = matjson::parse(text);
        if (parsed.isErr()) return Err("invalid JSON");
        return Ok(parsed.unwrap());
    }

    fs::path presets::folder() { return fs::path(Mod::get()->getConfigDir().string()) / "presets"; }

    static fs::path pathFor(std::string const& name) {
        std::string file;
        for (char c : name) file += std::isalnum(static_cast<unsigned char>(c)) || c == '-' ? c : '_';
        return presets::folder() / (file + ".json");
    }

    matjson::Value presets::toJson(GenerationConfig const& c) {
        auto palette = matjson::Value::object();
        for (int i = 0; i < kPaletteRoles; ++i) palette[kRoleNames[i]] = toHex(c.palette.roles[i]);
        palette["sky"] = toHex(c.palette.sky);
        palette["ground"] = toHex(c.palette.ground);
        auto disabled = matjson::Value::array();
        for (int id : c.disabledObjects) disabled.push(id);

        return matjson::makeObject({
            {"version", 1},
            {"name", c.name},
            {"base-style", c.styleDef().key},
            {"palette", palette},
            {"disabled-objects", disabled},
            {"density", c.density},
            {"detail", c.detail},
            {"glow", c.glow},
            {"background", c.background},
            {"randomness", c.randomness},
            {"symmetry", c.symmetry},
            {"level-colors", c.levelColors},
            {"no-hitbox", c.noHitbox},
            {"spikes", c.spikes},
            {"only-background", c.onlyBackground},
            {"editor-layer", c.editorLayer},
            {"background-layer", c.backgroundLayer},
            {"seed", std::to_string(c.seed)},
        });
    }

    Result<GenerationConfig> presets::fromJson(matjson::Value const& json) {
        if (!json.isObject()) return Err("not an object");
        int style = styleIndex(json["base-style"].asString().unwrapOr(""));
        if (style < 0) return Err("unknown base style");
        auto c = GenerationConfig::forStyle(style);
        c.custom = true;
        c.name = json["name"].asString().unwrapOr("Preset");
        auto const& palette = json["palette"];
        for (int i = 0; i < kPaletteRoles; ++i) fromHex(palette[kRoleNames[i]].asString().unwrapOr(""), c.palette.roles[i]);
        fromHex(palette["sky"].asString().unwrapOr(""), c.palette.sky);
        fromHex(palette["ground"].asString().unwrapOr(""), c.palette.ground);
        if (json["disabled-objects"].isArray()) {
            for (auto const& id : json["disabled-objects"]) c.disabledObjects.insert(static_cast<int>(id.asInt().unwrapOr(0)));
        }
        auto percent = [&](char const* key, float& value) {
            value = std::clamp(static_cast<float>(json[key].asDouble().unwrapOr(value)), 0.f, 100.f);
        };
        percent("density", c.density);
        percent("detail", c.detail);
        percent("glow", c.glow);
        percent("background", c.background);
        percent("randomness", c.randomness);
        c.symmetry = json["symmetry"].asBool().unwrapOr(true);
        c.levelColors = json["level-colors"].asBool().unwrapOr(true);
        c.noHitbox = json["no-hitbox"].asBool().unwrapOr(false);
        c.spikes = json["spikes"].asBool().unwrapOr(true);
        c.onlyBackground = json["only-background"].asBool().unwrapOr(false);
        c.editorLayer = std::clamp(static_cast<int>(json["editor-layer"].asInt().unwrapOr(0)), 0, 999);
        c.backgroundLayer = std::clamp(static_cast<int>(json["background-layer"].asInt().unwrapOr(c.editorLayer)), 0, 999);
        c.seed = std::strtoull(json["seed"].asString().unwrapOr("1").c_str(), nullptr, 10);
        return Ok(c);
    }

    std::vector<GenerationConfig> presets::list() {
        std::vector<GenerationConfig> out;
        std::error_code ec;
        for (auto const& entry : fs::directory_iterator(folder(), ec)) {
            if (entry.path().extension() != ".json") continue;
            auto json = readFile(entry.path());
            auto preset = json.isOk() ? fromJson(json.unwrap()) : Err(json.unwrapErr());
            if (preset.isOk()) out.push_back(preset.unwrap());
            else log::warn("Skipped preset {}: {}", entry.path().filename().string(), preset.unwrapErr());
        }
        std::sort(out.begin(), out.end(), [](auto const& l, auto const& r) { return l.name < r.name; });
        return out;
    }

    Result<> presets::save(GenerationConfig const& config) {
        std::error_code ec;
        fs::create_directories(folder(), ec);
        std::ofstream file(pathFor(config.name), std::ios::binary);
        file << toJson(config).dump(2);
        file.flush();
        if (!file) return Err("Could not write the preset file.");
        return Ok();
    }

    void presets::remove(std::string const& name) {
        std::error_code ec;
        fs::remove(pathFor(name), ec);
        // Files copied in by hand may have a different file name.
        for (auto const& entry : fs::directory_iterator(folder(), ec)) {
            auto json = readFile(entry.path());
            if (json.isOk() && json.unwrap()["name"].asString().unwrapOr("") == name) {
                fs::remove(entry.path(), ec);
                return;
            }
        }
    }

    void presets::installExamples() {
        if (Mod::get()->getSavedValue<bool>("examples-installed", false)) return;
        std::error_code ec;
        fs::create_directories(folder(), ec);
        for (auto const& entry : fs::directory_iterator(fs::path(Mod::get()->getResourcesDir().string()), ec)) {
            if (entry.path().extension() != ".json") continue;
            auto json = readFile(entry.path());
            if (json.isErr()) continue;
            if (auto preset = fromJson(json.unwrap()); preset.isOk()) (void)save(preset.unwrap());
        }
        Mod::get()->setSavedValue("examples-installed", true);
    }

    void presets::loadObjectExtensions() {
        auto path = fs::path(Mod::get()->getConfigDir().string()) / "objects.json";
        std::error_code ec;
        if (!fs::exists(path, ec)) return;
        auto json = readFile(path);
        if (json.isErr() || !json.unwrap().isArray()) {
            log::warn("objects.json was ignored: it has to be a JSON array");
            return;
        }
        int added = 0;
        for (auto const& item : json.unwrap()) {
            ObjectDef def {};
            def.id = static_cast<int>(item["id"].asInt().unwrapOr(0));
            if (def.id <= 0 || !categoryFromName(item["category"].asString().unwrapOr(""), def.category)) {
                log::warn("objects.json: entry without a valid id and category");
                continue;
            }
            if (item["styles"].isArray()) {
                for (auto const& style : item["styles"]) {
                    if (int i = styleIndex(style.asString().unwrapOr("")); i >= 0) def.styles |= uint64_t {1} << i;
                }
            } else def.styles = AllStyles;
            def.base = static_cast<Role>(std::max(0, roleFromName(item["color"].asString().unwrapOr("detail"))));
            def.detail = static_cast<Role>(roleFromName(item["detail-color"].asString().unwrapOr("")));
            auto number = [&](char const* key, double fallback) { return static_cast<float>(item[key].asDouble().unwrapOr(fallback)); };
            def.w = std::max(1.f, number("width", 30));
            def.h = std::max(1.f, number("height", 30));
            def.minScale = std::clamp(number("min-scale", 1), 0.05f, 20.f);
            def.maxScale = std::clamp(number("max-scale", 1), def.minScale, 20.f);
            def.minRot = number("min-rotation", 0);
            def.maxRot = std::max(def.minRot, number("max-rotation", 0));
            DecorationDatabase::get().add(def);
            ++added;
        }
        log::info("objects.json: {} objects added", added);
    }
}
