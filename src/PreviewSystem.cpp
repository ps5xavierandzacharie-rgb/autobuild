#include "PreviewSystem.hpp"
#include "Textures.hpp"
#include "EditorIntegration.hpp"

using namespace geode::prelude;

namespace yfad {
    static constexpr int kPreviewTag = 0x59464144;

    static CCNode* previewNode() {
        auto layer = LevelEditorLayer::get();
        return layer && layer->m_objectLayer ? layer->m_objectLayer->getChildByTag(kPreviewTag) : nullptr;
    }

    bool PreviewSystem::isActive() { return previewNode() != nullptr; }

    void PreviewSystem::clear() {
        while (auto node = previewNode()) node->removeFromParent();
    }

    /// The game gives every ZLayer a range of 300 in the object layer, starting with B5 at -1500
    /// and T1 at 100. Preview sprites go on top of their own layer.
    static int orderOf(int8_t zLayer) {
        return zLayer < ZT1 ? (zLayer - ZB1) / 2 * 300 - 4 : 399 + (zLayer - ZT1) / 2 * 300;
    }

    namespace {
        /// The sprite frames an object consists of
        struct Look {
            CCSpriteFrame* main = nullptr;
            CCSpriteFrame* detail = nullptr;
            CCSize size;
        };

        Look lookOf(int id) {
            Look look;
            auto cache = CCSpriteFrameCache::get();
            std::string frame = ObjectToolbox::sharedState()->intKeyToFrame(id);
            // Glow orbs have an empty main sprite; their image is a child of the object.
            if (id >= 1886 && id <= 1888) {
                if (auto object = GameObject::createWithKey(id)) {
                    for (auto child : CCArrayExt<CCNode*>(object->getChildren())) {
                        if (auto sprite = typeinfo_cast<CCSprite*>(child)) look.main = sprite->displayFrame();
                    }
                }
                return look;
            }
            look.main = cache->spriteFrameByName(frame.c_str());
            if (auto pos = frame.rfind("_001.png"); pos != std::string::npos) {
                auto color = frame.substr(0, pos) + "_color_001.png";
                auto frames = cache->m_pSpriteFrames;
                if (frames->objectForKey(color)) look.detail = cache->spriteFrameByName(color.c_str());
            }
            return look;
        }
    }

    size_t PreviewSystem::show(LevelEditorLayer* layer, GenerationConfig const& config) {
        clear();
        auto result = DecorationGenerator::generate(editor::readLevel(layer, config.noHitbox), config);
        if (result.objects.empty()) return 0;

        std::map<int8_t, CCNode*> layers;
        auto layerNode = [&](int8_t z) {
            auto& node = layers[z];
            if (!node) {
                node = CCNode::create();
                node->setTag(kPreviewTag);
                node->setID("preview"_spr);
                layer->m_objectLayer->addChild(node, orderOf(z));
            }
            return node;
        };

        std::map<std::tuple<int, bool, CCTexture2D*>, CCSpriteBatchNode*> batches;
        std::unordered_map<int, Look> looks;

        auto add = [&](Placement const& o, CCSpriteFrame* frame, Role role, int order) {
            if (!frame || frame->isUsingFallback() || !frame->getTexture()) return;
            auto look = roleLook(o.style < 0 ? config.palette : builtinStyles()[o.style].palette, role);
            bool blending = look.blending;
            auto& batch = batches[{o.zLayer, blending, frame->getTexture()}];
            if (!batch) {
                batch = CCSpriteBatchNode::createWithTexture(frame->getTexture(), 64);
                if (blending) batch->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
                // The game draws blending objects first within a layer.
                layerNode(o.zLayer)->addChild(batch, blending ? 0 : 1);
            }
            auto sprite = CCSprite::createWithSpriteFrame(frame);
            sprite->setColor({look.color.r, look.color.g, look.color.b});
            sprite->setOpacity(static_cast<GLubyte>(look.opacity * 255));
            sprite->setPosition({o.x, o.y + editor::kGroundY});
            sprite->setRotation(o.rot);
            sprite->setScaleX(o.flipX ? -o.sx : o.sx);
            sprite->setScaleY(o.flipY ? -o.sy : o.sy);
            batch->addChild(sprite, order);
        };
        for (auto const& o : result.objects) {
            auto it = looks.find(o.id);
            if (it == looks.end()) it = looks.emplace(o.id, lookOf(o.id)).first;
            add(o, it->second.main, o.base, o.zOrder * 2);
            if (o.detail != Role::None) add(o, it->second.detail, o.detail, o.zOrder * 2 + 1);
        }

        return result.objects.size();
    }
}
