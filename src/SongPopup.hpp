#pragma once
#include <Geode/Geode.hpp>

namespace yfad {
    /// The songs of the main levels. -1 = the mod picks one.
    class SongPopup : public geode::Popup {
    public:
        using Done = std::function<void(int track)>;
        static SongPopup* open(int current, Done done);
    protected:
        bool init(int current, Done done);
    private:
        void onSong(cocos2d::CCObject* sender);
        Done m_chosen;
    };
}
