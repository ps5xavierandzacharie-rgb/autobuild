#pragma once
#include <Geode/ui/Popup.hpp>
#include <algorithm>

namespace yfad {
    /// Makes a popup of ours fit on every screen: a phone, 4:3, 16:10 or ultra wide.
    /// The height of the game is always 320, its width changes with the screen.
    inline void fitToScreen(geode::Popup* popup) {
        auto win = cocos2d::CCDirector::get()->getWinSize();
        auto size = popup->m_mainLayer->getContentSize();
        if (size.width <= 0 || size.height <= 0) return;
        float const scale = std::min({1.f, (win.width - 16.f) / size.width, (win.height - 10.f) / size.height});
        if (scale >= 0.999f) return;
        // The game pops a popup up to scale 1; we pop it up to the scale that fits.
        popup->m_noElasticity = true;
        popup->m_mainLayer->setScale(scale * 0.1f);
        popup->m_mainLayer->runAction(cocos2d::CCEaseElasticOut::create(cocos2d::CCScaleTo::create(0.5f, scale), 0.6f));
    }
}
