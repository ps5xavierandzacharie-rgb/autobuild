#include "DecoBlock.hpp"
#include "Language.hpp"
#include "Textures.hpp"
#include "DecoratorPopup.hpp"
#include "ModMenu.hpp"
#include "PresetStorage.hpp"
#include "PreviewSystem.hpp"
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>

using namespace geode::prelude;

$on_mod(Loaded) {
    yfad::presets::installExamples();
    yfad::presets::loadObjectExtensions();
    yfad::loadCurrentConfig();
}

// The object list of the game exists once the main menu is shown.
class $modify(DecoratorMenuLayer, MenuLayer) {
    // After Geode, so this button comes next to its button.
    static void onModify(auto& self) {
        (void)self.setHookPriorityAfterPost("MenuLayer::init", "geode.loader");
    }

    bool init() {
        if (!MenuLayer::init()) return false;
        static bool verified = false;
        if (!std::exchange(verified, true)) {
            auto& keys = ObjectToolbox::sharedState()->m_allKeys;
            auto& database = yfad::DecorationDatabase::get();
            auto removed = database.verify([&](int id) { return keys.find(id) != keys.end(); });
            log::info("Object database: {} entries, {} unknown ids removed", database.all().size(), removed);

            // Ranks, features and updates are read once every time the game starts.
            yfad::online::refresh([](auto result) {
                if (result.isErr()) log::warn("{}", result.unwrapErr());
                // After the rank is known: it decides which versions this player gets.
                yfad::online::checkUpdate([](auto result) {
                    if (result.isErr()) return log::warn("{}", result.unwrapErr());
                    if (auto update = result.unwrap()) {
                        Notification::create(yfad::lang::tr("Autobuild " + update->version + " is available"), NotificationIcon::Info, 3.f)->show();
                    }
                });
            });
        }

        auto sprite = yfad::textures::file("menu-button.png"_spr);
        auto menu = this->getChildByID("bottom-menu");
        if (!sprite || !menu) return true;
        auto neighbour = menu->getChildByID("geode.loader/geode-button");
        float height = neighbour ? neighbour->getScaledContentSize().height : 46.f;
        sprite->setScale(height / sprite->getContentSize().height);
        auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(DecoratorMenuLayer::onDecoratorMenu));
        button->setID("menu-button"_spr);
        if (neighbour) menu->insertAfter(button, neighbour);
        else menu->addChild(button);
        menu->updateLayout();
        return true;
    }

    void onDecoratorMenu(CCObject*) { yfad::ModMenu::open(); }
};

class $modify(DecoratorEditorUI, EditorUI) {
    struct Fields {
        std::vector<Ref<CreateMenuItem>> decoButtons;  // in the first tab of the build menu
        int decoActive = 0;                        // object of the one that is chosen
    };

    void setupCreateMenu() {
        EditorUI::setupCreateMenu();
        this->addDecoBlocks();
    }

    void addDecoBlocks() {
        m_fields->decoButtons.clear();
        if (!yfad::online::allowed(yfad::online::Feature::DecoBlock)) return;
        auto bar = m_createButtonBars ? typeinfo_cast<EditButtonBar*>(m_createButtonBars->firstObject()) : nullptr;
        if (!bar || !bar->m_buttonArray) return;
        for (auto const& kind : yfad::decoblock::kKinds) {
            if (yfad::decoblock::isSpike(kind.id) && !yfad::online::allowed(yfad::online::Feature::NewBuilder)) continue;
            auto button = this->getCreateBtn(kind.id, 4);
            auto image = button ? button->getNormalImage() : nullptr;
            if (!image) continue;
            for (auto child : CCArrayExt<CCNode*>(image->getChildren())) child->setVisible(false);
            auto logo = yfad::textures::file(kind.image, 36);
            logo->setScale(36.f / std::max(logo->getContentSize().width, logo->getContentSize().height));
            logo->setPosition(image->getContentSize() / 2);
            image->addChild(logo, 10);
            button->setTarget(this, menu_selector(DecoratorEditorUI::onDecoBlock));
            bar->m_buttonArray->insertObject(button, m_fields->decoButtons.size());
            m_fields->decoButtons.push_back(button);
        }
        auto manager = GameManager::sharedState();
        bar->reloadItems(manager->getIntGameVariable("0049"), manager->getIntGameVariable("0050"));
    }

    /// Other mods may build the tabs again after us. Then the Deco Blocks are put back.
    void checkDecoBlocks(float) {
        if (!yfad::online::allowed(yfad::online::Feature::DecoBlock)) return;
        auto bar = m_createButtonBars ? typeinfo_cast<EditButtonBar*>(m_createButtonBars->firstObject()) : nullptr;
        if (!bar || !bar->m_buttonArray) return;
        if (!m_fields->decoButtons.empty() && bar->m_buttonArray->containsObject(m_fields->decoButtons.front())) return;
        log::info("The Deco Blocks were not in the build menu; adding them again");
        this->addDecoBlocks();
        this->nameDecoBlocks();
    }
    void nameDecoBlocks() {
        for (auto const& button : m_fields->decoButtons) button->setID(fmt::format("{}/deco-{}", Mod::get()->getID(), button->m_objectID));
    }

    void onDecoBlock(CCObject* sender) {
        // The plain objects have the same ids; choosing the other one is not switching it off.
        auto kind = yfad::decoblock::kindOf(static_cast<CreateMenuItem*>(sender)->m_objectID);
        if (!kind) return;
        if (m_fields->decoActive != kind->id) m_selectedObjectIndex = 0;
        EditorUI::onCreateButton(sender);
        m_fields->decoActive = m_selectedObjectIndex == kind->id ? kind->id : 0;
        if (m_fields->decoActive) Notification::create(yfad::lang::tr(fmt::format("{}: place it where you want decoration", kind->name)), NotificationIcon::Info, 1.5f)->show();
    }

    void onCreateButton(CCObject* sender) {
        bool const own = std::any_of(m_fields->decoButtons.begin(), m_fields->decoButtons.end(), [&](auto const& b) { return b.data() == sender; });
        if (!own && std::exchange(m_fields->decoActive, 0)) m_selectedObjectIndex = 0;
        EditorUI::onCreateButton(sender);
    }

#if GEODE_COMP_GD_VERSION >= 22091
    GameObject* onCreateObject(int id) {
        auto object = EditorUI::onCreateObject(id);
        if (object && id == m_fields->decoActive) yfad::decoblock::mark(m_editorLayer, object);
        return object;
    }
#else
    // Before 2.2091 the game does not say which object it made: it is the newest one.
    void onCreateObject(int id) {
        auto const before = m_editorLayer->m_objects->count();
        EditorUI::onCreateObject(id);
        auto const after = m_editorLayer->m_objects->count();
        if (id == m_fields->decoActive && after > before) yfad::decoblock::mark(m_editorLayer, static_cast<GameObject*>(m_editorLayer->m_objects->objectAtIndex(after - 1)));
    }
#endif

    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;
        yfad::editor::resetSession();
        // Other mods give every build button a name of their own.
        this->nameDecoBlocks();
        this->scheduleOnce(schedule_selector(DecoratorEditorUI::checkDecoBlocks), 0.1f);
        yfad::decoblock::Overlay::attach(layer);

        auto icon = yfad::textures::frame("d_spiral_01_001.png");
        auto sprite = CircleButtonSprite::create(icon, CircleBaseColor::Cyan, CircleBaseSize::Small);
        sprite->setScale(0.8f);
        auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(DecoratorEditorUI::onAutoDecorator));
        button->setID("auto-decorator-button"_spr);

        if (auto menu = this->getChildByID("undo-menu")) {
            menu->addChild(button);
            menu->updateLayout();
        } else {
            auto own = CCMenu::create();
            own->setPosition({160, CCDirector::get()->getWinSize().height - 20});
            own->setID("auto-decorator-menu"_spr);
            own->addChild(button);
            this->addChild(own);
        }
        return true;
    }

    void onAutoDecorator(CCObject*) { yfad::DecoratorPopup::open(m_editorLayer); }
};

class $modify(LevelEditorLayer) {
    void onPlaytest() {
        // A preview is not part of the level and would only be in the way.
        yfad::PreviewBar::hide();
        yfad::PreviewSystem::clear();
        LevelEditorLayer::onPlaytest();
    }
};
