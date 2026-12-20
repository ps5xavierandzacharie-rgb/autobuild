#include "Language.hpp"
#include <Geode/modify/FLAlertLayer.hpp>
#include <regex>

using namespace geode::prelude;

namespace yfad::lang {
    namespace {
        struct Pair { char const* en; char const* nl; };
        Pair const kPairs[] = {
#include "LanguageTable.inc"
        };
        // A text with {} in it: every {} is something that changes
        struct Pattern { std::regex from; std::vector<std::string> to; };
        struct Way {
            std::unordered_map<std::string, std::string> exact;
            std::vector<Pattern> patterns;
        };
        Way make(bool toDutch) {
            Way w;
            static std::regex const hole(R"(\{[^}]*\})");
            for (auto const& p : kPairs) {
                std::string const from = toDutch ? p.en : p.nl, to = toDutch ? p.nl : p.en;
                if (from == to) continue;
                if (from.find('{') == std::string::npos) { w.exact.emplace(from, to); continue; }
                std::string re = "^";
                size_t last = 0;
                for (std::sregex_iterator it(from.begin(), from.end(), hole), end; it != end; ++it) {
                    for (size_t i = last; i < static_cast<size_t>(it->position()); ++i) {
                        char const c = from[i];
                        if (std::string_view(".^$|()[]{}*+?\\").find(c) != std::string_view::npos) re += '\\';
                        re += c;
                    }
                    re += "(.*?)";
                    last = it->position() + it->length();
                }
                for (size_t i = last; i < from.size(); ++i) {
                    if (std::string_view(".^$|()[]{}*+?\\").find(from[i]) != std::string_view::npos) re += '\\';
                    re += from[i];
                }
                re += "$";
                Pattern made;
                made.from = std::regex(re);
                last = 0;
                for (std::sregex_iterator it(to.begin(), to.end(), hole), end; it != end; ++it) {
                    made.to.push_back(to.substr(last, it->position() - last));
                    last = it->position() + it->length();
                }
                made.to.push_back(to.substr(last));
                w.patterns.push_back(std::move(made));
            }
            return w;
        }
        Way const& way(bool toDutch) {
            static Way const nl = make(true), en = make(false);
            return toDutch ? nl : en;
        }
        std::optional<std::string> find(std::string const& text, bool toDutch) {
            auto const& w = way(toDutch);
            if (auto it = w.exact.find(text); it != w.exact.end()) return it->second;
            if (text.size() > 400 || text.find_first_of("abcdefghijklmnopqrstuvwxyz") == std::string::npos) return {};
            std::smatch m;
            for (auto const& p : w.patterns) {
                if (!std::regex_match(text, m, p.from)) continue;
                std::string out = p.to[0];
                for (size_t i = 1; i < p.to.size(); ++i) out += (i < m.size() ? m[i].str() : "") + p.to[i];
                return out;
            }
            return {};
        }
        void walk(CCNode* node, bool toDutch) {
            if (!node) return;
            if (auto label = typeinfo_cast<CCLabelBMFont*>(node)) {
                if (auto text = label->getString()) {
                    if (auto other = find(text, toDutch)) {
                        float const before = label->getScaledContentSize().width;
                        label->setString(other->c_str());
                        float const after = label->getScaledContentSize().width;
                        // Dutch is often longer: it gets smaller so it still fits where the English did.
                        if (before > 1 && after > before * 1.02f) label->setScale(label->getScale() * before / after);
                    }
                }
            }
            for (auto child : CCArrayExt<CCNode*>(node->getChildren())) walk(child, toDutch);
        }
    }

    bool dutch() { return Mod::get()->getSavedValue<std::string>("language", "en") == "nl"; }
    void setDutch(bool on) { Mod::get()->setSavedValue<std::string>("language", on ? "nl" : "en"); }

    std::string tr(std::string const& text) {
        if (!dutch()) return text;
        return find(text, true).value_or(text);
    }

    void translate(CCNode* node) { walk(node, dutch()); }

    namespace {
        // Looks again now and then, for labels that change while it is open
        class Translator : public CCNode {
        public:
            static Translator* create() {
                auto t = new Translator;
                t->init();
                t->autorelease();
                return t;
            }
            void onEnter() override {
                CCNode::onEnter();
                this->look(0);
                this->schedule(schedule_selector(Translator::look), 0.15f);
            }
            void look(float) {
                bool const now = dutch();
                // Back to English too, when it was switched off
                if (now || m_was) walk(this->getParent(), now);
                m_was = now;
            }
        private:
            bool m_was = false;
        };
    }

    void attach(CCNode* node) {
        if (!node || node->getChildByID("language"_spr)) return;
        auto t = Translator::create();
        t->setID("language"_spr);
        node->addChild(t);
    }
}

// Messages of the mod in a box
class $modify(YfadAlert, FLAlertLayer) {
    bool init(FLAlertLayerProtocol* delegate, char const* title, std::string desc, char const* btn1, char const* btn2, float width, bool scroll, float height, float textScale) {
        if (!yfad::lang::dutch()) return FLAlertLayer::init(delegate, title, desc, btn1, btn2, width, scroll, height, textScale);
        auto const mine = yfad::lang::tr(desc);
        if (mine == desc && (!title || yfad::lang::tr(title) == title)) return FLAlertLayer::init(delegate, title, desc, btn1, btn2, width, scroll, height, textScale);
        std::string const t = title ? yfad::lang::tr(title) : "", a = btn1 ? yfad::lang::tr(btn1) : "", b = btn2 ? yfad::lang::tr(btn2) : "";
        return FLAlertLayer::init(delegate, title ? t.c_str() : nullptr, mine, btn1 ? a.c_str() : nullptr, btn2 ? b.c_str() : nullptr, width, scroll, height, textScale);
    }
};
