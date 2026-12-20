#include "ModMenu.hpp"
#include "Language.hpp"
#include "Fit.hpp"
#include <Geode/ui/MDPopup.hpp>
#include "DailyPopup.hpp"
#include "Textures.hpp"

using namespace geode::prelude;

namespace yfad {
namespace {
    constexpr ccColor3B kGood {130, 255, 130}, kBad {255, 130, 120}, kWait {255, 220, 120};

    ccColor3B rankColor(online::Rank rank) {
        return std::array<ccColor3B, 3> {{{255, 255, 255}, {110, 220, 255}, {255, 90, 90}}}[static_cast<size_t>(rank)];
    }

    CCLabelBMFont* text(CCNode* parent, std::string const& value, CCPoint pos, float scale, char const* font = "bigFont.fnt", CCPoint anchor = {0.5f, 0.5f}) {
        auto label = CCLabelBMFont::create(value.c_str(), font);
        label->setScale(scale);
        label->setAnchorPoint(anchor);
        label->setPosition(pos);
        parent->addChild(label);
        return label;
    }

    void panel(CCNode* parent, CCRect area, GLubyte opacity = 75) {
        auto bg = NineSlice::create("square02b_001.png");
        bg->setScale(0.5f);
        bg->setContentSize(area.size * 2.f);
        bg->setColor({0, 0, 0});
        bg->setOpacity(opacity);
        bg->setPosition({area.getMidX(), area.getMidY()});
        parent->addChild(bg);
    }

    CCMenuItemSpriteExtra* button(CCMenu* menu, CCNode* target, char const* label, char const* bg, float width, CCPoint pos, SEL_MenuHandler callback, char const* id, float scale = 0.7f) {
        auto sprite = ButtonSprite::create(label, static_cast<int>(width / scale), true, "goldFont.fnt", bg, 30.f, 0.7f);
        sprite->setScale(scale);
        auto item = CCMenuItemSpriteExtra::create(sprite, target, callback);
        item->setPosition(pos);
        item->setID(id);
        menu->addChild(item);
        return item;
    }

    template <class T>
    T* present(T* popup, bool ready) {
        if (!ready) {
            delete popup;
            return nullptr;
        }
        popup->autorelease();
        popup->show();
        return popup;
    }
}

    // ---------------------------------------------------------------- main menu
    ModMenu* ModMenu::open() {
        auto popup = new ModMenu;
        return present(popup, popup->init());
    }

    bool ModMenu::init() {
        bool const daily = online::allowed(online::Feature::Daily);
        if (!Popup::init(400.f, daily ? 236.f : 200.f)) return false;
        yfad::lang::attach(this);
        yfad::fitToScreen(this);
        this->setID("mod-menu"_spr);
        this->setTitle("Autobuild", "goldFont.fnt", 0.75f, 18.f);
        panel(m_mainLayer, {16, 84, 368, 80});

        if (auto logo = yfad::textures::file("menu-button.png"_spr)) {
            logo->setScale(58.f / logo->getContentSize().height);
            logo->setPosition({54, 124});
            m_mainLayer->addChild(logo);
        }
        text(m_mainLayer, "Version " + Mod::get()->getVersion().toVString(), {94, 148}, 0.42f, "bigFont.fnt", {0, 0.5f});
        text(m_mainLayer, "Made by ikbenyfer", {376, 148}, 0.4f, "goldFont.fnt", {1, 0.5f});
        m_rank = text(m_mainLayer, "", {94, 126}, 0.42f, "bigFont.fnt", {0, 0.5f});
        m_player = text(m_mainLayer, "", {94, 103}, 0.6f, "chatFont.fnt", {0, 0.5f});
        m_status = text(m_mainLayer, "", {200, 71}, 0.6f, "chatFont.fnt");

        if (daily) button(m_buttonMenu, this, "Daily Challenge", "GJ_button_03.png", 170, {200, 187}, menu_selector(ModMenu::onDaily), "daily", 0.8f);

        m_row = CCMenu::create();
        m_row->setPosition({0, 0});
        m_mainLayer->addChild(m_row);
        this->refresh();

        this->setStatus("Looking for news...", kWait);
        online::refresh([self = Ref<ModMenu>(this)](Result<std::string> result) {
            self->refresh();
            if (self->m_busy) return;
            if (result.isErr()) return self->setStatus(result.unwrapErr(), kBad);
            if (online::restartNeeded()) self->setStatus("The update is ready. Restart the game to use it.", kGood);
            else if (auto const& update = online::knownUpdate()) self->setStatus("Version " + update->version + " is available.", kGood);
            else self->setStatus("");
        });
        online::checkNormal([self = Ref<ModMenu>(this)](Result<std::optional<online::Update>> result) {
            if (result.isOk()) self->m_normal = result.unwrap();
            self->refresh();
        });
        return true;
    }

    void ModMenu::refresh() {
        auto rank = online::rank();
        m_rank->setString(fmt::format("Rank: {}", online::rankName(rank)).c_str());
        m_rank->setColor(rankColor(rank));
        auto player = online::playerName();
        m_player->setString(player.empty() ? "Not signed in to Geometry Dash" : ("Signed in as " + player).c_str());

        m_row->removeAllChildren();
        bool dev = rank == online::Rank::Dev;
        float step = dev ? 93.f : 120.f, width = step - 14, x = 200 - step * (dev ? 1.5f : 1);
        button(m_row, this, online::restartNeeded() ? "Restart" : "Update", "GJ_button_01.png", width, {x, 38}, menu_selector(ModMenu::onUpdate), "update");
        button(m_row, this, "Insert Key", "GJ_button_02.png", width, {x + step, 38}, menu_selector(ModMenu::onKey), "insert-key");
        button(m_row, this, "Feedback", "GJ_button_03.png", width, {x + step * 2, 38}, menu_selector(ModMenu::onFeedback), "feedback");
        if (m_normal && !online::restartNeeded()) button(m_row, this, "Leave Beta", "GJ_button_06.png", 78, {332, 112}, menu_selector(ModMenu::onNormal), "leave-beta");
        if (online::allowed(online::Feature::Changelog)) button(m_row, this, "Changelog", "GJ_button_04.png", 78, {332, 132}, menu_selector(ModMenu::onChangelog), "changelog");
        auto langSprite = ButtonSprite::create(yfad::lang::dutch() ? "English" : "Nederlands", "bigFont.fnt", "GJ_button_05.png", 0.6f);
        langSprite->setScale(0.42f);
        auto lang = CCMenuItemExt::createSpriteExtra(langSprite, [this](CCMenuItemSpriteExtra*) {
            if (m_busy) return;
            yfad::lang::setDutch(!yfad::lang::dutch());
            this->refresh();
        });
        lang->setPosition({52, m_mainLayer->getContentSize().height - 18});
        lang->setID("language");
        m_row->addChild(lang);
        if (dev) button(m_row, this, "Dev Menu", "GJ_button_06.png", width, {x + step * 3, 38}, menu_selector(ModMenu::onDev), "dev-menu");
    }

    void ModMenu::setStatus(std::string const& value, ccColor3B color) {
        m_status->setString(value.c_str());
        m_status->setColor(color);
        m_status->limitLabelWidth(370, 0.6f, 0.1f);
    }

    void ModMenu::onDaily(CCObject*) { if (!m_busy) DailyPopup::open(); }

    /// What is new in every version, from changelog.md in the mod
    void ModMenu::onChangelog(CCObject*) {
        if (m_busy) return;
        auto text = Mod::get()->getMetadata().getChangelog();
        if (yfad::lang::dutch()) {
            if (auto nl = file::readString(Mod::get()->getResourcesDir() / "changelog-nl.md")) text = nl.unwrap();
        }
        MDPopup::create("Changelog", text ? *text : yfad::lang::tr("No changelog in this version."), "OK")->show();
    }

    void ModMenu::onUpdate(CCObject*) {
        if (m_busy) return;
        if (online::restartNeeded()) return game::restart(true);
        m_busy = true;
        this->setStatus("Looking for a newer version...", kWait);
        online::checkUpdate([self = Ref<ModMenu>(this)](Result<std::optional<online::Update>> result) {
            self->m_busy = false;
            if (result.isErr()) return self->setStatus(result.unwrapErr(), kBad);
            auto update = result.unwrap();
            if (!update) return self->setStatus("You have the newest version.", kGood);
            self->install(*update);
        });
    }

    void ModMenu::install(online::Update const& update) {
        m_busy = true;
        this->setStatus("Downloading " + update.version + "...", kWait);
        online::install(update, [self = Ref<ModMenu>(this)](Result<std::string> done) {
            self->m_busy = false;
            if (done.isErr()) return self->setStatus(done.unwrapErr(), kBad);
            self->refresh();
            self->setStatus(done.unwrap(), kGood);
            createQuickPopup("Update", done.unwrap(), "Later", "Restart", [](auto, bool now) { if (now) game::restart(true); });
        });
    }

    void ModMenu::onNormal(CCObject*) {
        if (m_busy || !m_normal) return;
        auto about = fmt::format("This puts back <cy>{}</c>, the normal version for all players. Your levels stay. With <cg>Update</c> you get the beta again.", m_normal->version);
        createQuickPopup("Leave Beta", about, "Cancel", "Go back", [self = Ref<ModMenu>(this)](auto, bool yes) { if (yes) self->install(*self->m_normal); });
    }

    void ModMenu::onKey(CCObject*) { if (!m_busy) KeyPopup::open(this); }
    void ModMenu::onDev(CCObject*) { if (!m_busy) DevMenu::open(); }

    // ---------------------------------------------------------------- key
    KeyPopup* KeyPopup::open(ModMenu* menu) {
        auto popup = new KeyPopup;
        return present(popup, popup->init(menu));
    }

    bool KeyPopup::init(ModMenu* menu) {
        if (!Popup::init(320.f, 150.f)) return false;
        yfad::lang::attach(this);
        yfad::fitToScreen(this);
        m_menu = menu;
        this->setID("key-popup"_spr);
        this->setTitle("Insert Key", "goldFont.fnt", 0.7f, 16.f);
        m_input = TextInput::create(280.f, "Type your key here", "chatFont.fnt");
        m_input->setFilter("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-");
        m_input->setMaxCharCount(40);
        m_input->setPosition({160, 94});
        m_input->setID("key-input");
        m_mainLayer->addChild(m_input);
        m_status = text(m_mainLayer, "Without a key your rank is Player.", {160, 64}, 0.55f, "chatFont.fnt");
        bool has = online::rank() != online::Rank::Player;
        button(m_buttonMenu, this, "Use Key", "GJ_button_01.png", 100, {has ? 100.f : 160.f, 32}, menu_selector(KeyPopup::onUse), "use-key");
        if (has) button(m_buttonMenu, this, "Remove Key", "GJ_button_06.png", 100, {220, 32}, menu_selector(KeyPopup::onForget), "remove-key");
        return true;
    }

    void KeyPopup::onUse(CCObject*) {
        if (m_busy) return;
        m_busy = true;
        auto say = [this](std::string const& value, ccColor3B color) {
            m_status->setString(value.c_str());
            m_status->setColor(color);
            m_status->limitLabelWidth(290, 0.55f, 0.1f);
        };
        say("Checking the key...", kWait);
        online::useKey(m_input->getString(), [self = Ref<KeyPopup>(this), say](Result<std::string> result) {
            self->m_busy = false;
            if (result.isErr()) return say(result.unwrapErr(), kBad);
            self->m_menu->refresh();
            self->m_menu->setStatus(result.unwrap(), kGood);
            self->onClose(nullptr);
        });
    }

    void KeyPopup::onForget(CCObject*) {
        if (m_busy) return;
        createQuickPopup("Remove Key", "Your rank becomes <cy>Player</c> again. You can type the same key again later.", "Cancel", "Remove",
            [self = Ref<KeyPopup>(this)](auto, bool yes) {
                if (!yes) return;
                online::forgetKey();
                self->m_menu->refresh();
                self->m_menu->setStatus("Your rank is now Player.");
                self->onClose(nullptr);
            });
    }

    // ---------------------------------------------------------------- feedback
    static constexpr std::array kKinds {"Bug", "Idea", "Other"};

    void ModMenu::onFeedback(CCObject*) { if (!m_busy) FeedbackPopup::open(); }

    FeedbackPopup* FeedbackPopup::open() {
        auto popup = new FeedbackPopup;
        return present(popup, popup->init());
    }

    bool FeedbackPopup::init() {
        if (!Popup::init(360.f, 180.f)) return false;
        yfad::lang::attach(this);
        yfad::fitToScreen(this);
        this->setID("feedback-popup"_spr);
        this->setTitle("Feedback", "goldFont.fnt", 0.7f, 16.f);
        m_kinds = CCMenu::create();
        m_kinds->setPosition({0, 0});
        m_mainLayer->addChild(m_kinds);
        m_input = TextInput::create(320.f, "What do you want to tell?", "chatFont.fnt");
        m_input->setCommonFilter(CommonFilter::Any);
        m_input->setMaxCharCount(150);
        m_input->setPosition({180, 96});
        m_input->setID("feedback-input");
        m_mainLayer->addChild(m_input);
        text(m_mainLayer, "Your browser opens with this text. You can write more there", {180, 72}, 0.55f, "chatFont.fnt");
        m_status = text(m_mainLayer, "and send it with a free GitHub account. Everybody can read it and see your player name.", {180, 59}, 0.55f, "chatFont.fnt");
        button(m_buttonMenu, this, "Next", "GJ_button_01.png", 100, {180, 30}, menu_selector(FeedbackPopup::onSend), "send");
        this->rebuild();
        return true;
    }

    void FeedbackPopup::rebuild() {
        m_kinds->removeAllChildren();
        for (int i = 0; i < 3; ++i) {
            button(m_kinds, this, kKinds[i], i == m_kind ? "GJ_button_01.png" : "GJ_button_04.png", 80, {92.f + i * 88, 130}, menu_selector(FeedbackPopup::onKind), kKinds[i], 0.6f)->setTag(i);
        }
    }

    void FeedbackPopup::onKind(CCObject* sender) {
        m_kind = sender->getTag();
        this->rebuild();
    }

    void FeedbackPopup::onSend(CCObject*) {
        std::string value = m_input->getString();
        if (value.find_first_not_of(' ') == std::string::npos) {
            m_status->setString("Type something first.");
            m_status->setColor(kBad);
            return;
        }
        web::openLinkInBrowser(online::feedbackUrl(kKinds[m_kind], value));
        this->onClose(nullptr);
    }

    // ---------------------------------------------------------------- dev menu
    static constexpr int kRows = 5;

    DevMenu* DevMenu::open() {
        if (online::rank() != online::Rank::Dev) return nullptr;
        auto popup = new DevMenu;
        return present(popup, popup->init());
    }

    bool DevMenu::init() {
        if (!Popup::init(420.f, 270.f)) return false;
        yfad::lang::attach(this);
        yfad::fitToScreen(this);
        this->setID("dev-menu"_spr);
        this->setTitle("Dev Menu", "goldFont.fnt", 0.7f, 16.f);
        panel(m_mainLayer, {16, 72, 388, 146});
        m_tabs = CCMenu::create();
        m_tabs->setPosition({0, 0});
        m_mainLayer->addChild(m_tabs);
        m_list = CCNode::create();
        m_mainLayer->addChild(m_list);
        m_listMenu = CCMenu::create();
        m_listMenu->setPosition({0, 0});
        m_mainLayer->addChild(m_listMenu);

        m_player = TextInput::create(150.f, "Player name", "chatFont.fnt");
        m_player->setFilter("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ");
        m_player->setMaxCharCount(15);
        m_player->setPosition({95, 48});
        m_player->setID("player-input");
        m_mainLayer->addChild(m_player);
        m_makeMenu = CCMenu::create();
        m_makeMenu->setPosition({0, 0});
        m_mainLayer->addChild(m_makeMenu);
        button(m_makeMenu, this, "New Beta Key", "GJ_button_01.png", 104, {232, 48}, menu_selector(DevMenu::onMakeKey), "new-beta-key", 0.6f)->setTag(1);
        button(m_makeMenu, this, "New Dev Key", "GJ_button_06.png", 104, {348, 48}, menu_selector(DevMenu::onMakeKey), "new-dev-key", 0.6f)->setTag(2);
        m_status = text(m_mainLayer, "", {210, 18}, 0.6f, "chatFont.fnt");
        this->rebuild();
        this->setStatus("Players get a change when they start the game or open the mod menu.");
        return true;
    }

    void DevMenu::rebuild() {
        m_tabs->removeAllChildren();
        m_list->removeAllChildren();
        m_listMenu->removeAllChildren();
        for (int i = 0; i < 3; ++i) {
            constexpr std::array names {"Features", "Keys", "Feedback"}, ids {"tab-features", "tab-keys", "tab-feedback"};
            button(m_tabs, this, names[i], i == m_tab ? "GJ_button_01.png" : "GJ_button_04.png", 92, {110.f + i * 100, 232}, menu_selector(DevMenu::onTab), ids[i], 0.6f)->setTag(i);
        }
        m_player->setVisible(m_tab == 1);
        m_makeMenu->setVisible(m_tab == 1);

        auto const& keys = online::keys();
        auto features = online::features();
        int count = static_cast<int>(m_tab == 0 ? features.size() : m_tab == 1 ? keys.size() : m_feedback.size()), pages = std::max(1, (count + kRows - 1) / kRows);
        m_page = std::clamp(m_page, 0, pages - 1);
        for (int row = 0; row < kRows && m_page * kRows + row < count; ++row) {
            int i = m_page * kRows + row;
            float y = 202.f - row * 28;
            if (m_tab == 0) {
                auto rank = online::needed(static_cast<online::Feature>(i));
                text(m_list, features[i].name, {28, y}, 0.4f, "bigFont.fnt", {0, 0.5f})->limitLabelWidth(190, 0.4f, 0.1f);
                char const* names[] {"Everybody", "Beta + Dev", "Only Dev"};
                char const* colors[] {"GJ_button_01.png", "GJ_button_02.png", "GJ_button_06.png"};
                int r = static_cast<int>(rank);
                button(m_listMenu, this, names[r], colors[r], 120, {328, y}, menu_selector(DevMenu::onFeature), fmt::format("feature-{}", features[i].id).c_str(), 0.6f)->setTag(i);
            } else if (m_tab == 2) {
                auto const& item = m_feedback[i];
                text(m_list, item.title, {28, y + 5}, 0.6f, "chatFont.fnt", {0, 0.5f})->limitLabelWidth(230, 0.6f, 0.1f);
                auto by = text(m_list, fmt::format("{}  -  {}  -  {}", item.author, online::rankName(item.rank), item.date), {28, y - 7}, 0.5f, "chatFont.fnt", {0, 0.5f});
                by->limitLabelWidth(230, 0.5f, 0.1f);
                by->setColor(rankColor(item.rank));
                button(m_listMenu, this, "Read", "GJ_button_02.png", 55, {300, y}, menu_selector(DevMenu::onReadFeedback), fmt::format("read-{}", i).c_str(), 0.6f)->setTag(i);
                button(m_listMenu, this, "Done", "GJ_button_01.png", 55, {363, y}, menu_selector(DevMenu::onCloseFeedback), fmt::format("done-{}", i).c_str(), 0.6f)->setTag(i);
            } else {
                auto const& key = keys[i];
                auto label = online::keyLabel(key.id);
                text(m_list, online::rankName(key.rank), {28, y}, 0.34f, "bigFont.fnt", {0, 0.5f})->setColor(rankColor(key.rank));
                auto about = label.empty() ? "key " + key.id : label;
                if (key.rank == online::Rank::Dev) about = key.owner.empty() ? "not used yet" : "used";
                text(m_list, about, {165, y}, 0.6f, "chatFont.fnt", {0, 0.5f})->limitLabelWidth(110, 0.6f, 0.1f);
                button(m_listMenu, this, key.enabled ? "On" : "Off", key.enabled ? "GJ_button_01.png" : "GJ_button_06.png", 70, {345, y}, menu_selector(DevMenu::onToggleKey), fmt::format("key-{}", i).c_str(), 0.6f)->setTag(i);
            }
        }
        if (!count && !m_busy) text(m_list, m_tab == 2 ? "There is no feedback now." : "There are no keys yet.", {210, 145}, 0.7f, "chatFont.fnt");
        if (pages > 1) for (int dir : {-1, 1}) {
            auto arrow = yfad::textures::frame("GJ_arrow_03_001.png");
            arrow->setScale(0.5f);
            arrow->setFlipX(dir > 0);
            auto item = CCMenuItemSpriteExtra::create(arrow, this, menu_selector(DevMenu::onPage));
            item->setTag(dir);
            item->setPosition({dir < 0 ? 30.f : 390.f, 232});
            m_listMenu->addChild(item);
        }
    }

    void DevMenu::setStatus(std::string const& value, ccColor3B color) {
        m_status->setString(value.c_str());
        m_status->setColor(color);
        m_status->limitLabelWidth(390, 0.6f, 0.1f);
    }

    bool DevMenu::start(std::string const& value) {
        if (m_busy) return false;
        m_busy = true;
        this->setStatus(value, kWait);
        return true;
    }

    void DevMenu::finished(Result<std::string> result) {
        m_busy = false;
        this->rebuild();
        if (result.isErr()) this->setStatus(result.unwrapErr(), kBad);
        else this->setStatus(result.unwrap(), kGood);
    }

    void DevMenu::onTab(CCObject* sender) {
        if (m_busy) return;
        m_tab = sender->getTag();
        m_page = 0;
        if (m_tab == 2) return this->loadFeedback();
        this->rebuild();
        this->setStatus(m_tab ? "A beta key only works for the player it is made for." : "Click a feature to choose who can use it.");
    }

    void DevMenu::loadFeedback() {
        if (!this->start("Reading the feedback...")) return;
        this->rebuild();
        online::readFeedback([self = Ref<DevMenu>(this)](Result<std::vector<online::Feedback>> result) {
            if (result.isErr()) return self->finished(Err(result.unwrapErr()));
            self->m_feedback = std::move(result).unwrap();
            self->finished(Ok("Every dev sees this list. Done takes something off it."));
        });
    }

    void DevMenu::onReadFeedback(CCObject* sender) {
        auto i = static_cast<size_t>(sender->getTag());
        if (i >= m_feedback.size()) return;
        auto const& item = m_feedback[i];
        FLAlertLayer::create(nullptr, "Feedback", fmt::format("From {} ({})\n\n{}\n\n{}", item.author, online::rankName(item.rank), item.title, item.body), "OK", nullptr, 400.f)->show();
    }

    void DevMenu::onCloseFeedback(CCObject* sender) {
        auto i = static_cast<size_t>(sender->getTag());
        if (i >= m_feedback.size() || !this->start("Saving...")) return;
        online::closeFeedback(m_feedback[i].number, [self = Ref<DevMenu>(this), number = m_feedback[i].number](Result<std::string> result) {
            if (result.isOk()) std::erase_if(self->m_feedback, [=](auto const& f) { return f.number == number; });
            self->finished(std::move(result));
        });
    }

    void DevMenu::onPage(CCObject* sender) {
        m_page += sender->getTag();
        this->rebuild();
    }

    void DevMenu::onFeature(CCObject* sender) {
        auto feature = static_cast<online::Feature>(sender->getTag());
        // Dev, beta, everybody and back to dev
        auto rank = static_cast<online::Rank>((static_cast<int>(online::needed(feature)) + 2) % 3);
        if (!this->start("Saving...")) return;
        online::setFeature(feature, rank, [self = Ref<DevMenu>(this)](auto result) { self->finished(std::move(result)); });
    }

    void DevMenu::onToggleKey(CCObject* sender) {
        auto i = static_cast<size_t>(sender->getTag());
        if (i >= online::keys().size() || !this->start("Saving...")) return;
        auto key = online::keys()[i];
        online::setKeyEnabled(key.id, !key.enabled, [self = Ref<DevMenu>(this)](auto result) { self->finished(std::move(result)); });
    }

    void DevMenu::onMakeKey(CCObject* sender) {
        if (!this->start("Making a key...")) return;
        auto rank = static_cast<online::Rank>(sender->getTag());
        online::makeKey(rank, m_player->getString(), [self = Ref<DevMenu>(this), rank, player = m_player->getString()](Result<std::string> result) {
            if (result.isErr()) return self->finished(std::move(result));
            auto key = result.unwrap();
            self->m_page = 1 << 20;  // the new key is on the last page
            clipboard::write(key);
            self->finished(Ok("The key is copied."));
            createQuickPopup("New Key", fmt::format("<cg>{}</c>\n\nRank: {}{}\nIt is copied. Keep it now: it <cr>cannot be shown again</c>.", key, online::rankName(rank),
                rank == online::Rank::Beta ? std::string("\nOnly for: ") + std::string(player) : std::string("\nOnly for the first computer that uses it")), "OK", nullptr, 340.f, nullptr);
        });
    }
}
