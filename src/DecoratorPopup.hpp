#pragma once
#include "EditorIntegration.hpp"
#include "StylePresets.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include "Compat.hpp"

namespace yfad {
    /// The settings of the menu. Kept while the game runs and saved with the mod.
    GenerationConfig& currentConfig();
    void loadCurrentConfig();
    void storeCurrentConfig();

    class DecoratorPopup : public geode::Popup {
    public:
        static DecoratorPopup* open(LevelEditorLayer* layer);
        /// Generates right away, used by the bar below a preview.
        void generate(bool newSeed);
        /// The settings without the features this rank does not have
        static GenerationConfig usableConfig();

    protected:
        bool init(LevelEditorLayer* layer);
        void onClose(cocos2d::CCObject* sender) override;
        void keyBackClicked() override;

    private:
        void buildStyles();
        void buildSettings();
        void buildActions();
        void refresh();
        void rebuildSwatches();
        void selectStyle(int index);
        void makeCustom();
        void setStatus(std::string const& text, cocos2d::ccColor3B color = {255, 255, 255});
        void setBusy(bool busy);

        void onNextStyle(cocos2d::CCObject* sender);
        void onSearchThemes(cocos2d::CCObject* sender);
        void onCustom(cocos2d::CCObject* sender);
        void onColor(cocos2d::CCObject* sender);
        void onObjects(cocos2d::CCObject* sender);
        void onNewSeed(cocos2d::CCObject* sender);
        void onAnalyze(cocos2d::CCObject* sender);
        void onPreview(cocos2d::CCObject* sender);
        void onGenerate(cocos2d::CCObject* sender);
        void onRegenerate(cocos2d::CCObject* sender);
        void onOnlyBackground(cocos2d::CCObject* sender);
        void onDecoStyle(cocos2d::CCObject* sender);
        void onUndo(cocos2d::CCObject* sender);
        void onRemove(cocos2d::CCObject* sender);
        void onSavePreset(cocos2d::CCObject* sender);
        void onMusic(cocos2d::CCObject* sender);
        void onBuild(cocos2d::CCObject* sender);
        void openBuild();
        void openPlatformer();
        void onBackups(cocos2d::CCObject* sender);

        LevelEditorLayer* m_editor = nullptr;
        cocos2d::CCNode* m_picture = nullptr;
        std::vector<std::pair<geode::SliderNode*, float GenerationConfig::*>> m_sliders;
        Toggler* m_symmetry = nullptr;
        Toggler* m_levelColors = nullptr;
        Toggler* m_noHitbox = nullptr;
        Toggler* m_spikes = nullptr;
        geode::TextInput* m_layer = nullptr;
        geode::TextInput* m_backLayer = nullptr;
        geode::TextInput* m_seed = nullptr;
        cocos2d::CCLabelBMFont* m_styleName = nullptr;
        cocos2d::CCLabelBMFont* m_styleInfo = nullptr;
        cocos2d::CCLabelBMFont* m_status = nullptr;
        cocos2d::CCMenu* m_actions = nullptr;
        cocos2d::CCMenu* m_styleMenu = nullptr;
        cocos2d::CCMenu* m_swatches = nullptr;
        geode::ProgressBar* m_progress = nullptr;
        bool m_busy = false;
        std::optional<GenerationConfig> m_look;  // theme of the platformer level that was just built
        std::string m_song;  // chosen for the level that was just built
    };

    /// Apply / Back bar shown in the editor while a preview is visible
    class PreviewBar : public cocos2d::CCMenu {
    public:
        static void show(LevelEditorLayer* layer, size_t count);
        static void hide();
    private:
        bool init(LevelEditorLayer* layer, size_t count);
        void onApply(cocos2d::CCObject* sender);
        void onBack(cocos2d::CCObject* sender);
        void onClose(cocos2d::CCObject* sender);
        LevelEditorLayer* m_editor = nullptr;
    };
}
