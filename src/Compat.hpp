#pragma once
// The same code for Geode 6 (Geometry Dash 2.2091) and Geode 5 (2.2081, the version before, still used on Android).
#include <Geode/Geode.hpp>
#include <functional>

#if __has_include(<Geode/ui/Toggler.hpp>)
#include <Geode/ui/Toggler.hpp>
namespace yfad { using Toggler = geode::Toggler; }
#else
namespace yfad {
    /// What Geode 6 calls Toggler: a check box that says when it is clicked, as a node of its own
    class Toggler : public cocos2d::CCMenu {
        CCMenuItemToggler* m_item = nullptr;
    public:
        static Toggler* createWithStandardSprites(float scale, std::function<void(Toggler*, bool)> changed) {
            auto self = new Toggler;
            if (!self->init()) { delete self; return nullptr; }
            self->autorelease();
            self->setContentSize({0, 0});
            self->setPosition({0, 0});
            self->m_item = geode::cocos::CCMenuItemExt::createTogglerWithStandardSprites(scale, [self, changed](CCMenuItemToggler* item) {
                // The game turns it over after this call.
                if (changed) changed(self, !item->isToggled());
            });
            self->m_item->setPosition({0, 0});
            self->addChild(self->m_item);
            return self;
        }
        void setToggled(bool on, bool = false) { m_item->toggle(on); }
        bool isToggled() const { return m_item->isToggled(); }
    };
}
#endif
