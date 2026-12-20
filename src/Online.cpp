#include "Online.hpp"
#include <Geode/utils/base64.hpp>
#if __has_include(<Geode/utils/crypto.hpp>)
#include <Geode/utils/crypto.hpp>
#else
#include <Geode/utils/hash.hpp>
#endif
#include <Geode/utils/file.hpp>
#include <Geode/utils/random.hpp>
#include <Geode/utils/web.hpp>
#include <thread>
#ifdef GEODE_IS_WINDOWS
#include <Windows.h>
#endif

using namespace geode::prelude;

namespace yfad::online {
namespace {
    constexpr auto kRepo = "ikbenyfer/yf-auto-decorator";
    constexpr auto kConfigPath = "online/config.json";
#if GEODE_COMP_GD_VERSION >= 22091
    constexpr auto kPackage = "yf.auto-decorator.geode";
#else
    // Geometry Dash 2.2081 has a package of its own; updates must not bring the one for 2.2091.
    constexpr auto kPackage = "yf.auto-decorator-2.2081.geode";
#endif

    constexpr std::array<FeatureInfo, static_cast<size_t>(Feature::Count)> kFeatures {{
        {"build-level", "Build Level", Rank::Player},
        {"auto-music", "Auto Music", Rank::Player},
        {"beat-sync", "Clicks on the beat", Rank::Player},
        // Open to everyone; also without an answer of GitHub. Without a rank: beta playtesters first.
        {"deco-block", "Deco Block", Rank::Player},
        {"only-background", "Only Background", Rank::Player},
        {"no-hitbox", "Blocks without hitbox", Rank::Player},
        {"deco-layer", "Choose the layer", Rank::Player},
        {"song-id", "Build on a song ID", Rank::Player},
        {"new-builder", "New level builder", Rank::Player},
        {"game-song", "Choose a main game song", Rank::Player},
        {"triggers", "Trigger effects", Rank::Player},
        {"themes", "New themes", Rank::Player},
        {"route", "Show route", Rank::Player},
        {"gets-harder", "Gets harder", Rank::Player},
        {"random-name", "Random name", Rank::Player},
        {"jukebox", "Jukebox songs (NONG)", Rank::Player},
        {"boss-fight", "Boss fight", Rank::Player},
        {"daily", "Daily challenge", Rank::Player},
        {"song-beat", "Better beat sync", Rank::Player},
        {"song-lists", "NCS and saved songs", Rank::Player},
        {"new-boss", "New boss every time", Rank::Player},
        {"platformer", "Platformer levels", Rank::Player},
        {"changelog", "Changelog in the menu", Rank::Player},
        {"beat-tap", "Tap the beat yourself", Rank::Player},
        {"tower", "Platformer: Tower", Rank::Player},
        {"newgrounds-music", "Auto music from Newgrounds", Rank::Player},
        {"platformer-parts", "Platformer: choose orbs and pads", Rank::Player},
        {"room-ship", "Rooms with a ship", Rank::Player},
        {"macro", "Save a macro (.gdr) of a built level", Rank::Player},
        {"community-themes", "Themes: Nine Circles, Final Fantasy", Rank::Player},
        {"more-themes", "10 more themes: Jungle to Circus", Rank::Player},
        {"requested-themes", "Themes: Slaughter, Tidal Wave", Rank::Player},
    }};

    struct State {
        matjson::Value config = matjson::Value::object();
        std::vector<Key> keys;
        Rank rank = Rank::Player;
        std::optional<Update> update;
        bool restart = false;
        std::time_t changed = 0;  // last change made on this computer
    };

    std::optional<Rank> rankFrom(std::string_view id) {
        for (auto r : {Rank::Player, Rank::Beta, Rank::Dev}) if (id == rankId(r)) return r;
        return std::nullopt;
    }

    std::string lower(std::string text) {
        for (auto& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return text;
    }
    /// Upper case, without spaces around it
    std::string clean(std::string text) {
        std::erase_if(text, [](unsigned char c) { return std::isspace(c); });
        for (auto& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return text;
    }
    std::string hashOf(std::string const& key, std::string const& extra) {
        return sha256(std::string_view("yf-auto-decorator:" + key + ":" + extra)).toString();
    }

    std::string computer() {
#ifndef GEODE_IS_WINDOWS
        // Dev keys belong to a computer; a phone gets a number of its own.
        auto id = Mod::get()->getSavedValue<std::string>("device", "");
        if (id.empty()) Mod::get()->setSavedValue("device", id = fmt::format("{:016x}{:016x}", utils::random::generate<uint64_t>(), utils::random::generate<uint64_t>()));
        return id;
#else
        wchar_t id[128] {};
        DWORD size = sizeof(id);
        RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, id, &size);
        std::string out;
        for (auto c : std::wstring_view(id)) out += static_cast<char>(c);
        return out;
#endif
    }

    std::vector<Key> readKeys(matjson::Value const& config) {
        std::vector<Key> out;
        auto list = config.get("keys");
        if (list.isErr() || !list.unwrap().isArray()) return out;
        for (auto const& v : list.unwrap()) {
            Key k;
            k.id = v["id"].asString().unwrapOr("");
            k.hash = v["hash"].asString().unwrapOr("");
            k.owner = v["owner"].asString().unwrapOr("");
            k.enabled = v["enabled"].asBool().unwrapOr(false);
            auto rank = rankFrom(v["rank"].asString().unwrapOr(""));
            if (k.id.empty() || k.hash.empty() || !rank || *rank == Rank::Player) continue;
            k.rank = *rank;
            out.push_back(std::move(k));
        }
        return out;
    }

    /// Whether this key belongs to this player or computer
    constexpr auto kOwnerAccount = "IKBENYFER";
    bool fits(Key const& k, std::string const& key) {
        if (k.rank == Rank::Dev) {
#ifndef GEODE_IS_WINDOWS
            // A phone cannot write to GitHub, so it cannot claim a key. An unclaimed dev key works there
            // only for the account of the owner of the mod, spelled exactly like this.
            if (k.owner.empty()) return k.hash == hashOf(key, "dev") && playerName() == kOwnerAccount;
#endif
            return k.hash == hashOf(key, "dev") && k.owner == hashOf(key, computer());
        }
        auto player = playerName();
        return !player.empty() && k.hash == hashOf(key, lower(player));
    }

    State& state() {
        static State s = [] {
            State s;
            // The last known answer, for playing without internet
            s.config = Mod::get()->getSavedValue<matjson::Value>("online-config", matjson::Value::object());
            s.keys = readKeys(s.config);
            return s;
        }();
        return s;
    }

    void updateRank() {
        auto& s = state();
        auto key = Mod::get()->getSavedValue<std::string>("key", "");
        s.rank = Rank::Player;
        if (key.empty()) return;
        for (auto const& k : s.keys) if (k.enabled && fits(k, key)) s.rank = std::max(s.rank, k.rank);
    }

    bool accept(matjson::Value config) {
        if (!config.isObject() || !config["features"].isObject() || !config["keys"].isArray()) return false;
        auto& s = state();
        s.config = std::move(config);
        s.keys = readKeys(s.config);
        Mod::get()->setSavedValue("online-config", s.config);
        updateRank();
        return true;
    }

    // ---------------------------------------------------------------- GitHub CLI
    /// Runs `gh` without a window. Never with text from a player on the command line.
    Result<std::string> runGitHub(std::wstring arguments, std::string const& input) {
#ifndef GEODE_IS_WINDOWS
        return Err("This only works on the computer of the owner of the mod.");
#else
        wchar_t path[MAX_PATH] {};
        if (!SearchPathW(nullptr, L"gh.exe", nullptr, MAX_PATH, path, nullptr)) {
            ExpandEnvironmentStringsW(L"%ProgramFiles%\\GitHub CLI\\gh.exe", path, MAX_PATH);
            if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return Err("GitHub CLI is not installed on this computer.");
        }
        SECURITY_ATTRIBUTES inherit {sizeof(inherit), nullptr, TRUE};
        HANDLE inRead, inWrite, outRead, outWrite;
        if (!CreatePipe(&inRead, &inWrite, &inherit, 1 << 20)) return Err("Cannot start GitHub CLI.");
        if (!CreatePipe(&outRead, &outWrite, &inherit, 0)) return CloseHandle(inRead), CloseHandle(inWrite), Err("Cannot start GitHub CLI.");
        SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW info {};
        info.cb = sizeof(info);
        info.dwFlags = STARTF_USESTDHANDLES;
        info.hStdInput = inRead;
        info.hStdOutput = info.hStdError = outWrite;
        PROCESS_INFORMATION process {};
        std::wstring line = L"\"" + std::wstring(path) + L"\" " + arguments;
        bool started = CreateProcessW(path, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &info, &process);
        CloseHandle(inRead);
        CloseHandle(outWrite);
        std::string out;
        DWORD code = 1, count = 0;
        if (started) {
            WriteFile(inWrite, input.data(), static_cast<DWORD>(input.size()), &count, nullptr);
            CloseHandle(inWrite);
            char buffer[4096];
            while (ReadFile(outRead, buffer, sizeof(buffer), &count, nullptr) && count) out.append(buffer, count);
            WaitForSingleObject(process.hProcess, 30000);
            GetExitCodeProcess(process.hProcess, &code);
            CloseHandle(process.hProcess);
            CloseHandle(process.hThread);
        } else {
            CloseHandle(inWrite);
        }
        CloseHandle(outRead);
        if (code != 0) {
            log::warn("GitHub CLI: {}", out.substr(0, 400));
            return Err("GitHub refused this. Only the owner of the mod can do it, on a computer where GitHub CLI is signed in.");
        }
        return Ok(std::move(out));
#endif
    }

    struct Remote { matjson::Value config; std::string sha; };
    Result<Remote> readRemote() {
        auto path = fmt::format("api repos/{}/contents/{}", kRepo, kConfigPath);
        GEODE_UNWRAP_INTO(auto text, runGitHub(std::wstring(path.begin(), path.end()), ""));
        auto answer = matjson::parse(text);
        if (answer.isErr()) return Err("GitHub gave an unexpected answer.");
        auto file = answer.unwrap();
        auto content = file["content"].asString().unwrapOr("");
        std::erase_if(content, [](char c) { return c == '\n' || c == '\r'; });
        auto bytes = utils::base64::decodeString(content, utils::base64::Base64Variant::Normal);
        if (bytes.isErr()) return Err("GitHub gave an unexpected answer.");
        auto config = matjson::parse(bytes.unwrap());
        if (config.isErr()) return Err("The online settings are damaged.");
        return Ok(Remote {config.unwrap(), file["sha"].asString().unwrapOr("")});
    }

    /// Changes the online settings. The change is made to the newest version, and GitHub refuses it when
    /// somebody else was first.
    using Change = std::function<Result<std::string>(matjson::Value&)>;
    void edit(std::string reason, Change change, Done done) {
        std::thread([reason = std::move(reason), change = std::move(change), done = std::move(done)]() mutable {
            auto work = [&]() -> Result<std::pair<std::string, matjson::Value>> {
                GEODE_UNWRAP_INTO(auto remote, readRemote());
                GEODE_UNWRAP_INTO(auto message, change(remote.config));
                auto text = remote.config.dump(2) + "\n";
                auto body = matjson::makeObject({
                    {"message", reason}, {"sha", remote.sha},
                    {"content", utils::base64::encode(text, utils::base64::Base64Variant::Normal)}
                });
                auto path = fmt::format("api -X PUT repos/{}/contents/{} --input -", kRepo, kConfigPath);
                GEODE_UNWRAP(runGitHub(std::wstring(path.begin(), path.end()), body.dump(0)));
                return Ok(std::pair {std::move(message), std::move(remote.config)});
            };
            auto result = work();
            queueInMainThread([result = std::move(result), done = std::move(done)]() mutable {
                if (result.isErr()) return done(Err(result.unwrapErr()));
                auto [message, config] = std::move(result).unwrap();
                accept(std::move(config));
                state().changed = std::time(nullptr);
                done(Ok(std::move(message)));
            });
        }).detach();
    }

    std::string randomKey(Rank rank) {
        constexpr std::string_view letters = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";  // 32, without look-alikes
        std::string out = rank == Rank::Dev ? "DEV" : "BETA";
        uint64_t bits = 0;
        for (int i = 0; i < 20; ++i) {
            if (i % 10 == 0) bits = utils::random::secureU64();
            if (i % 5 == 0) out += '-';
            out += letters[bits % 32];
            bits /= 32;
        }
        return out;
    }

    web::WebRequest request() {
        web::WebRequest r;
        r.userAgent("yf-auto-decorator");
#if __has_include(<Geode/utils/crypto.hpp>)
        r.timeout(asp::Duration::fromSecs(60));
#else
        r.timeout(std::chrono::seconds(60));
#endif
        return r;
    }
}

    char const* rankName(Rank rank) { return std::array {"Player", "Beta Playtester", "Dev"}[static_cast<size_t>(rank)]; }
    char const* rankId(Rank rank) { return std::array {"player", "beta", "dev"}[static_cast<size_t>(rank)]; }

    // ---------------------------------------------------------------- features
    std::span<FeatureInfo const> features() { return kFeatures; }

    Rank needed(Feature feature) {
        auto const& info = kFeatures[static_cast<size_t>(feature)];
        auto const& config = state().config;
#ifdef YFAD_DEVTOOLS
        if (std::getenv("YFAD_OFFLINE")) return info.start.value_or(Rank::Beta);  // as if GitHub never answered
#endif
        if (config.isObject() && config["features"].isObject()) {
            if (auto rank = rankFrom(config["features"][info.id].asString().unwrapOr(""))) return *rank;
        }
        return info.start.value_or(Rank::Beta);
    }
    bool allowed(Feature feature) { return rank() >= needed(feature); }

    // ---------------------------------------------------------------- keys
    std::vector<Key> const& keys() { return state().keys; }

    Rank rank() {
#ifdef YFAD_DEVTOOLS
        if (auto text = std::getenv("YFAD_RANK")) return rankFrom(text).value_or(Rank::Player);
#endif
        // The account is known a little later than the mod is loaded.
        updateRank();
        return state().rank;
    }

    std::string playerName() {
#ifdef YFAD_DEVTOOLS
        if (auto name = std::getenv("YFAD_PLAYER")) return name;  // the test copy has no account
#endif
        auto account = GJAccountManager::sharedState();
        return account && account->m_accountID > 0 ? std::string(account->m_username) : "";
    }

    void refresh(Done done) {
        // GitHub keeps giving the old answer for a minute. What was just changed here is newer than that.
        if (std::time(nullptr) - state().changed < 120) return done(Ok("Up to date."));
        auto read = [](web::WebResponse const& response) {
            if (!response.ok()) return false;
            auto json = response.json();
            return json.isOk() && accept(json.unwrap());
        };
        // The API is at most a minute behind but answers 60 times an hour; the file server can be 5 minutes behind.
        auto api = request();
        api.header("Accept", "application/vnd.github.raw+json");
        async::spawn(api.get(fmt::format("https://api.github.com/repos/{}/contents/{}", kRepo, kConfigPath)), [read, done = std::move(done)](web::WebResponse response) mutable {
            if (read(response)) return done(Ok("Up to date."));
            async::spawn(request().get(fmt::format("https://raw.githubusercontent.com/{}/main/{}", kRepo, kConfigPath)), [read, done = std::move(done)](web::WebResponse response) mutable {
                if (read(response)) return done(Ok("Up to date."));
                done(Err("No connection with GitHub."));
            });
        });
    }

    void useKey(std::string text, Done done) {
        auto key = clean(std::move(text));
        if (key.size() < 8) return done(Err("This is not a key."));
        refresh([key, done = std::move(done)](Result<std::string> result) mutable {
            if (result.isErr()) return done(Err(result.unwrapErr()));
            auto finish = [key](Key const& k) {
                Mod::get()->setSavedValue("key", key);
                updateRank();
                return fmt::format("Your rank is now {}.", rankName(k.rank));
            };
            for (auto const& k : keys()) {
                if (k.rank == Rank::Dev && k.hash == hashOf(key, "dev")) {
                    if (!k.enabled) return done(Err("This key is switched off."));
                    if (fits(k, key)) return done(Ok(finish(k)));
                    if (!k.owner.empty()) return done(Err("This key has already been used."));
#ifndef GEODE_IS_WINDOWS
                    return done(Err(fmt::format("On a phone this key only works when you are signed in as {}.", kOwnerAccount)));
#endif
                    // The first computer claims the key.
                    auto claim = [id = k.id, owner = hashOf(key, computer())](matjson::Value& config) -> Result<std::string> {
                        for (auto& v : config["keys"]) {
                            if (v["id"].asString().unwrapOr("") != id) continue;
                            if (!v["owner"].asString().unwrapOr("").empty()) return Err("This key has already been used.");
                            v["owner"] = owner;
                            return Ok("");
                        }
                        return Err("This key does not exist.");
                    };
                    return edit("Use a key", claim, [finish, k, done = std::move(done)](Result<std::string> r) mutable {
                        if (r.isErr()) return done(Err(r.unwrapErr()));
                        done(Ok(finish(k)));
                    });
                }
                if (k.rank != Rank::Dev && fits(k, key)) {
                    if (!k.enabled) return done(Err("This key is switched off."));
                    return done(Ok(finish(k)));
                }
            }
            if (key.starts_with("BETA") && playerName().empty()) return done(Err("Sign in to your Geometry Dash account first."));
            done(Err("Unknown key, or made for another player. Is it brand new? Try again in a minute."));
        });
    }

    void forgetKey() {
        Mod::get()->setSavedValue("key", std::string());
        updateRank();
    }

    // ---------------------------------------------------------------- dev menu
    void makeKey(Rank rank, std::string player, Done done) {
        player.erase(0, player.find_first_not_of(' '));
        player.erase(player.find_last_not_of(' ') + 1);
        if (rank == Rank::Player) return done(Err("Players do not need a key."));
        if (rank == Rank::Beta && player.empty()) return done(Err("Type the Geometry Dash name of the player first."));
        auto key = randomKey(rank);
        auto id = fmt::format("{:08x}", static_cast<uint32_t>(utils::random::secureU64()));
        auto hash = hashOf(key, rank == Rank::Dev ? "dev" : lower(player));
        edit("Add a key", [=](matjson::Value& config) -> Result<std::string> {
            config["keys"].push(matjson::makeObject({{"id", id}, {"rank", rankId(rank)}, {"hash", hash}, {"owner", ""}, {"enabled", true}}));
            return Ok(key);
        }, [id, label = rank == Rank::Dev ? "dev" : player, done = std::move(done)](Result<std::string> result) mutable {
            if (result.isOk()) {
                auto labels = Mod::get()->getSavedValue<matjson::Value>("key-labels", matjson::Value::object());
                labels[id] = label;
                Mod::get()->setSavedValue("key-labels", labels);
            }
            done(std::move(result));
        });
    }

    void setKeyEnabled(std::string id, bool enabled, Done done) {
        edit(enabled ? "Switch a key on" : "Switch a key off", [=](matjson::Value& config) -> Result<std::string> {
            for (auto& v : config["keys"]) {
                if (v["id"].asString().unwrapOr("") != id) continue;
                v["enabled"] = enabled;
                return Ok(enabled ? "The key works again." : "The key is switched off.");
            }
            return Err("This key does not exist.");
        }, std::move(done));
    }

    /// Makes the version that runs here available to everybody, if it was not yet.
    static Result<bool> releaseThisVersion() {
        auto path = fmt::format("api repos/{}/releases/tags/{}", kRepo, Mod::get()->getVersion().toVString());
        GEODE_UNWRAP_INTO(auto text, runGitHub(std::wstring(path.begin(), path.end()), ""));
        auto release = matjson::parse(text);
        if (release.isErr()) return Err("GitHub gave an unexpected answer.");
        if (!release.unwrap()["prerelease"].asBool().unwrapOr(false)) return Ok(false);
        path = fmt::format("api -X PATCH repos/{}/releases/{} --input -", kRepo, release.unwrap()["id"].asInt().unwrapOr(0));
        GEODE_UNWRAP(runGitHub(std::wstring(path.begin(), path.end()), R"({"prerelease":false,"make_latest":"true"})"));
        return Ok(true);
    }

    void setFeature(Feature feature, Rank rank, Done done) {
        auto info = kFeatures[static_cast<size_t>(feature)];
        edit(fmt::format("Feature {} for {}", info.id, rankId(rank)), [=](matjson::Value& config) -> Result<std::string> {
            config["features"][info.id] = rankId(rank);
            auto message = fmt::format("{}: {}.", info.name, rank == Rank::Player ? "everybody" : rank == Rank::Beta ? "beta playtesters and devs" : "only devs");
            if (rank == Rank::Player) {
                // Players can only use it when they also get the version that has it.
                auto released = releaseThisVersion();
                if (released.isErr()) return Err("This version could not be released for everybody, so nothing was changed.");
                if (released.unwrap()) message += " This version is now for everybody.";
            }
            return Ok(message);
        }, std::move(done));
    }

    std::string keyLabel(std::string const& id) {
        auto labels = Mod::get()->getSavedValue<matjson::Value>("key-labels", matjson::Value::object());
        return labels.isObject() ? labels[id].asString().unwrapOr("") : "";
    }

    // ---------------------------------------------------------------- updates
    std::optional<Update> const& knownUpdate() { return state().update; }
    bool restartNeeded() { return state().restart; }

    namespace {
        using Found = geode::Function<void(Result<std::optional<Update>>)>;

        /// Reads the releases and gives the newest one that fits.
        void findRelease(bool early, std::function<bool(VersionInfo const&)> fits, Found done) {
            // "latest" leaves out pre-releases, the list has them all.
            auto url = fmt::format("https://api.github.com/repos/{}/releases{}", kRepo, early ? "?per_page=20" : "/latest");
            async::spawn(request().get(url), [early, fits = std::move(fits), done = std::move(done)](web::WebResponse response) mutable {
                if (response.code() == 404) return done(Ok(std::nullopt));  // nothing released yet
                if (!response.ok()) return done(Err(response.code() == 403 ? "GitHub is busy. Try again in an hour." : "No connection with GitHub."));
                auto json = response.json();
                if (json.isErr() || json.unwrap().isArray() != early) return done(Err("GitHub gave an unexpected answer."));
                std::vector<matjson::Value> releases;
                if (early) for (auto const& release : json.unwrap()) releases.push_back(release);
                else releases.push_back(json.unwrap());

                std::optional<Update> found;
                std::optional<VersionInfo> newest;
                bool unfinished = false;
                for (auto const& release : releases) {
                    auto version = VersionInfo::parse(release["tag_name"].asString().unwrapOr(""));
                    if (version.isErr() || !fits(version.unwrap()) || (newest && version.unwrap() <= *newest)) continue;
                    unfinished = true;
                    if (release["assets"].isArray()) for (auto const& asset : release["assets"]) {
                        if (asset["name"].asString().unwrapOr("") != kPackage) continue;
                        auto digest = asset["digest"].asString().unwrapOr("");
                        auto link = asset["browser_download_url"].asString().unwrapOr("");
                        if (!digest.starts_with("sha256:") || !link.starts_with(fmt::format("https://github.com/{}/", kRepo))) break;
                        newest = version.unwrap();
                        found = Update {newest->toVString(), link, digest.substr(7)};
                    }
                }
                if (!found && unfinished) return done(Err("That version is not ready to download yet."));
                done(Ok(std::move(found)));
            });
        }
    }

    void checkUpdate(Found done) {
        auto newer = [](VersionInfo const& version) { return version > Mod::get()->getVersion(); };
        findRelease(rank() >= Rank::Beta, newer, [done = std::move(done)](Result<std::optional<Update>> result) mutable {
            state().update = result.isOk() ? result.unwrap() : std::nullopt;
            done(std::move(result));
        });
    }

    void checkNormal(Found done) {
        findRelease(false, [](VersionInfo const& version) { return version < Mod::get()->getVersion(); }, std::move(done));
    }

    void install(Update const& update, Done done) {
        async::spawn(request().get(update.url), [update, done = std::move(done)](web::WebResponse response) mutable {
            if (!response.ok()) return done(Err("The download failed. Try again."));
            auto const& data = response.data();
            if (sha256(std::span<uint8_t const>(data.data(), data.size())).toString() != update.sha256) {
                return done(Err("The download is damaged, so nothing was changed. Try again."));
            }
            auto written = file::writeBinarySafe(Mod::get()->getPackagePath(), data);
            if (written.isErr()) {
                log::error("Update: {}", written.unwrapErr());
                return done(Err("The file of the mod could not be replaced."));
            }
            state().restart = true;
            state().update.reset();
            log::info("Update {} is in place", update.version);
            done(Ok(fmt::format("{} is installed. Restart the game to use it.", update.version)));
        });
    }

    // ---------------------------------------------------------------- feedback
    namespace {
        std::string urlText(std::string_view text) {
            std::string out;
            for (unsigned char c : text) {
                if (std::isalnum(c) && c < 128) out += static_cast<char>(c);
                else out += fmt::format("%{:02X}", c);
            }
            return out;
        }

        /// Anybody can write feedback, so nothing in it may act as markup or miss in the fonts of the game.
        std::string plain(std::string const& text, size_t limit) {
            std::string out;
            for (unsigned char c : text) {
                if (out.size() >= limit) { out += "..."; break; }
                if (c == '\n') out += '\n';
                else if (c == '<') out += '(';
                else if (c == '>') out += ')';
                else if (c >= 32 && c < 127) out += static_cast<char>(c);
                else if (c >= 0xC0) out += '?';  // one mark for each letter the fonts do not have
            }
            return out;
        }
    }

    std::string feedbackUrl(std::string const& kind, std::string const& text) {
        auto body = fmt::format("{}\n\n(Version {}, rank {}, player {})", text, Mod::get()->getVersion().toVString(), rankName(rank()), playerName().empty() ? "-" : playerName());
        return fmt::format("https://github.com/{}/issues/new?title={}&body={}", kRepo, urlText(kind + ": " + text.substr(0, 60)), urlText(body));
    }

    void readFeedback(geode::Function<void(Result<std::vector<Feedback>>)> done) {
        async::spawn(request().get(fmt::format("https://api.github.com/repos/{}/issues?state=open&per_page=50", kRepo)), [done = std::move(done)](web::WebResponse response) mutable {
            auto json = response.ok() ? response.json().ok() : std::nullopt;
            if (!json || !json->isArray()) return done(Err(response.code() == 403 ? "GitHub is busy. Try again in an hour." : "No connection with GitHub."));
            std::vector<Feedback> out;
            for (auto const& v : *json) {
                if (v.contains("pull_request")) continue;
                auto body = v["body"].asString().unwrapOr("");
                auto author = v["user"]["login"].asString().unwrapOr("");
                auto rank = Rank::Player;
                // The last line is from the mod
                if (auto at = body.rfind("(Version "); at != std::string::npos) {
                    auto line = body.substr(at, body.find(')', at) - at);
                    for (auto r : {Rank::Beta, Rank::Dev}) if (line.find(fmt::format("rank {}", rankName(r))) != std::string::npos) rank = r;
                    if (auto name = line.find(", player "); name != std::string::npos && line.substr(name + 9) != "-") author = line.substr(name + 9);
                }
                out.push_back({static_cast<int>(v["number"].asInt().unwrapOr(0)), plain(v["title"].asString().unwrapOr(""), 80), plain(body, 500),
                    plain(author, 40), v["created_at"].asString().unwrapOr("").substr(0, 10), rank});
            }
            std::stable_sort(out.begin(), out.end(), [](auto const& a, auto const& b) { return (a.rank == Rank::Beta) > (b.rank == Rank::Beta); });
            done(Ok(std::move(out)));
        });
    }

    void closeFeedback(int number, Done done) {
        std::thread([number, done = std::move(done)]() mutable {
            auto path = fmt::format("api -X PATCH repos/{}/issues/{} --input -", kRepo, number);
            auto result = runGitHub(std::wstring(path.begin(), path.end()), R"({"state":"closed"})");
            queueInMainThread([result = std::move(result), done = std::move(done)]() mutable {
                if (result.isErr()) return done(Err(result.unwrapErr()));
                done(Ok("Done. It is off the list."));
            });
        }).detach();
    }
}
