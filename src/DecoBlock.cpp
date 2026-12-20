#include "DecoBlock.hpp"
#include "Textures.hpp"
#include "EditorIntegration.hpp"

using namespace geode::prelude;

namespace yfad::decoblock {
    Kind const* kindOf(int id) {
        for (auto const& kind : kKinds) if (kind.id == id) return &kind;
        return nullptr;
    }

    bool is(GameObject* object) {
        if (!kindOf(object->m_objectID) || !object->m_groups) return false;
        int found = 0;
        for (int i = 0; i < object->m_groupCount; ++i) {
            int g = (*object->m_groups)[i];
            found += g == kGroup || g == kGroup + 1;
        }
        return found == 2;
    }

    void mark(LevelEditorLayer* layer, GameObject* object) {
        for (int g : {kGroup, kGroup + 1}) if (object->addToGroup(g) == 1) layer->addToGroup(object, g, false);
        object->m_isHide = true;
        object->m_isNoTouch = true;
        setStyle(layer, object, nextStyle());
    }

    int styleOf(GameObject* object) {
        for (int i = 0; object->m_groups && i < object->m_groupCount; ++i) {
            for (int style = 0; style < kBuiltinStyles; ++style) if ((*object->m_groups)[i] == groupOfStyle(style)) return style;
        }
        return -1;
    }

    void setStyle(LevelEditorLayer* layer, GameObject* object, int style) {
        for (int old = styleOf(object); old >= 0; old = styleOf(object)) {
            object->removeFromGroup(groupOfStyle(old));
            layer->removeFromGroup(object, groupOfStyle(old));
        }
        if (style >= 0 && object->addToGroup(groupOfStyle(style)) == 1) layer->addToGroup(object, groupOfStyle(style), false);
    }

    int& nextStyle() {
        static int style = -1;
        return style;
    }

    size_t count(LevelEditorLayer* layer) {
        size_t n = 0;
        for (auto object : CCArrayExt<GameObject*>(layer->m_objects)) n += is(object);
        return n;
    }

    void Overlay::attach(LevelEditorLayer* layer) {
        auto node = new Overlay;
        node->init();
        node->autorelease();
        node->m_layer = layer;
        node->setID("deco-blocks"_spr);
        layer->m_objectLayer->addChild(node, 9000);
        node->scheduleUpdate();
    }

    void Overlay::scan() {
        this->removeAllChildren();
        m_items.clear();
        m_decorated = false;
        for (auto object : CCArrayExt<GameObject*>(m_layer->m_objects)) {
            if (!is(object)) {
                m_decorated = m_decorated || editor::isGenerated(object);
                continue;
            }
            auto kind = kindOf(object->m_objectID);
            auto sprite = textures::file(kind->image);
            this->addChild(sprite);
            // The name of its own style, in its own colour
            CCLabelBMFont* label = nullptr;
            if (int style = styleOf(object); style >= 0) {
                auto const& def = builtinStyles()[style];
                label = CCLabelBMFont::create(def.name.substr(0, def.name.find("-inspired")).c_str(), "bigFont.fnt");
                label->limitLabelWidth(27, 0.3f, 0.05f);
                auto c = def.palette.roles[static_cast<size_t>(Role::Accent)];
                label->setColor({c.r, c.g, c.b});
                this->addChild(label, 1);
            }
            m_items.push_back({object, sprite, kind, label});
        }
    }

    void Overlay::update(float dt) {
        bool playing = editor::isPlaytesting(m_layer);
        this->setVisible(!playing);
        if (playing) return;
        m_wait -= dt;
        // Pasting, undo and group changes are noticed by the regular check.
        if (m_count != m_layer->m_objects->count() || m_wait <= 0) {
            m_count = m_layer->m_objects->count();
            m_wait = 0.5f;
            this->scan();
        }
        for (auto& [object, sprite, kind, label] : m_items) {
            // A small mark is enough once the decoration is there.
            float part = m_decorated ? 0.36f : 1.f;
            sprite->setScaleX(part * kind->w / sprite->getContentSize().width * (object->isFlipX() ? -1 : 1) * std::abs(object->getScaleX()));
            sprite->setScaleY(part * kind->h / sprite->getContentSize().height * (object->isFlipY() ? -1 : 1) * std::abs(object->getScaleY()));
            sprite->setPosition(object->getPosition());
            if (label) label->setPosition(object->getPosition() - CCPoint {0, kind->h * 0.32f});
            if (label) label->setVisible(!m_decorated);
            sprite->setRotation(object->getRotation());
            sprite->setOpacity(m_decorated ? 170 : 255);
            sprite->setColor(object->m_isSelected ? ccColor3B {90, 255, 90} : ccColor3B {255, 255, 255});
        }
    }
}
