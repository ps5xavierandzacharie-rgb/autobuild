#include "EditorIntegration.hpp"
#include "BackupManager.hpp"
#include "Boss.hpp"
#include "Canvas.hpp"
#include "DecoBlock.hpp"
#include "Effects.hpp"
#include "PreviewSystem.hpp"
#include <Geode/utils/base64.hpp>

using namespace geode::prelude;

namespace yfad {
namespace {
    // Generated objects are members of two neighbouring groups from this list. Nothing else is
    // stored, so they are still recognised after renaming, copying or re-downloading the level.
    constexpr int kMarkerFirst = 9961, kMarkerPairs = 18;
    // The same for the objects of the level builder
    constexpr int kBuiltGroup = 9959;
    // What a boss fight only shows
    constexpr int kBossGroup = 9958;
    constexpr int kMaxEditorObjects = 80000;

    /// What one generation changed. Only valid inside the editor session it was made in.
    struct Session {
        std::vector<Ref<UndoObject>> actions;
        std::vector<int> channels;
        /// Everything the player can set for a channel. Not m_color: the game only fills that in when a trigger runs.
        struct Channel {
            ccColor3B color {};
            float opacity = 1;
            bool blending = false;
            int player = -1, copy = 0;
            bool copyOpacity = false;
            ccHSVValue hsv {};
        };
        struct SavedColor { int id; Channel before; };
        std::vector<SavedColor> levelColors;               // before the last generation
        struct Recolor { Channel original; ccColor3B ours; };
        std::map<int, Recolor> recolored;                  // before the first one, for Remove
        bool hasGeneration = false;
    };
    Session s_session;
    GenerationJob* s_job = nullptr;

    bool inGroup(GameObject* object, int id) {
        if (!object->m_groups) return false;
        for (int i = 0; i < object->m_groupCount; ++i) if ((*object->m_groups)[i] == id) return true;
        return false;
    }

    int markerOf(GameObject* object) {
        if (object->m_groupCount < 2 || !object->m_isNoTouch) return 0;
        for (int i = 0; i < kMarkerPairs; ++i) {
            int g = kMarkerFirst + i * 2;
            if (inGroup(object, g) && inGroup(object, g + 1)) return g;
        }
        return 0;
    }

    /// Groups and colour channels the level itself uses.
    struct Usage {
        std::unordered_set<int> triggerGroups, objectGroups, channels;

        explicit Usage(LevelEditorLayer* layer) {
            for (auto object : CCArrayExt<GameObject*>(layer->m_objects)) {
                if (editor::isGenerated(object)) continue;
                for (int i = 0; object->m_groups && i < object->m_groupCount; ++i) objectGroups.insert((*object->m_groups)[i]);
                if (object->m_baseColor) channels.insert(object->m_baseColor->m_colorID);
                if (object->m_detailColor) channels.insert(object->m_detailColor->m_colorID);
                if (!object->m_isTrigger) continue;
                channels.insert(object->m_targetColor);
                if (auto trigger = typeinfo_cast<EffectGameObject*>(object)) {
                    for (int g : {trigger->m_targetGroupID, trigger->m_centerGroupID, trigger->m_targetModCenterID, trigger->m_rotationTargetID}) {
                        if (g > 0) triggerGroups.insert(g);
                    }
                    channels.insert(trigger->m_targetGroupID);  // pulse triggers store a channel here
                    channels.insert(trigger->m_copyColorID);
                }
            }
        }
    };

    ObjKind classify(GameObject* object) {
        if (object->m_isTrigger) return ObjKind::Trigger;
        if (object->isSpeedObject()) return ObjKind::Interactive;
        switch (object->m_objectType) {
            case GameObjectType::Solid:
                return object->m_isNoTouch ? ObjKind::Decoration : ObjKind::Solid;
            case GameObjectType::Slope:
                return object->m_isNoTouch ? ObjKind::Decoration : ObjKind::Slope;
            case GameObjectType::Breakable:
                return ObjKind::Solid;
            case GameObjectType::Hazard:
            case GameObjectType::AnimatedHazard:
                return object->m_isNoTouch ? ObjKind::Decoration : ObjKind::Hazard;
            case GameObjectType::Decoration:
                return ObjKind::Decoration;
            case GameObjectType::Modifier:
            case GameObjectType::CollisionObject:
            case GameObjectType::Special:
            case GameObjectType::EnterEffectObject:
                return ObjKind::Other;
            default:
                return ObjKind::Interactive;
        }
    }

    /// Blocks that look solid but cannot be touched
    bool isLooseBlock(GameObject* object) {
        static std::unordered_set<int> const squares {
#include "BlockIds.inc"
        };
        // Switching the hitbox off turns a block into decoration; the game remembers what it was.
        auto was = object->m_savedObjectType;
        for (auto type : {GameObjectType::Solid, GameObjectType::Slope}) if (object->m_objectType == type || was == type) return true;
        return object->m_objectID == 693 || object->m_objectID == 694 || squares.contains(object->m_objectID);
    }

    bool startsSection(GameObject* object) {
        switch (object->m_objectType) {
            case GameObjectType::ShipPortal: case GameObjectType::CubePortal: case GameObjectType::BallPortal:
            case GameObjectType::UfoPortal: case GameObjectType::WavePortal: case GameObjectType::RobotPortal:
            case GameObjectType::SpiderPortal: case GameObjectType::SwingPortal:
                return true;
            default:
                return object->isSpeedObject();
        }
    }

    ColorAction* channelAction(LevelEditorLayer* layer, int id) {
        return layer->m_levelSettings->m_effectManager->getColorAction(id);
    }

    void setChannel(LevelEditorLayer* layer, int id, ccColor3B color, float opacity, bool blending) {
        auto action = channelAction(layer, id);
        if (!action) return;
        action->m_color = action->m_fromColor = action->m_toColor = color;
        action->m_currentOpacity = action->m_fromOpacity = action->m_toOpacity = opacity;
        action->m_blending = blending;
        action->m_playerColor = -1;
        action->m_copyID = 0;
        action->m_duration = 0;
    }

    Session::Channel readChannel(ColorAction* a) {
        return {a->m_fromColor, a->m_fromOpacity, a->m_blending, a->m_playerColor, a->m_copyID, a->m_copyOpacity, a->m_copyHSV};
    }

    void restoreChannel(LevelEditorLayer* layer, int id, Session::Channel const& c) {
        setChannel(layer, id, c.color, c.opacity, c.blending);
        auto action = channelAction(layer, id);
        if (!action) return;
        action->m_playerColor = c.player;
        action->m_copyID = c.copy;
        action->m_copyOpacity = c.copyOpacity;
        action->m_copyHSV = c.hsv;
    }

    ccColor3B toCC(RGB c) { return {c.r, c.g, c.b}; }

    void pushUndo(LevelEditorLayer* layer, CCArray* objects, UndoCommand command) {
        auto undo = UndoObject::createWithArray(objects, command);
        layer->addToUndoList(undo, false);
        s_session.actions.push_back(undo);
    }

    size_t removeObjects(LevelEditorLayer* layer, std::vector<GameObject*> const& objects) {
        if (objects.empty()) return 0;
        layer->m_editorUI->deselectAll();
        auto array = CCArray::createWithCapacity(objects.size());
        // A teleport portal takes the second portal, which the game made for it, with it. Removing that one again crashes the game.
        std::unordered_set<GameObject*> linked;
        for (auto object : objects) {
            if (auto portal = typeinfo_cast<TeleportPortalObject*>(object); portal && portal->m_orangePortal) linked.insert(portal->m_orangePortal);
        }
        for (auto object : objects) if (!linked.contains(object)) array->addObject(object);
        // The game stores the undo step before it deletes, so the objects stay alive.
        pushUndo(layer, array, UndoCommand::DeleteMulti);
        for (auto object : CCArrayExt<GameObject*>(array)) layer->removeObject(object, true);
        return array->count();
    }
}

    // -------------------------------------------------------------------- editor
    bool editor::isGenerated(GameObject* object) {
        return markerOf(object) && DecorationDatabase::get().contains(object->m_objectID);
    }

    std::vector<GameObject*> editor::findGenerated(LevelEditorLayer* layer) {
        std::vector<GameObject*> out;
        for (auto object : CCArrayExt<GameObject*>(layer->m_objects)) if (isGenerated(object)) out.push_back(object);
        return out;
    }

    std::vector<ObjInfo> editor::readLevel(LevelEditorLayer* layer, bool noHitbox) {
        Usage usage(layer);
        std::vector<ObjInfo> out;
        out.reserve(layer->m_objects->count());
        for (auto object : CCArrayExt<GameObject*>(layer->m_objects)) {
            if (isGenerated(object)) continue;
            if (inGroup(object, kBossGroup) && inGroup(object, kBuiltGroup)) continue;  // not a background of the creator
            ObjInfo o;
            o.id = object->m_objectID;
            o.kind = classify(object);
            o.rot = object->getRotation();
            o.flipX = object->isFlipX();
            o.flipY = object->isFlipY();
            o.hidden = object->m_isHide;
            o.modePortal = startsSection(object);
            o.deco = decoblock::is(object);
            if (o.deco) {
                o.hidden = false;  // only hidden while playing
                o.decoStyle = decoblock::styleOf(object);
            }
            bool loose = o.deco || (noHitbox && o.kind == ObjKind::Decoration && isLooseBlock(object));
            auto size = object->getContentSize();
            o.rawW = size.width * std::abs(object->getScaleX());
            o.rawH = size.height * std::abs(object->getScaleY());

            if (o.kind == ObjKind::Decoration) {
                float rad = CC_DEGREES_TO_RADIANS(o.rot), cs = std::abs(std::cos(rad)), sn = std::abs(std::sin(rad));
                auto pos = object->getPosition();
                o.x = pos.x;
                o.y = pos.y - kGroundY;
                o.w = o.rawW * cs + o.rawH * sn;
                o.h = o.rawW * sn + o.rawH * cs;
                auto z = object->m_zLayer == ZLayer::Default ? object->m_defaultZLayer : object->m_zLayer;
                o.foreground = static_cast<int>(z) >= static_cast<int>(ZLayer::T1);
            } else {
                auto rect = object->getObjectRect();  // the real hitbox
                o.x = rect.getMidX();
                o.y = rect.getMidY() - kGroundY;
                o.w = rect.size.width;
                o.h = rect.size.height;
            }

            o.px = object->getPositionX();
            o.py = object->getPositionY() - kGroundY;
            if (o.deco && decoblock::isSpike(o.id)) {
                o.kind = ObjKind::Hazard;
            } else if (loose) {
                bool slope = object->m_objectID == 693 || object->m_objectID == 694 || object->m_objectType == GameObjectType::Slope || object->m_savedObjectType == GameObjectType::Slope;
                o.kind = slope ? ObjKind::Slope : ObjKind::Solid;
            }
            o.dynamic = object->m_objectType == GameObjectType::Breakable;
            for (int i = 0; object->m_groups && i < object->m_groupCount && !o.dynamic; ++i) {
                o.dynamic = usage.triggerGroups.contains((*object->m_groups)[i]);
            }
            if (o.dynamic && object->m_objectType != GameObjectType::Breakable) {
                for (int i = 0; i < object->m_groupCount; ++i) if (int const g = (*object->m_groups)[i]; usage.triggerGroups.contains(g)) o.moves.push_back(g);
                std::sort(o.moves.begin(), o.moves.end());
                if (o.moves.size() > 6) o.moves.clear();
            }
            out.push_back(o);
        }
        return out;
    }

    editor::RemoveResult editor::removeGenerated(LevelEditorLayer* layer) {
        GenerationJob::stop();  // it still holds on to what it placed
        // Once removed by hand there is no single generation left to undo.
        s_session.actions.clear();
        s_session.hasGeneration = false;
        auto removed = removeObjects(layer, findGenerated(layer));
        s_session.actions.clear();
        s_session.levelColors.clear();
        for (auto const& [id, c] : s_session.recolored) {
            auto action = channelAction(layer, id);
            // Only put the colour back when nobody picked another one in the meantime.
            if (action && action->m_fromColor == c.ours) restoreChannel(layer, id, c.original);
        }
        if (!s_session.recolored.empty()) layer->updateLevelColors();
        s_session.recolored.clear();
        layer->m_editorUI->updateButtons();
        return {removed};
    }

    Result<> editor::undoGeneration(LevelEditorLayer* layer) {
        if (!s_session.hasGeneration || s_session.actions.empty()) {
            return Err("There is no generation from this editor session to undo.");
        }
        auto top = layer->m_undoObjects->count() ? layer->m_undoObjects->lastObject() : nullptr;
        if (top != s_session.actions.back().data()) {
            return Err("The level changed after the generation. Use Remove instead, or undo your own changes first.");
        }
        layer->m_editorUI->deselectAll();
        for (size_t i = 0; i < s_session.actions.size(); ++i) layer->undoLastAction();
        for (auto const& saved : s_session.levelColors) {
            restoreChannel(layer, saved.id, saved.before);
            auto it = s_session.recolored.find(saved.id);
            if (it == s_session.recolored.end()) continue;
            if (it->second.original.color == saved.before.color) s_session.recolored.erase(it);
            else it->second.ours = saved.before.color;
        }
        if (!s_session.levelColors.empty()) layer->updateLevelColors();
        s_session.levelColors.clear();
        s_session.actions.clear();
        s_session.hasGeneration = false;
        layer->m_editorUI->updateButtons();
        return Ok();
    }

    // -------------------------------------------------------------------- level builder
    static bool isBuilt(GameObject* object) {
        return object->m_groupCount >= 2 && inGroup(object, kBuiltGroup) && inGroup(object, kBuiltGroup + 1) && !editor::isGenerated(object);
    }

    std::vector<GameObject*> editor::findBuilt(LevelEditorLayer* layer) {
        std::vector<GameObject*> out;
        for (auto object : CCArrayExt<GameObject*>(layer->m_objects)) if (isBuilt(object)) out.push_back(object);
        return out;
    }

    Result<size_t> editor::removeBuilt(LevelEditorLayer* layer) {
        if (isPlaytesting(layer)) return Err("Stop the playtest first.");
        if (auto backup = BackupManager::create(layer); backup.isErr()) {
            return Err("The backup failed, so nothing was changed: " + backup.unwrapErr());
        }
        GenerationJob::stop();
        PreviewSystem::clear();
        removeGenerated(layer);
        auto removed = removeObjects(layer, findBuilt(layer));
        s_session.actions.clear();
        layer->m_editorUI->updateButtons();
        return Ok(removed);
    }

    Result<BuildResult> editor::buildLevel(LevelEditorLayer* layer, BuildConfig config) {
        auto ready = checkLevel(layer, std::move(config));
        if (ready.isErr()) return Err(ready.unwrapErr());
        return placeLevel(layer, ready.unwrap(), LevelBuilder::build(ready.unwrap()));
    }

    Result<BuildConfig> editor::checkLevel(LevelEditorLayer* layer, BuildConfig config, bool platformer) {
        if (GenerationJob::isBusy()) return Err("A generation is already running.");
        if (isPlaytesting(layer)) return Err("Stop the playtest first.");
        auto settings = layer->m_levelSettings;
        // A platformer level that was built here may be replaced by a normal one.
        if (!platformer && settings->m_platformerMode && findBuilt(layer).empty()) return Err("This is a platformer level. Use the Platformer tab, or switch platformer mode off.");
        if (!platformer && (settings->m_startDual || settings->m_isFlipped || settings->m_mirrorMode || settings->m_twoPlayerMode)) {
            return Err("Switch off dual, flipped, mirror and two player mode at the start of the level first.");
        }
        if (!platformer && config.everything) {
            // The level starts the way its settings say. The order of the game is the same as that of Mode.
            if (std::none_of(config.modes.begin(), config.modes.end(), [](bool on) { return on; })) return Err("Switch on at least one form, like the cube or the ship.");
            config.startMode = settings->m_startMode >= 0 && settings->m_startMode < kModeCount ? static_cast<Mode>(settings->m_startMode) : Mode::Cube;
            for (int i = 0; i < kModeCount && !config.modes[static_cast<size_t>(config.startMode)]; ++i) {
                if (config.modes[i]) config.startMode = static_cast<Mode>(i);
            }
            switch (settings->m_startSpeed) {
                case Speed::Fast: config.startSpeed = 1; break;
                case Speed::Faster: config.startSpeed = 2; break;
                case Speed::Fastest: config.startSpeed = 3; break;
                case Speed::Slow: config.startSpeed = 4; break;
                default: config.startSpeed = 0;
            }
            config.startMini = settings->m_startMini && config.startMode != Mode::Wave;
        } else if (!platformer && (settings->m_startMode != 0 || settings->m_startSpeed != Speed::Normal || settings->m_startMini)) {
            return Err("Set the start of the level to a normal cube at normal speed first.");
        }
        for (auto object : CCArrayExt<GameObject*>(layer->m_objects)) {
            if (isBuilt(object) || isGenerated(object)) continue;
            auto kind = classify(object);
            if (kind == ObjKind::Solid || kind == ObjKind::Slope || kind == ObjKind::Hazard || kind == ObjKind::Interactive) {
                return Err("This level already has your own blocks in it. Use a new, empty level.");
            }
            if (inGroup(object, kBuiltGroup) || inGroup(object, kBuiltGroup + 1)) {
                return Err("Groups 9959 and 9960 are in use by this level.");
            }
        }
        Usage usage(layer);
        if (usage.triggerGroups.contains(kBuiltGroup) || usage.triggerGroups.contains(kBuiltGroup + 1)) {
            return Err("Groups 9959 and 9960 are in use by this level.");
        }

        return Ok(std::move(config));
    }

    /// Fills in what a trigger does. The fields are those of the game, so it also saves them itself.
    static void setUp(GameObject* object, EffectTrigger const& t) {
        auto trigger = typeinfo_cast<EffectGameObject*>(object);
        if (!trigger) return;
        auto shader = typeinfo_cast<ShaderGameObject*>(object);
        trigger->m_duration = t.in;
        switch (t.id) {
            case trigger::Move: {
                constexpr std::array easings {EasingType::None, EasingType::EaseInOut, EasingType::EaseIn, EasingType::EaseOut};
                trigger->m_targetGroupID = t.group;
                trigger->m_moveOffset = ccp(t.dx, t.dy);
                trigger->m_lockToCameraX = t.follow;
                trigger->m_moveModX = trigger->m_moveModY = 1;
                trigger->m_easingType = easings[t.ease];
                trigger->m_easingRate = 2;
                break;
            }
            case trigger::Alpha:
                trigger->m_targetGroupID = t.group;
                trigger->m_opacity = t.value;
                break;
            case trigger::Pulse:
                // Changes the colour that is there already, so it goes with every style.
                trigger->m_targetGroupID = t.channel;
                trigger->m_pulseTargetType = 0;
                trigger->m_pulseMode = 1;
                trigger->m_copyColorID = t.channel;
                trigger->m_fadeInDuration = t.in;
                trigger->m_holdDuration = t.hold;
                trigger->m_fadeOutDuration = t.out;
                if (t.role >= 0) {
                    trigger->m_pulseMode = 0;
                    trigger->m_triggerTargetColor = toCC(t.color);
                    break;
                }
                trigger->m_hsvValue.h = t.hold > 0.05f ? t.value : 0;
                // A bright color cannot get brighter, so it also gets paler.
                trigger->m_hsvValue.s = t.hold > 0.05f ? 1 : 1.8f - t.value * 0.75f;
                trigger->m_hsvValue.v = t.hold > 0.05f ? 1 : t.value;
                break;
            case trigger::Zoom:
                trigger->m_zoomValue = t.value;
                trigger->m_easingType = EasingType::EaseInOut;
                trigger->m_easingRate = 2;
                break;
            case trigger::Rotate:
                trigger->m_rotationDegrees = t.value;
                trigger->m_easingType = EasingType::EaseInOut;
                trigger->m_easingRate = 2;
                break;
            case trigger::Shake:
                trigger->m_shakeStrength = t.value;
                trigger->m_shakeInterval = 0.02f;
                break;
            default:
                break;
        }
        if (shader) {
            // These stay the way they are until a second trigger puts them back to 0.
            shader->m_strength = t.value;
            if (t.id == trigger::Glitch || t.id == trigger::RadialBlur) {
                shader->m_speed = shader->m_waveWidth = shader->m_outer = shader->m_maxSize = t.value;
            }
        }
    }

    /// Groups and colours for a boss fight that the level itself does not use
    struct BossSlots {
        int firstGroup = 0;
        std::map<int, int> channels;         // Role to channel
        static inline std::set<int> s_mine;  // channels of earlier fights in this editor

        static std::optional<BossSlots> find(LevelEditorLayer* layer, BossPlan const& plan) {
            Usage const usage(layer);
            BossSlots out;
            int free = 0;
            for (int id = kBossGroup - 1; id > 0 && free < plan.groups; --id) {
                free = usage.objectGroups.contains(id) || usage.triggerGroups.contains(id) ? 0 : free + 1;
                out.firstGroup = id;
            }
            if (free < plan.groups) return std::nullopt;
            auto const& actions = layer->m_levelSettings->m_effectManager->m_colorActionVector;
            auto taken = [&](int id) { return usage.channels.contains(id) || (id < static_cast<int>(actions.size()) && actions[id] && !s_mine.contains(id)); };
            int id = 800;
            for (auto role : kBossRoles) {
                while (id > 0 && taken(id)) --id;
                if (id <= 0) return std::nullopt;
                out.channels[static_cast<int>(role)] = id--;
            }
            return out;
        }
    };

    // Every room has one of these, and is dark in the same colour behind it.
    constexpr std::array<ccColor3B, 6> kRoomColours {{{46, 190, 84}, {150, 80, 230}, {245, 140, 30}, {60, 170, 245}, {240, 90, 165}, {225, 70, 70}}};

    static Ref<CCArray> placeBoss(LevelEditorLayer* layer, BossPlan const& plan, BossSlots const& slots, int style, uint32_t seed) {
        for (auto role : kBossRoles) {
            auto const look = bossLook(style, seed, role);
            int const id = slots.channels.at(static_cast<int>(role));
            BossSlots::s_mine.insert(id);
            setChannel(layer, id, toCC(look.color), look.opacity, look.blending);
        }
        std::string data;
        for (auto const& part : plan.parts) {
            auto const& o = part.look;
            auto color = slots.channels.find(static_cast<int>(o.base));
            data += fmt::format("1,{},2,{:.2f},3,{:.2f},21,{},24,{},25,{},121,1,64,1,67,1,128,{:.4f},129,{:.4f},57,{}.{}.{}", o.id, o.x, o.y,
                color == slots.channels.end() ? 1011 : color->second, static_cast<int>(o.zLayer), o.zOrder, o.sx, o.sy, kBossGroup, kBuiltGroup, kBuiltGroup + 1);
            for (int g : part.groups) data += fmt::format(".{}", slots.firstGroup + g);
            if (std::abs(o.rot) > 0.01f) data += fmt::format(",6,{:.2f}", o.rot);
            data += std::string(o.flipX ? ",4,1" : "") + (o.flipY ? ",5,1" : "") + ";";
        }
        Ref<CCArray> made = layer->createObjectsFromString(data, true, true);
        if (!made) made = CCArray::create();
        auto triggers = plan.triggers;
        for (auto& t : triggers) {
            if (t.group >= 0) t.group += slots.firstGroup;
            if (t.role < 0) continue;
            if (t.channel) t.color = bossLook(style, seed, static_cast<Role>(t.role)).color;
            else t.channel = slots.channels.at(t.role);
        }
        if (auto placed = editor::placeTriggers(layer, triggers)) made->addObjectsFromArray(placed);
        layer->updateLevelColors();
        return made;
    }

    Ref<CCArray> editor::placeTriggers(LevelEditorLayer* layer, std::vector<EffectTrigger> const& list) {
        std::string data;
        for (auto const& t : list) data += fmt::format("1,{},2,{:.2f},3,{:.2f},57,{}.{};", t.id, t.x, t.y, kBuiltGroup, kBuiltGroup + 1);
        Ref<CCArray> created = layer->createObjectsFromString(data, true, true);
        if (created && created->count() == list.size()) {
            for (unsigned i = 0; i < created->count(); ++i) {
                auto object = static_cast<GameObject*>(created->objectAtIndex(i));
                if (object->m_objectID == list[i].id) setUp(object, list[i]);
            }
        }
        return created;
    }

    /// Dots along one way through the level: small ones where the button is up, big ones where it is held.
    static std::string routeOf(BuildResult const& level, BuildConfig const& config, size_t& count) {
        std::string data;
        auto dot = [&](double x, double y, float scale) {
            data += fmt::format("1,1764,2,{:.2f},3,{:.2f},57,{}.{},21,1011,24,9,25,50,32,{:.2f};", x, y, kBuiltGroup, kBuiltGroup + 1, scale);
            ++count;
        };
        Simulator const sim(level.objects);
        Simulator::State s;
        s.mode = config.startMode;
        s.speed = config.startSpeed;
        s.mini = config.startMini;
        s.y = halfOf(s.mode, s.mini);
        bool down = false;
        double lastX = -100, lastY = 0;
        for (size_t next = 0; s.x < level.endX && !s.dead;) {
            bool const was = down;
            while (next < level.solution.size() && level.solution[next].x <= s.x + 0.01f) down = level.solution[next++].down;
            bool const click = down && !was;
            if (click || std::hypot(s.x - lastX, s.y - lastY) >= (down ? 13 : 20)) {
                dot(lastX = s.x, lastY = s.y, click ? 1.7f : down ? 0.85f : 0.45f);
            }
            sim.step(s, down);
        }
        return data;
    }

    std::string editor::nameLevel(LevelEditorLayer* layer, uint64_t seed, int difficulty) {
        auto level = layer->m_level;
        std::string const old = level->m_levelName;
        if (!old.empty() && !old.starts_with("Unnamed")) return "";
        constexpr std::array easy {"Happy", "Sunny", "Little", "Bouncy", "Cosy", "Fluffy", "Lucky", "Gentle"};
        constexpr std::array middle {"Neon", "Electric", "Turbo", "Hidden", "Crystal", "Lunar", "Rapid", "Golden"};
        constexpr std::array hard {"Furious", "Broken", "Endless", "Savage", "Toxic", "Cursed", "Fatal", "Burning"};
        constexpr std::array things {"Jump", "Circuit", "Orbit", "Signal", "Temple", "Voyage", "Machine", "Garden", "Storm", "Tower", "Echo", "Planet", "Dream", "Rush", "Portal", "Maze"};
        auto const& words = difficulty < 3 ? easy : difficulty < 6 ? middle : hard;
        auto name = fmt::format("{} {}", words[seed % words.size()], things[seed / 64 % things.size()]);
        level->m_levelName = name;
        return name;
    }

    std::optional<platformer::Level>& editor::lastPlatformer() { static std::optional<platformer::Level> last; return last; }
    std::optional<BuildConfig>& editor::lastConfig() { static std::optional<BuildConfig> last; return last; }
    GJGameLevel*& editor::lastLevel() { static GJGameLevel* last = nullptr; return last; }
    std::optional<BuildResult>& editor::lastPlaced() { static std::optional<BuildResult> last; return last; }

    Result<BuildResult> editor::placeLevel(LevelEditorLayer* layer, BuildConfig const& config, BuildResult level, bool route) {
        if (isPlaytesting(layer)) return Err("Stop the playtest first.");
        auto settings = layer->m_levelSettings;
        if (!level.verified) return Err("No playable level came out of this. Please try again.");
        auto removed = removeBuilt(layer);  // also makes the backup
        if (removed.isErr()) return Err(removed.unwrapErr());

        std::optional<BossSlots> slots;
        if (level.boss) {
            slots = BossSlots::find(layer, *level.boss);
            if (!slots) return Err("There are not enough free groups and colors for a boss fight.");
        }
        std::map<int, BossPlan::Throw> throws;
        if (slots) for (auto const& t : level.boss->throws) throws[t.group + 1] = t;
        std::string data;
        for (auto const& o : level.objects) {
            float dx = 0, dy = 0;  // a block that is thrown starts at the boss
            std::string group;
            if (auto it = throws.find(o.group); it != throws.end()) {
                dx = it->second.dx, dy = it->second.dy;
                group = fmt::format(".{}", slots->firstGroup + o.group - 1);
            }
            data += fmt::format("1,{},2,{:.2f},3,{:.2f},57,{}.{}{}{};", o.id, o.x + dx, o.y + dy, kBuiltGroup, kBuiltGroup + 1, group, (o.flipX ? ",4,1" : std::string()) + (o.flipY ? ",5,1" : "")
                + (o.rot != 0 ? fmt::format(",6,{:.0f}", o.rot) : "") + (o.id == part::Teleport ? fmt::format(",54,{:.0f}", o.offset) : "")
                + (o.tall != 1 ? fmt::format(",128,1,129,{:.4f}", o.tall) : "") + (o.look ? ",121,1" : "") + (o.hidden ? ",135,1" : ""));
        }
        Ref<CCArray> created = layer->createObjectsFromString(data, true, true);
        if (!created || created->count() != level.objects.size()) {
            if (created) for (auto object : CCArrayExt<GameObject*>(created)) layer->removeObject(object, true);
            return Err("The game did not accept all objects, so the level was not built.");
        }
        if (auto const effects = planEffects(level, config); !effects.empty()) {
            if (auto triggers = placeTriggers(layer, effects)) created->addObjectsFromArray(triggers);
        }
        if (slots) created->addObjectsFromArray(placeBoss(layer, *level.boss, *slots, config.bossStyle, config.bossSeed));
        if (route) {
            size_t count = 0;
            auto const dots = routeOf(level, config, count);
            Ref<CCArray> made = count ? layer->createObjectsFromString(dots, true, true) : nullptr;
            if (made) created->addObjectsFromArray(made);
        }
        pushUndo(layer, created, UndoCommand::Paste);
        settings->m_platformerMode = false;
        if (config.everything) {
            // Only different when the form it started with was switched off
            settings->m_startMode = static_cast<int>(config.startMode);
            settings->m_startMini = config.startMini;
            constexpr std::array speeds {Speed::Normal, Speed::Fast, Speed::Faster, Speed::Fastest, Speed::Slow};
            settings->m_startSpeed = speeds[config.startSpeed];
            // The physics that the simulator knows. With these corrections of the game a way through can be a bit different.
            settings->m_fixGravityBug = settings->m_fixRobotJump = settings->m_fixRadiusCollision = settings->m_enable22Changes = settings->m_decreaseBoostSlide = settings->m_enableImpulseFix = false;
        }
        s_session.actions.clear();  // not a decoration
        layer->m_editorUI->updateButtons();
        log::info("Built a level: {:.0f} bpm, {:.1f} ms off the beat, difficulty {}, seed {}, {} objects, {:.0f} s, {} sections", config.beat.bpm(), level.offBeat * 1000, static_cast<int>(config.difficulty), config.seed,
            level.objects.size(), level.seconds, level.sections);
        lastPlaced() = level;
        lastConfig() = config;
        lastLevel() = layer->m_level;
        return Ok(std::move(level));
    }

    /// The fight with a ship: the boss, the crystals that start his attacks, and everything in them. Returns how many groups it takes.
    /// The first group is what kills around his body.
    template <class Put>
    static int shipFight(platformer::Level const& level, int style, uint32_t seed, int first, std::map<int, int> const& channels, Put&& put) {
        using platformer::Hazard, platformer::kFightX, platformer::kFightY;
        constexpr float scale = 0.8f;
        int groups = 1;
        auto fresh = [&] { return first + groups++; };
        auto in = [](int group) { return fmt::format(".{}", group); };
        int const body = fresh(), out = fresh(), middle = fresh(), eyes[2] {fresh(), fresh()}, hands[2] {fresh(), fresh()};
        auto channel = [&](Role role) { auto it = channels.find(static_cast<int>(role)); return it == channels.end() ? 1011 : it->second; };
        auto part = [&](Placement const& o, float x, float y, std::string const& to) {
            put(o.id, x + o.x, y + o.y, fmt::format(",21,{},24,{},25,{},121,1,64,1,67,1,128,{:.4f},129,{:.4f}", channel(o.base), static_cast<int>(o.zLayer), o.zOrder, o.sx, o.sy)
                + (std::abs(o.rot) > 0.01f ? fmt::format(",6,{:.2f}", o.rot) : "") + (o.flipX ? ",4,1" : "") + (o.flipY ? ",5,1" : ""), fmt::format(".{}{}", kBossGroup, to));
        };
        auto parts = [&](Canvas& g, float x, float y, std::string const& to) { g.splitLarge(); for (auto const& o : g.out) part(o, x, y, to); };
        // Triggers are out of the way, above the level. Those that start with the level are left of it.
        int triggers = 0, early = 0;
        auto fire = [&](int group, int id, std::string const& extra) { put(id, 620.f + triggers % 40 * 15, 420.f + triggers / 40 * 15, extra + ",62,1,87,1", in(group)), ++triggers; };
        auto toggle = [&](int group, int what, bool on) { fire(group, 1049, fmt::format(",51,{}", what) + (on ? ",56,1" : "")); };
        auto hide = [&](int what) { put(1049, -250.f - 30 * (early / 12), 30.f + early % 12 * 30, fmt::format(",51,{}", what), ""), ++early; };
        auto deadly = [&](float x, float y, float rot, std::string const& to) { put(part::Spike, x, y, fmt::format(",6,{:.1f},135,1", rot), to); };

        // The camera looks at the middle and stays there.
        put(1764, kFightX - 7, kFightY, ",135,1", in(middle));
        put(1914, -200, 400, fmt::format(",71,{},10,0,101,0", middle), "");

        for (auto o : bossBody(style, seed)) o.x *= scale, o.y *= scale, o.sx *= scale, o.sy *= scale, part(o, kFightX, kFightY, in(body));
        auto const eye = bossEye(style, seed);
        for (int i = 0; i < 2; ++i) put(1764, kFightX + (i ? 1 : -1) * eye.x * scale, kFightY + eye.y * scale, ",135,1", in(eyes[i]));
        // Two hands that do not hang on anything
        auto hand = [&](Canvas& g, float side, float size) {
            for (int i = 0; i < 3; ++i) g.disc({side * (i - 1) * 9.f * size, (12.f - 3 * std::abs(i - 1)) * size}, 14 * size, Role::Line, ZB2, 34, 0), g.disc({side * (i - 1) * 9.f * size, (12.f - 3 * std::abs(i - 1)) * size}, 9 * size, Role::Fill, ZB2, 36, 0);
            g.disc({0, 0}, 33 * size, Role::Line, ZB2, 34, 0), g.disc({0, 0}, 27 * size, Role::Fill, ZB2, 35, 0), g.disc({0, -1}, 12 * size, Role::Accent, ZB2, 37, 0);
        };
        Vec const rest[2] {{kFightX - 62, kFightY - 14}, {kFightX + 62, kFightY - 14}};
        Vec at[2] {rest[0], rest[1]};
        for (int i = 0; i < 2; ++i) {
            Canvas g;
            hand(g, i ? 1.f : -1.f, 0.85f);
            parts(g, rest[i].x, rest[i].y, in(hands[i]));
        }

        int const rounds = static_cast<int>(level.fight.size());
        std::vector<int> bar, crystal;
        for (int i = 0; i < rounds; ++i) bar.push_back(fresh()), crystal.push_back(fresh());
        {
            // What is left of him, on top of the screen
            Canvas g;
            g.rect(-122, -6, 122, 6, Role::Line, ZT1, 50, 0);
            parts(g, kFightX, 288, "");
            float const w = 240.f / rounds;
            for (int i = 0; i < rounds; ++i) {
                Canvas b;
                b.rect(-120 + i * w + 0.6f, -4, -120 + (i + 1) * w - 0.6f, 4, Role::Light, ZT1, 51, 0);
                parts(b, kFightX, 288, in(bar[i]));
            }
        }

        for (int i = 0; i < rounds; ++i) {
            auto const& a = level.fight[i];
            int const start = fresh(), shots = fresh();
            std::map<int, int> moments;
            auto when = [&](int time) {
                if (time <= 0) return start;
                auto [it, added] = moments.try_emplace(time, 0);
                if (added) it->second = fresh(), fire(start, 1268, fmt::format(",51,{},63,{:.4f}", it->second, time / 240.f));
                return it->second;
            };
            auto move = [&](int time, int what, float dx, float dy, int steps, int easing) { fire(when(time), trigger::Move, fmt::format(",51,{},28,{:.1f},29,{:.1f},10,{:.4f},30,{},85,2", what, dx, dy, steps / 240.f, easing)); };
            auto reach = [&](int time, int k, Vec to, int steps) {
                if (std::hypot(to.x - at[k].x, to.y - at[k].y) < 1) return;
                move(time, hands[k], to.x - at[k].x, to.y - at[k].y, steps, 1), at[k] = to;
            };

            // The crystal
            {
                Canvas g;
                g.orb({0, 0}, 60, Role::Glow, ZB1, 38, 0);
                for (auto [size, role, order] : {std::tuple {34.f, Role::Line, 39}, {28.f, Role::Light, 40}, {13.f, Role::Shine, 41}}) g.put(kBlock, {0, 0}, size / 42, size / 42, role, ZB1, order, 0).rot = 45;
                auto const mine = in(crystal[i]);
                parts(g, a.x, a.y, mine);
                auto touch = [&](int id, std::string const& extra) { put(id, a.x, a.y, extra + ",11,1", mine); };
                if (level.rooms[i + 1].checkpoint) put(2063, a.x, a.y, ",11,1,135,1", mine);
                touch(1268, fmt::format(",51,{}", start));
                if (i) hide(crystal[i]);
            }
            toggle(start, crystal[i], false), toggle(start, shots, true), hide(shots);
            fire(start, trigger::Pulse, fmt::format(",51,{},7,255,8,255,9,255,45,0,46,0.05,47,0.25,48,0", channel(Role::Accent)));

            for (auto const& h : a.hazards) {
                int const eyeOf = h.source == 1 || h.source == 2 ? h.source - 1 : -1, handOf = h.source >= 3 ? h.source - 3 : -1;
                float const turned = -h.angle * 180 / kPi;  // the game counts the other way around
                Vec const d {std::cos(h.angle), std::sin(h.angle)};
                if (h.type == Hazard::Beam) {
                    // First a thin line, then the laser itself
                    int const aim = fresh(), laser = fresh(), all = h.spin != 0 ? fresh() : 0;
                    auto along = [&](float from, float to, float width, Role role, int order, int group) {
                        Canvas g;
                        g.stroke({d.x * from, d.y * from}, {d.x * to, d.y * to}, width, role, ZT1, order, 0);
                        parts(g, h.x, h.y, in(group) + (all ? in(all) : ""));
                    };
                    along(0, h.size, 30, Role::Glow, 38, aim), along(0, h.size, 2, Role::Light, 39, aim);
                    along(0, h.size, 34, Role::Glow, 39, laser), along(0, h.size, 22, Role::Light, 41, laser), along(0, h.size, 10, Role::Shine, 43, laser);
                    Canvas g;
                    g.disc({0, 0}, 26, Role::Light, ZT1, 44, 0), g.disc({0, 0}, 15, Role::Shine, ZT1, 45, 0);
                    parts(g, h.x, h.y, in(laser) + (all ? in(all) : ""));
                    for (float r = 10; r < h.size; r += 20) deadly(h.x + d.x * r, h.y + d.y * r, turned, in(laser) + (all ? in(all) : ""));
                    hide(aim), hide(laser);
                    int const warned = std::max(0, h.from - h.warn);
                    toggle(when(warned), aim, true), toggle(when(h.from), aim, false), toggle(when(h.from), laser, true), toggle(when(h.to), laser, false);
                    if (all) fire(when(h.from), 1346, fmt::format(",51,{},71,{},68,{:.2f},10,{:.4f},30,0", all, eyes[std::max(0, eyeOf)], -h.spin * (h.to - h.from) / 240 * 180 / kPi, (h.to - h.from) / 240.f));
                    if (handOf >= 0) reach(warned, handOf, {h.x - d.x * 2, h.y - d.y * 2}, std::min(70, h.from - warned));
                    continue;
                }
                int const mine = fresh();
                float const time = (h.to - h.from) / 240.f;
                if (h.type == Hazard::Fist) {
                    // His own hand goes away for a moment; this one comes from the side.
                    int const aim = fresh();
                    Canvas g, w;
                    hand(g, handOf ? 1.f : -1.f, 1.5f);
                    parts(g, h.x, h.y, in(mine) + in(shots));
                    w.rect(kFightX - 285, h.y - 22, kFightX + 285, h.y + 22, Role::Glow, ZB1, 38, 0);
                    parts(w, 0, 0, in(aim));
                    hide(aim), toggle(when(std::max(0, h.from - h.warn)), aim, true), toggle(when(h.from + 30), aim, false);
                    for (int k = 0; k < 9; ++k) deadly(h.x + (k % 3 - 1) * 14.f, h.y + (k / 3 - 1) * 13.f, 0, in(mine) + in(shots));
                } else {
                    Canvas g;
                    g.stroke({-d.x * 16, -d.y * 16}, {d.x * 10, d.y * 10}, 15, Role::Line, ZB3, 90, 0);
                    g.stroke({-d.x * 14, -d.y * 14}, {d.x * 8, d.y * 8}, 11, Role::Light, ZB3, 91, 0);
                    g.put(kBlock, {d.x * 8, d.y * 8}, 0.29f, 0.29f, Role::Light, ZB3, 91, 0).rot = turned + 45;
                    g.stroke({-d.x * 8, -d.y * 8}, {d.x * 8, d.y * 8}, 4, Role::Shine, ZB3, 93, 0);
                    parts(g, h.x, h.y, in(mine) + in(shots));
                    for (float side : {-4.f, 4.f}) deadly(h.x + side, h.y, 0, in(mine) + in(shots));
                }
                move(h.from, mine, h.vx * time, h.vy * time, h.to - h.from, 0);
            }
            // He has lost: his hands come back, and the next crystal is there.
            int const end = when(a.length);
            for (int k = 0; k < 2; ++k) reach(a.length, k, rest[k], 90);
            toggle(end, shots, false);
            fire(end, trigger::Alpha, fmt::format(",51,{},10,0.3,35,0", bar[rounds - 1 - i]));
            fire(end, trigger::Shake, ",75,4,10,0.4,84,0.02");
            fire(end, trigger::Pulse, fmt::format(",51,{},7,255,8,255,9,255,45,0,46,0.1,47,0.4,48,0", channel(Role::Fill)));
            if (i + 1 < rounds) toggle(end, crystal[i + 1], true);
            else {
                toggle(end, first, false);
                for (int what : {body, hands[0], hands[1]}) fire(end, trigger::Move, fmt::format(",51,{},28,0,29,-240,10,1.2,30,2,85,2", what)), fire(end, trigger::Alpha, fmt::format(",51,{},10,1,35,0", what));
                toggle(when(a.length + 240), out, true);
            }
        }
        // The way out
        Canvas g;
        g.orb({0, 0}, 110, Role::Glow, ZB1, 38, 0), g.ring({0, 0}, 62, Role::Light, ZB1, 40, 0), g.disc({0, 0}, 40, Role::Light, ZB1, 40, 0), g.disc({0, 0}, 24, Role::Shine, ZB1, 41, 0);
        parts(g, kFightX, kFightY, in(out));
        put(3600, kFightX, kFightY, ",11,1", in(out));
        hide(out);
        return groups;
    }

    /// The screens of Rooms: one bright colour each, its name and number, and what takes the player and the camera there
    template <class Put>
    static void roomScreens(platformer::Level const& level, uint64_t seed, int movers, int first, std::map<int, int> const& channels, Put&& put) {
        using namespace platformer;
        auto in = [](int group) { return fmt::format(".{}", group); };
        auto parts = [&](Canvas& g, int channel, std::string const& to) {
            g.splitLarge();
            for (auto const& o : g.out) put(o.id, o.x, o.y, fmt::format(",21,{},24,{},25,{},121,1,64,1,67,1,128,{:.4f},129,{:.4f}", o.base == Role::Shine ? 1011 : channel, static_cast<int>(o.zLayer), o.zOrder, o.sx, o.sy)
                + (std::abs(o.rot) > 0.01f ? fmt::format(",6,{:.2f}", o.rot) : ""), fmt::format(".{}{}", kBossGroup, to));
        };
        struct Run { float x0, x1, y0, y1; int mover; };
        auto solid = [](Piece const& p) { return p.id == part::Block || p.id == part::Plank; };
        for (size_t i = 0; i < level.rooms.size(); ++i) {
            auto const& r = level.rooms[i];
            auto const colour = kRoomColours[(seed + i) % kRoomColours.size()];
            int const channel = channels.at(static_cast<int>(kBossRoles[(seed + i) % kRoomColours.size()]));
            int const start = movers + static_cast<int>(i) * 2, camera = start + 1;
            float const x0 = r.midX - kScreenWide * 15.f, x1 = r.midX + kScreenWide * 15.f, y0 = r.midY - kScreenHigh * 15.f, y1 = r.midY + kScreenHigh * 15.f;
            std::vector<Piece const*> here;
            for (auto const& p : level.pieces) if (solid(p) && std::abs(p.x - r.midX) < 400 && std::abs(p.y - r.midY) < 300) here.push_back(&p);
            // Blocks beside each other become one, and then those on top of each other
            std::sort(here.begin(), here.end(), [](auto a, auto b) { return std::tie(a->mover, a->y, a->x) < std::tie(b->mover, b->y, b->x); });
            std::vector<Run> runs;
            for (auto p : here) {
                float const half = hitbox(p->id).h / 2;
                if (!runs.empty() && runs.back().mover == p->mover && std::abs(runs.back().y0 - p->y + half) < 0.1f && std::abs(runs.back().y1 - p->y - half) < 0.1f && p->x - 15 <= runs.back().x1 + 0.1f) runs.back().x1 = std::max(runs.back().x1, p->x + 15);
                else runs.push_back({p->x - 15, p->x + 15, p->y - half, p->y + half, p->mover});
            }
            std::sort(runs.begin(), runs.end(), [](Run const& a, Run const& b) { return std::tie(a.mover, a.x0, a.x1, a.y0) < std::tie(b.mover, b.x0, b.x1, b.y0); });
            std::vector<Run> blocks;
            for (auto const& b : runs) {
                if (!blocks.empty() && blocks.back().mover == b.mover && std::abs(blocks.back().x0 - b.x0) < 0.1f && std::abs(blocks.back().x1 - b.x1) < 0.1f && std::abs(blocks.back().y1 - b.y0) < 0.1f) blocks.back().y1 = b.y1;
                else blocks.push_back(b);
            }
            std::map<int, Canvas> looks;
            for (auto const& b : blocks) looks[b.mover].rect(b.x0 - 0.3f, b.y0 - 0.3f, b.x1 + 0.3f, b.y1 + 0.3f, Role::Fill, ZB1, 20, 0);
            // A white edge where somebody can stand or bump into it
            for (auto const& b : runs) {
                auto covered = [&](float x, float y) { return std::any_of(runs.begin(), runs.end(), [&](Run const& o) { return o.mover == b.mover && x > o.x0 && x < o.x1 && y > o.y0 && y < o.y1; }); };
                for (bool top : {true, false}) {
                    float const y = top ? b.y1 : b.y0;
                    if (y < y0 - 1 || y > y1 + 1) continue;
                    float from = -1e9f;
                    for (float x = b.x0; x <= b.x1 + 0.1f; x += 7.5f) {
                        bool const open = x < b.x1 - 0.1f && !covered(x + 3.7f, y + (top ? 1 : -1)) && x > x0 - 1 && x < x1 - 1;
                        if (open && from < -1e8f) from = x;
                        if (!open && from > -1e8f) looks[b.mover].rect(from, y - (top ? 2 : 0), x, y + (top ? 0 : 2), Role::Shine, ZB1, 22, 0), from = -1e9f;
                    }
                }
                for (bool right : {true, false}) {
                    float const x = right ? b.x1 : b.x0;
                    if (x < x0 - 1 || x > x1 + 1) continue;
                    float from = -1e9f;
                    for (float y = b.y0; y <= b.y1 + 0.1f; y += (b.y1 - b.y0) / 2) {
                        bool const open = y < b.y1 - 0.1f && !covered(x + (right ? 1 : -1), y + 3) && y > y0 - 1 && y < y1 - 1;
                        if (open && from < -1e8f) from = y;
                        if (!open && from > -1e8f) looks[b.mover].rect(x - (right ? 2 : 0), from, x + (right ? 0 : 2), y, Role::Shine, ZB1, 22, 0), from = -1e9f;
                    }
                }
            }
            for (auto& [mover, look] : looks) parts(look, channel, mover >= 0 ? in(first + mover * 3) : "");
            // The same colour all around it, also on a wide screen
            Canvas around;
            around.rect(x0 - 240, y0 - 120, x0 - 29, y1 + 120, Role::Fill, ZB1, 20, 0), around.rect(x1 + 29, y0 - 120, x1 + 240, y1 + 120, Role::Fill, ZB1, 20, 0);
            around.rect(x0 - 30, y0 - 120, x1 + 30, y0 - 29, Role::Fill, ZB1, 20, 0), around.rect(x0 - 30, y1 + 29, x1 + 30, y1 + 120, Role::Fill, ZB1, 20, 0);
            parts(around, channel, "");
            auto write = [&](std::string const& words, float x) {
                put(914, x, y1 + 19, fmt::format(",31,{},21,1011,24,{},25,30,128,0.6,129,0.6,121,1", utils::base64::encode(words, utils::base64::Base64Variant::UrlWithPad), static_cast<int>(ZT1)), "");
            };
            write(r.name, x0 + 4.2f * std::strlen(r.name) * 1.25f), write(std::to_string(i + 1), x1 - 14);

            // Coming in
            put(1764, r.x, r.y, ",135,1", in(first + start));
            put(1764, r.midX, r.midY, ",135,1", in(first + camera));
            put(1914, r.x, r.y, fmt::format(",71,{},10,0,101,0,11,1,87,1", first + camera), "");
            put(899, r.x, r.y, fmt::format(",7,{},8,{},9,{},10,0,35,1,23,1000,11,1,87,1", colour.r / 5, colour.g / 5, colour.b / 5), "");
            if (!i) put(3022, 0, 15, fmt::format(",51,{},11,1,87,1", first + start), "");
            // And out
            if (i + 1 < level.rooms.size()) {
                Canvas g;
                g.orb({r.toX + 30, r.toY + 30}, 60, Role::Fill, ZB1, 18, 0).sy *= 2.2f;
                g.disc({r.toX + 30, r.toY + 30}, 24, Role::Shine, ZB1, 19, 0).sy *= 3;
                parts(g, channel, "");
                put(2902, r.toX + 30, r.toY + 30, fmt::format(",51,{}", first + start + 2), "");
            } else {
                Canvas g;
                g.orb({r.toX + 30, r.toY + 12}, 90, Role::Fill, ZB1, 38, 0), g.ring({r.toX + 30, r.toY + 12}, 50, Role::Shine, ZB1, 40, 0), g.disc({r.toX + 30, r.toY + 12}, 26, Role::Shine, ZB1, 41, 0);
                parts(g, channel, "");
            }
        }
    }

    Result<size_t> editor::placePlatformer(LevelEditorLayer* layer, platformer::Config const& config, platformer::Level const& level, int bossStyle, uint32_t bossSeed) {
        if (isPlaytesting(layer)) return Err("Stop the playtest first.");
        if (!level.verified) return Err("No playable level came out of this. Please try again.");
        if (auto removed = removeBuilt(layer); removed.isErr()) return Err(removed.unwrapErr());  // also makes the backup

        // Three groups for everything that moves: what it moves, and two that start each other
        bool const boss = config.kind == platformer::Kind::Boss && level.rooms.size() > 1, ship = config.kind == platformer::Kind::ShipBoss;
        int const movers = static_cast<int>(level.movers.size()), rounds = boss ? static_cast<int>(level.rooms.size()) - 1 : 0;
        BossPlan plan;
        bool const screens = config.kind == platformer::Kind::Rooms;
        plan.groups = movers * 3 + (boss ? 1 + rounds * 2 : 0) + (screens ? static_cast<int>(level.rooms.size()) * 2 : 0);
        if (ship) plan.groups = shipFight(level, bossStyle, bossSeed, 1, {}, [](auto&&...) {}) + 1;
        std::optional<BossSlots> slots = BossSlots::find(layer, plan);
        if (!slots) return Err("There are not enough free groups and colors for this level.");
        int const first = slots->firstGroup, body = first + movers * 3, hearts = body + 1, buttons = hearts + rounds;

        std::string data;
        size_t count = 0;
        // The camera cannot look past the start of a level, so the fight with a ship is further on.
        float const away = ship ? platformer::kFightAway : 0;
        auto put = [&](int id, float x, float y, std::string const& extra = "", std::string const& groups = "") {
            if (x > -100) x += away;  // what starts with the level stays in front of it
            data += fmt::format("1,{},2,{:.2f},3,{:.2f},57,{}.{}{}{};", id, x, y, kBuiltGroup, kBuiltGroup + 1, groups, extra);
            ++count;
        };
        for (auto const& p : level.pieces) put(p.id, p.x, p.y, (p.flipY ? ",5,1" : std::string()) + (p.rot != 0 ? fmt::format(",6,{:.0f}", p.rot) : "") + (p.hidden || (screens && (p.id == part::Block || p.id == part::Plank)) ? ",135,1" : ""),
            p.mover >= 0 ? fmt::format(".{}", first + p.mover * 3) : p.set == platformer::kBody ? fmt::format(".{}", first) : "");
        // There and back again, for ever. Everything starts with the level, so it goes the way it did in the test.
        for (int i = 0; i < movers; ++i) {
            auto const& m = level.movers[i];
            int const what = first + i * 3, there = what + 1, back = what + 2;
            float const x = -220.f - 150 * (i / 12), y = 60.f + (i % 12) * 40, time = m.half / 240.f;
            auto move = [&](float at, int dir, int group) {
                put(trigger::Move, x + at, y, fmt::format(",51,{},28,{:.0f},29,{:.0f},10,{:.4f},30,1,85,2,62,1,87,1", what, m.dx * dir, m.dy * dir, time), fmt::format(".{}", group));
            };
            auto spawn = [&](float at, int target, float delay, int group) {
                put(1268, x + at, y, fmt::format(",51,{},63,{:.4f}", target, delay) + (group ? ",62,1,87,1" : ""), group ? fmt::format(".{}", group) : "");
            };
            spawn(120, there, 0, 0);
            move(0, 1, there), spawn(30, back, time, there);
            move(60, -1, back), spawn(90, there, time, back);
        }
        if (!ship) for (size_t i = 1; i < level.rooms.size(); ++i) if (level.rooms[i].checkpoint) put(2063, level.rooms[i].x, level.rooms[i].y, ",11,1");
        if (!ship) put(3600, level.endX, level.endY + 15, ",11,1");
        else {
            for (auto role : kBossRoles) {
                auto const look = bossLook(bossStyle, bossSeed, role);
                int const id = slots->channels.at(static_cast<int>(role));
                BossSlots::s_mine.insert(id);
                setChannel(layer, id, toCC(look.color), look.opacity, look.blending);
            }
            shipFight(level, bossStyle, bossSeed, first, slots->channels, put);
            put(1764, 0, 15, ",135,1", fmt::format(".{}", first + plan.groups - 1));
            data += fmt::format("1,3022,2,0,3,15,57,{}.{},51,{},11,1,87,1;", kBuiltGroup, kBuiltGroup + 1, first + plan.groups - 1), ++count;
            for (float y = 15; y < 300; y += 30) put(part::Block, -60, y);
        }

        if (screens) {
            for (size_t i = 0; i < kRoomColours.size(); ++i) {
                int const id = slots->channels.at(static_cast<int>(kBossRoles[i]));
                BossSlots::s_mine.insert(id);
                setChannel(layer, id, kRoomColours[i], 1, false);
            }
            roomScreens(level, config.seed, movers * 3, first, slots->channels, put);
        }
        if (boss) {
            for (auto role : kBossRoles) {
                auto const look = bossLook(bossStyle, bossSeed, role);
                int const id = slots->channels.at(static_cast<int>(role));
                BossSlots::s_mine.insert(id);
                setChannel(layer, id, toCC(look.color), look.opacity, look.blending);
            }
            auto middle = [&](int round) { auto const& r = level.rooms[round + 1]; return (r.x + r.toX) / 2; };
            float const height = 225, x0 = middle(0);  // as high as fits on the screen
            auto part = [&](Placement const& o, float x, float y, std::string const& groups) {
                auto color = slots->channels.find(static_cast<int>(o.base));
                put(o.id, x + o.x, y + o.y, fmt::format(",21,{},24,{},25,{},121,1,64,1,67,1,128,{:.4f},129,{:.4f}", color == slots->channels.end() ? 1011 : color->second, static_cast<int>(o.zLayer), o.zOrder, o.sx, o.sy)
                    + (std::abs(o.rot) > 0.01f ? fmt::format(",6,{:.2f}", o.rot) : "") + (o.flipX ? ",4,1" : "") + (o.flipY ? ",5,1" : ""), fmt::format(".{}{}", kBossGroup, groups));
            };
            for (auto const& o : bossBody(bossStyle, bossSeed)) part(o, x0, height, fmt::format(".{}", body));
            for (int i = 0; i < rounds; ++i) {
                // What is left of it, above its head
                Canvas g;
                float const w = 104.f / rounds;
                g.rect(-52 + i * w + 1, 84, -52 + (i + 1) * w - 1, 92, Role::Light, ZB2, 31, 0);
                for (auto const& o : g.out) part(o, x0, height, fmt::format(".{}.{}", body, hearts + i));
                // The button at the end of every room
                auto const& room = level.rooms[i + 1];
                Canvas b;
                b.disc({0, 0}, 26, Role::Light, ZB1, 30, 0);
                b.disc({0, 0}, 16, Role::Accent, ZB1, 31, 0);
                for (auto const& o : b.out) part(o, room.toX, room.toY, fmt::format(".{}", buttons + i));
                // Touching it: the boss is hit, loses a piece of its bar and flees to the next room.
                auto hit = [&](int id, std::string const& extra) { put(id, room.toX, room.toY, extra + ",11,1"); };
                hit(trigger::Alpha, fmt::format(",51,{},10,0.15,35,0", buttons + i));
                hit(trigger::Alpha, fmt::format(",51,{},10,0.3,35,0", hearts + rounds - 1 - i));
                hit(trigger::Shake, ",75,4,10,0.4,84,0.02");
                for (auto role : {Role::Fill, Role::Accent}) hit(trigger::Pulse, fmt::format(",51,{},7,255,8,255,9,255,45,0,46,0.1,47,0.4,48,0", slots->channels.at(static_cast<int>(role))));
                if (i + 1 < rounds) hit(trigger::Move, fmt::format(",51,{},28,{:.0f},29,0,10,0.9,30,1,85,2", body, middle(i + 1) - middle(i)));
                else {
                    hit(trigger::Move, fmt::format(",51,{},28,0,29,-260,10,1.2,30,2,85,2", body));
                    hit(trigger::Alpha, fmt::format(",51,{},10,1.2,35,0", body));
                }
            }
        }
        Ref<CCArray> created = layer->createObjectsFromString(data, true, true);
        if (!created || created->count() != count) {
            if (created) for (auto object : CCArrayExt<GameObject*>(created)) layer->removeObject(object, true);
            return Err("The game did not accept all objects, so the level was not built.");
        }
        pushUndo(layer, created, UndoCommand::Paste);
        auto settings = layer->m_levelSettings;
        settings->m_platformerMode = true;
        settings->m_startMode = ship ? 1 : 0;
        settings->m_startSpeed = Speed::Normal;
        settings->m_startMini = settings->m_startDual = settings->m_isFlipped = settings->m_mirrorMode = settings->m_twoPlayerMode = false;
        settings->m_fixGravityBug = settings->m_fixRobotJump = settings->m_fixRadiusCollision = settings->m_enable22Changes = settings->m_decreaseBoostSlide = settings->m_enableImpulseFix = false;
        layer->updateLevelColors();
        s_session.actions.clear();  // not a decoration
        layer->m_editorUI->updateButtons();
        log::info("Built a platformer level: kind {}, difficulty {}, seed {}, {} rooms, {} objects", static_cast<int>(config.kind), static_cast<int>(config.difficulty), config.seed, level.rooms.size(), count);
        lastPlatformer() = level;
        return Ok(count);
    }

    bool editor::isPlaytesting(LevelEditorLayer* layer) { return layer->m_playbackMode != PlaybackMode::Not; }

    void editor::resetSession() { s_session = {}; }

    // -------------------------------------------------------------------- job
    bool GenerationJob::isBusy() { return s_job != nullptr; }

    void GenerationJob::stop() {
        if (!s_job || s_job->m_finished) return;
        s_job->m_result.error = "The generation was stopped.";
        s_job->finish();
    }

    GenerationJob* GenerationJob::start(LevelEditorLayer* layer, GenerationConfig const& config, Progress progress, Done done) {
        if (s_job || !layer) return nullptr;
        auto job = new GenerationJob;
        if (!job->init(layer, config)) {
            delete job;
            return nullptr;
        }
        job->autorelease();
        job->m_progress = std::move(progress);
        job->m_done = std::move(done);
        s_job = job;
        layer->addChild(job);
        job->scheduleUpdate();
        return job;
    }

    bool GenerationJob::init(LevelEditorLayer* layer, GenerationConfig const& config) {
        if (!CCNode::init()) return false;
        m_layer = layer;
        m_config = config;
        m_created = CCArray::create();
        this->setID("generation-job"_spr);
        return true;
    }

    void GenerationJob::onExit() {
        // The editor closed half way: nothing was saved, so there is nothing to repair.
        if (s_job == this) s_job = nullptr;
        CCNode::onExit();
    }

    bool GenerationJob::prepare() {
        PreviewSystem::clear();
        if (editor::isPlaytesting(m_layer)) {
            m_result.error = "Stop the playtest first.";
            return false;
        }

        auto objects = editor::readLevel(m_layer, m_config.noHitbox);
        if (LevelAnalyzer::analyze(objects).empty()) {
            m_result.error = "This level has no blocks or spikes yet. Use Build Level to make one.";
            return false;
        }

        // No backup, no changes.
        if (auto backup = BackupManager::create(m_layer); backup.isErr()) {
            m_result.error = "The backup failed, so nothing was changed: " + backup.unwrapErr();
            return false;
        }

        auto old = editor::findGenerated(m_layer);
        int room = kMaxEditorObjects - static_cast<int>(m_layer->m_objects->count() - old.size());
        m_config.maxObjects = std::clamp(room, 0, m_config.maxObjects);
        if (m_config.maxObjects == 0) {
            m_result.error = "The level already reached the object limit.";
            return false;
        }

        Usage usage(m_layer);
        for (int i = 0; i < kMarkerPairs && !m_group; ++i) {
            int g = kMarkerFirst + i * 2;
            auto taken = [&](int id) { return usage.triggerGroups.contains(id) || usage.objectGroups.contains(id); };
            if (!taken(g) && !taken(g + 1)) m_group = g;
        }
        if (!m_group) {
            m_result.error = "Groups 9961-9996 are all in use by this level.";
            return false;
        }

        std::set<int> styles;
        for (auto const& o : objects) if (o.decoStyle >= 0) styles.insert(o.decoStyle);
        m_styles.assign(styles.begin(), styles.end());
        m_channels.assign(kRoleCount * (1 + m_styles.size()), 0);

        // Channels of an older generation are reused, so repeated generating does not fill the level up.
        std::vector<int> candidates = s_session.channels;
        for (auto object : old) {
            for (auto color : {object->m_baseColor, object->m_detailColor}) if (color) candidates.push_back(color->m_colorID);
        }
        std::unordered_set<int> reusable;
        for (int id : candidates) if (id > 0 && id < 1000 && !usage.channels.contains(id)) reusable.insert(id);
        // A channel the level gave a colour counts as taken, even when no object uses it yet.
        auto const& actions = m_layer->m_levelSettings->m_effectManager->m_colorActionVector;
        auto defined = [&](int id) { return id < static_cast<int>(actions.size()) && actions[id] != nullptr; };
        size_t found = 0;
        for (int pass = 0; pass < 2 && found < m_channels.size(); ++pass) {
            for (int id = 999; id > 0 && found < m_channels.size(); --id) {
                bool usable = pass == 0 ? reusable.contains(id)
                    : !reusable.contains(id) && !usage.channels.contains(id) && !defined(id);
                if (usable) m_channels[found++] = id;
            }
        }
        if (found < m_channels.size()) {
            m_result.error = "There are not enough free color channels.";
            return false;
        }

        auto generated = DecorationGenerator::generate(objects, m_config);
        if (generated.objects.empty()) {
            m_result.error = "There is nothing to place. Turn Background up" + std::string(m_config.onlyBackground ? " or place Deco Blocks first." : " or Density up.");
            return false;
        }
        m_queue = std::move(generated.objects);
        m_follows = std::move(generated.follows);
        m_result.dropped = generated.dropped;

        // From here on the level changes.
        s_session.actions.clear();
        s_session.levelColors.clear();
        s_session.hasGeneration = false;
        s_session.channels.assign(m_channels.begin(), m_channels.end());
        m_result.replaced = removeObjects(m_layer, old);

        for (int i = 0; i < static_cast<int>(m_channels.size()); ++i) {
            auto const& palette = i < kRoleCount ? m_config.palette : builtinStyles()[m_styles[i / kRoleCount - 1]].palette;
            auto look = roleLook(palette, static_cast<Role>(i % kRoleCount));
            setChannel(m_layer, m_channels[i], toCC(look.color), look.opacity, look.blending);
        }
        if (m_config.levelColors) {
            auto recolor = [&](int id, RGB color) {
                auto action = channelAction(m_layer, id);
                if (!action) return;
                s_session.levelColors.push_back({id, readChannel(action)});
                auto [it, first] = s_session.recolored.try_emplace(id, Session::Recolor {readChannel(action), toCC(color)});
                if (!first && it->second.ours != action->m_fromColor) it->second.original = readChannel(action);
                it->second.ours = toCC(color);
                setChannel(m_layer, id, toCC(color), action->m_fromOpacity, action->m_blending);
            };
            recolor(1000, m_config.palette.sky);
            recolor(1001, m_config.palette.ground);
            recolor(1009, m_config.palette.ground);
        }
        m_layer->updateLevelColors();
        return true;
    }

    /// Writes an object in the game's own save format, which the editor also uses for copy and paste.
    std::string GenerationJob::serialize(Placement const& o) const {
        size_t first = o.style < 0 ? 0 : kRoleCount * (1 + (std::find(m_styles.begin(), m_styles.end(), o.style) - m_styles.begin()));
        auto channel = [&](Role role) { return role == Role::Sky ? 1000 : m_channels.at(first + static_cast<size_t>(role)); };
        float rot = std::fmod(o.rot, 360.f);
        std::string along;
        if (o.follow >= 0) for (int g : m_follows[o.follow]) along += fmt::format(".{}", g);
        auto s = fmt::format("1,{},2,{:.2f},3,{:.2f},21,{},24,{},25,{},57,{}.{}{},121,1",
            o.id, o.x, o.y, channel(o.base), static_cast<int>(o.zLayer), o.zOrder, m_group, m_group + 1, along);
        if (o.detail != Role::None) s += fmt::format(",22,{}", channel(o.detail));
        if (std::abs(rot) > 0.01f) s += fmt::format(",6,{:.2f}", rot);
        if (o.flipX) s += ",4,1";
        if (o.flipY) s += ",5,1";
        if (o.sx != 1.f || o.sy != 1.f) s += fmt::format(",128,{:.4f},129,{:.4f}", o.sx, o.sy);
        if (o.highDetail) s += ",103,1";
        s += fmt::format(",20,{}", this->layerOf(o));
        if (o.zLayer <= ZB3) s += ",64,1,67,1";  // the background does not fade in at the screen edge
        return s + ";";
    }

    void GenerationJob::update(float) {
        if (m_finished) return;
        if (!m_prepared) {
            m_prepared = true;
            if (!this->prepare()) return this->finish();
            if (m_progress) m_progress(0, m_queue.size());
            return;
        }

        auto start = std::chrono::steady_clock::now();
        while (m_next < m_queue.size() && std::chrono::steady_clock::now() - start < std::chrono::milliseconds(12)) {
            std::string chunk;
            size_t const start = m_next;
            size_t end = std::min(m_next + 50, m_queue.size());
            for (; m_next < end; ++m_next) chunk += this->serialize(m_queue[m_next]);
            auto objects = m_layer->createObjectsFromString(chunk, true, true);
            if (!objects) continue;
            // Also when the editor itself put them on the layer that is open
            if (objects->count() == end - start) for (size_t i = start; i < end; ++i) {
                static_cast<GameObject*>(objects->objectAtIndex(static_cast<unsigned>(i - start)))->m_editorLayer = static_cast<short>(this->layerOf(m_queue[i]));
            }
            std::vector<Ref<GameObject>> rejected;
            for (auto object : CCArrayExt<GameObject*>(objects)) {
                // Last line of defence: only objects that can never touch the player stay.
                if (object->m_objectType == GameObjectType::Decoration && object->m_isNoTouch && !object->m_isTrigger) {
                    m_created->addObject(object);
                } else {
                    rejected.push_back(object);
                }
            }
            for (auto& object : rejected) m_layer->removeObject(object, true);
            m_result.rejected += rejected.size();
        }
        if (m_progress) m_progress(m_created->count(), m_queue.size());
        if (m_next >= m_queue.size()) this->finish();
    }

    void GenerationJob::finish() {
        m_finished = true;
        m_result.placed = m_created->count();
        if (m_result.ok()) {
            if (m_created->count()) {
                pushUndo(m_layer, m_created, UndoCommand::Paste);
                m_layer->updateObjectColors(m_created);
            }
            s_session.hasGeneration = !s_session.actions.empty();
            m_layer->m_editorUI->updateButtons();
            log::info("Placed {} objects, replaced {}, dropped {}, rejected {}", m_result.placed, m_result.replaced, m_result.dropped, m_result.rejected);
        } else {
            log::warn("Generation stopped: {}", m_result.error);
        }

        Ref<GenerationJob> keep(this);
        s_job = nullptr;
        this->unscheduleUpdate();
        auto done = std::move(m_done);
        this->removeFromParent();
        if (done) done(m_result);
    }
}
