#pragma once
#include <Geode/Geode.hpp>
#include <string>

namespace yfad::lang {
    /// English is the language of the mod; Dutch can be switched on in the mod menu.
    bool dutch();
    void setDutch(bool on);
    /// A text in the language that is on, or the text itself when it is not known
    std::string tr(std::string const& text);
    /// Keeps every label in this node in the language that is on, also when they change later
    void attach(cocos2d::CCNode* node);
    /// Once, for every label in this node
    void translate(cocos2d::CCNode* node);
}
