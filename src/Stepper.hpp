#pragma once
#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/ui/SliderNode.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/cocos.hpp>
#include <algorithm>
#include <functional>
#include <string>

namespace yfad {
    /// Small - and + buttons, easy to tap on a phone where sliders and typing are fiddly.
    inline void addSteps(cocos2d::CCNode* parent, cocos2d::CCPoint minus, cocos2d::CCPoint plus, std::function<void(int)> step, float size = 0.42f) {
        auto menu = cocos2d::CCMenu::create();
        menu->setPosition({0, 0});
        menu->setContentSize({0, 0});
        menu->setID("yf.auto-decorator/steps");
        parent->addChild(menu, 5);
        for (int dir : {-1, 1}) {
            auto sprite = ButtonSprite::create(dir < 0 ? "-" : "+", 14, true, "bigFont.fnt", dir < 0 ? "GJ_button_06.png" : "GJ_button_01.png", 22, 0.8f);
            sprite->setScale(size);
            auto button = geode::cocos::CCMenuItemExt::createSpriteExtra(sprite, [step, dir](CCMenuItemSpriteExtra*) { step(dir); });
            button->setPosition(dir < 0 ? minus : plus);
            button->setID(dir < 0 ? "less" : "more");
            menu->addChild(button);
        }
    }

    /// - and + next to a slider; apply does what dragging the slider would do.
    inline void addSteps(cocos2d::CCNode* parent, geode::SliderNode* slider, float step, std::function<void(float)> apply, float gap = 9.f) {
        auto pos = slider->getPosition();
        float const half = slider->getContentSize().width * slider->getScale() / 2;
        geode::Ref<geode::SliderNode> keep = slider;
        addSteps(parent, {pos.x - half - gap, pos.y}, {pos.x + half + gap, pos.y}, [keep, step, apply](int dir) {
            float v = std::clamp(keep->getValue() + dir * step, keep->getMin(), keep->getMax());
            keep->setValue(v);
            apply(v);
        }, 0.34f);
    }

    /// - and + around a number box; the box tells about the change as if somebody typed it.
    inline void addSteps(cocos2d::CCNode* parent, geode::TextInput* input, int step, int low, int high, int empty = 0, float gap = 8.f) {
        auto pos = input->getPosition();
        float const half = input->getContentSize().width * input->getScale() / 2;
        geode::Ref<geode::TextInput> keep = input;
        addSteps(parent, {pos.x - half - gap, pos.y}, {pos.x + half + gap, pos.y}, [keep, step, low, high, empty](int dir) {
            auto const& now = keep->getString();
            int v = now.empty() ? empty : std::atoi(now.c_str());
            v = std::clamp(v + dir * step, low, high);
            keep->setString(std::to_string(v), true);
        }, 0.34f);
    }
}
