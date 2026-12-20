#pragma once
#include <Geode/Geode.hpp>
#include "StylePresets.hpp"

// Deco Blocks mark a place for decoration. In the level they are normal objects without hitbox that are
// hidden while playing, so the level also works without the mod. Two groups tell it apart.
namespace yfad::decoblock {
    constexpr int kGroup = 9957;
    /// One more group for each style. 9952-9954 belonged to styles that are gone.
    constexpr int groupOfStyle(int style) { return style < kNewStyles ? 9940 + style : style < kMoreStyles ? 9930 + style - kNewStyles : style < kRequestedStyles ? 9920 + style - kMoreStyles : 9910 + style - kRequestedStyles; }
    struct Kind { int id; char const* image; char const* name; float w, h; };
    constexpr std::array<Kind, 6> kKinds {{
        {211, "deco-block.png"_spr, "Deco Block", 30, 30},
        {40, "deco-half.png"_spr, "Deco Half Block", 30, 13.5f},
        {693, "deco-slope.png"_spr, "Deco Slope", 30, 30},
        {694, "deco-slope-wide.png"_spr, "Deco Slope", 60, 30},
        {191, "deco-spike.png"_spr, "Deco Spike", 30, 30},
        {198, "deco-spike-half.png"_spr, "Deco Half Spike", 30, 13.5f},
    }};
    constexpr bool isSpike(int id) { return id == 191 || id == 198; }
    Kind const* kindOf(int id);  // nothing when no Deco Block is made of this object

    bool is(GameObject* object);
    /// Turns a new object into a Deco Block.
    void mark(LevelEditorLayer* layer, GameObject* object);
    size_t count(LevelEditorLayer* layer);

    /// The style of one Deco Block: an index of the built-in styles, or -1 for the one of the menu.
    int styleOf(GameObject* object);
    void setStyle(LevelEditorLayer* layer, GameObject* object, int style);
    /// Style of the next Deco Blocks that are placed
    int& nextStyle();

    /// Draws the logo on every Deco Block in the editor.
    class Overlay : public cocos2d::CCNode {
    public:
        static void attach(LevelEditorLayer* layer);
        void update(float dt) override;

    private:
        void scan();
        struct Item { geode::Ref<GameObject> object; cocos2d::CCSprite* sprite; Kind const* kind; cocos2d::CCLabelBMFont* label; };
        LevelEditorLayer* m_layer = nullptr;
        std::vector<Item> m_items;
        unsigned m_count = 0;
        float m_wait = 0;
        bool m_decorated = false;
    };
}
