#pragma once
#include <Geode/Geode.hpp>

/// Images that may be missing. Geode shows a purple and black square then; here a text takes its place.
namespace yfad::textures {
    inline cocos2d::CCSprite* orText(cocos2d::CCSprite* sprite, float size) {
        bool missing = !sprite || sprite->isUsingFallback();
#ifdef YFAD_DEVTOOLS
        missing |= std::getenv("YFAD_NO_TEXTURES") != nullptr;
#endif
        if (!missing) return sprite;
        auto box = cocos2d::CCSprite::create();
        box->setContentSize({size, size});
        auto label = cocos2d::CCLabelBMFont::create("Could not\nload\ntextures", "chatFont.fnt");
        label->setAlignment(cocos2d::kCCTextAlignmentCenter);
        auto space = label->getContentSize();
        label->setScale(std::min(size / space.width, size / space.height));
        label->setPosition({size / 2, size / 2});
        box->addChild(label);
        return box;
    }
    /// An image file of the mod. `size` is only for the text.
    inline cocos2d::CCSprite* file(char const* name, float size = 48) { return orText(cocos2d::CCSprite::create(name), size); }
    /// An image of the game
    inline cocos2d::CCSprite* frame(char const* name, float size = 30) { return orText(cocos2d::CCSprite::createWithSpriteFrameName(name), size); }
}
