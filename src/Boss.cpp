#include "Boss.hpp"
#include <cstdio>
#include <map>
#include <tuple>

namespace yfad {
namespace {
    // One for every theme, in the order of builtinStyles()
    enum class Kind {
        Cube, Spirit, Monolith, Machine, Skull, Demon, Phoenix, Golem, Alien, Treant, Drone, Furnace, Octopus, Cupcake, Pumpkin, Snowman, Pharaoh, Eye, Door, Rings, Heart,
        Tiki, Knight, Geode, Oni, Owl, Ghost, Slime, Cloud, Angel, Clown, Butcher, Shark, Count
    };
    static_assert(static_cast<int>(Kind::Count) == kBuiltinStyles);
    constexpr size_t kKinds = static_cast<size_t>(Kind::Count);
    Kind kindOf(int style) { return static_cast<Kind>(std::clamp(style, 0, kBuiltinStyles - 1)); }

    struct Looks { char const* name; Vec eye; RGB body, detail, eyes; };  // how far the eyes are from the middle, and how high
    constexpr std::array<Looks, kKinds> kLooks {{
        {"Master Cube", {26, 10}, {78, 96, 214}, {40, 48, 120}, {255, 255, 255}},
        {"Light Spirit", {22, 14}, {120, 206, 255}, {40, 120, 230}, {255, 255, 255}},
        {"The Circle", {24, 6}, {244, 246, 250}, {255, 120, 90}, {255, 120, 90}},
        {"The Machine", {24, 8}, {70, 112, 122}, {24, 62, 72}, {0, 255, 214}},
        {"Neon Skull", {25, 6}, {64, 16, 96}, {255, 40, 200}, {0, 236, 255}},
        {"The Demon", {25, 12}, {176, 26, 18}, {96, 12, 14}, {255, 224, 70}},
        {"Phoenix", {17, 22}, {255, 112, 24}, {255, 196, 60}, {255, 255, 224}},
        {"Ice Golem", {22, 22}, {140, 204, 240}, {74, 136, 190}, {255, 255, 255}},
        {"Space Invader", {26, 12}, {112, 206, 96}, {60, 130, 60}, {20, 16, 40}},
        {"Old Tree", {24, 2}, {112, 74, 42}, {74, 160, 62}, {255, 226, 110}},
        {"Cyber Drone", {30, 4}, {48, 42, 74}, {255, 220, 0}, {255, 40, 120}},
        {"The Furnace", {24, 28}, {118, 112, 104}, {70, 66, 62}, {255, 170, 50}},
        {"Deep Octopus", {27, 14}, {214, 56, 92}, {255, 140, 160}, {255, 224, 70}},
        {"Evil Cupcake", {22, -4}, {255, 150, 204}, {130, 232, 250}, {255, 255, 255}},
        {"Pumpkin King", {30, 19}, {240, 112, 20}, {70, 130, 40}, {255, 224, 70}},
        {"Evil Snowman", {19, 34}, {236, 244, 255}, {104, 66, 38}, {255, 224, 70}},
        {"The Pharaoh", {20, 14}, {236, 186, 78}, {34, 84, 170}, {255, 255, 255}},
        {"The Void", {0, 6}, {240, 240, 240}, {120, 120, 120}, {255, 255, 255}},
        {"The Doorway", {18, 26}, {206, 206, 210}, {60, 60, 64}, {255, 255, 255}},
        {"The Ninth Circle", {25, 10}, {150, 8, 20}, {60, 2, 12}, {255, 206, 30}},
        {"Broken Heart", {28, 16}, {255, 118, 206}, {140, 30, 100}, {255, 255, 255}},
        {"Tiki Mask", {22, 14}, {146, 92, 48}, {70, 170, 76}, {255, 232, 120}},
        {"Dark Knight", {21, 12}, {96, 100, 122}, {58, 60, 78}, {255, 70, 50}},
        {"Crystal Heart", {20, 8}, {70, 62, 110}, {150, 84, 232}, {140, 244, 255}},
        {"Red Oni", {24, 16}, {214, 48, 48}, {130, 20, 30}, {255, 244, 206}},
        {"Clockwork Owl", {22, 18}, {178, 116, 58}, {112, 72, 40}, {255, 224, 130}},
        {"Pixel Ghost", {28, 22}, {84, 226, 120}, {190, 255, 200}, {255, 255, 255}},
        {"Slime King", {26, 8}, {132, 220, 44}, {206, 255, 130}, {255, 255, 255}},
        {"Thunder Cloud", {25, 4}, {96, 110, 140}, {140, 156, 188}, {255, 238, 110}},
        {"Sun Guardian", {19, 6}, {255, 244, 214}, {255, 196, 72}, {110, 190, 255}},
        {"Evil Clown", {22, 14}, {255, 238, 226}, {70, 110, 240}, {255, 226, 90}},
        {"The Slaughterer", {24, 8}, {120, 8, 16}, {206, 200, 206}, {255, 96, 80}},
        {"Tidal Shark", {34, 16}, {74, 122, 158}, {226, 242, 250}, {255, 232, 110}},
    }};

    /// Where the boss hangs: from the player, and above the ground
    constexpr float kAhead = 262, kHeight = 138, kEnter = 260;
    enum Group { All, Left, Right, Bar, Aim, Beam, Segments, First = Segments + 8 };


    RGB fromHSV(float h, float sat, float v) {
        h = (h - std::floor(h)) * 6;
        float const f = h - std::floor(h), p = v * (1 - sat), q = v * (1 - sat * f), t = v * (1 - sat * (1 - f));
        std::array<float, 3> c {};
        switch (static_cast<int>(h) % 6) {
            case 0: c = {v, t, p}; break;
            case 1: c = {q, v, p}; break;
            case 2: c = {p, v, t}; break;
            case 3: c = {p, q, v}; break;
            case 4: c = {t, p, v}; break;
            default: c = {v, p, q};
        }
        auto byte = [](float x) { return static_cast<uint8_t>(std::lround(x * 255)); };
        return {byte(c[0]), byte(c[1]), byte(c[2])};
    }

    /// A boss that is put together from a number: always the same one for the same number.
    struct Born {
        enum Body { Ball, Box, Egg, Stack, Plates, Spiky, Diamond, Bodies };
        enum Side { Claws, Wings, Tentacles, Guns, Blades, Orbs, Hammers, Sides };
        enum Top { Horns, Antennae, Crown, Mohawk, Halo, Hat, Crystals, Tops };
        enum Bottom { Nothing, Legs, Flames, Saucer, Drips, Tail, Bottoms };
        enum Mouth { Teeth, Grin, Fangs, Round, Grille, Zigzag, Mouths };
        enum Eyes { Two, One, Three, Square, Slits, Hollow, EyeKinds };
        enum Pattern { Plain, Spots, Stripes, Bolts, Cracks, Belly, Patterns };
        int body, side, top, bottom, mouth, eyeKind, pattern;
        float w, h, size;  // of the body and of an eye
        Vec eye;
        RGB main, detail, eyes;
        std::string name;

        explicit Born(uint32_t seed) {
            Rng rng(seed * 0xD1342543DE82EF95ull + 0xB055);
            body = rng.below(Bodies), side = rng.below(Sides), top = rng.below(Tops), bottom = rng.below(Bottoms);
            mouth = rng.below(Mouths), eyeKind = rng.below(EyeKinds), pattern = rng.below(Patterns);
            w = 98.f + rng.below(5) * 5, h = 92.f + rng.below(5) * 5, size = 22.f + rng.below(5) * 2;
            eye = {eyeKind == One ? 0.f : 22.f + rng.below(3) * 2, 8.f + rng.below(3) * 3};
            if (eyeKind == One) size += 14;
            float const hue = rng.unit(), dark = rng.chance(0.3f) ? 0.4f : rng.range(0.7f, 0.95f);
            constexpr std::array turns {0.08f, 0.33f, 0.5f, 0.6f, 0.92f};
            float const other = hue + turns[rng.below(static_cast<int>(turns.size()))];
            main = fromHSV(hue, rng.range(0.5f, 0.9f), dark);
            detail = fromHSV(other, rng.range(0.5f, 0.95f), dark < 0.5f ? 0.95f : 0.5f);
            eyes = rng.chance(0.3f) ? RGB {255, 255, 255} : fromHSV(hue + 0.5f + rng.range(-0.12f, 0.12f), 0.55f, 1);
            constexpr std::array starts {"Kra", "Zor", "Mal", "Vex", "Gor", "Thra", "Nyx", "Bal", "Dro", "Shiv", "Ul", "Ska", "Pyr", "Omi", "Rax", "Fen"};
            constexpr std::array ends {"gor", "thul", "ix", "ador", "mok", "zar", "eth", "una", "bax", "drim", "os", "kan", "vok", "ira", "ron", "lux"};
            constexpr std::array after {"the Cruel", "the Loud", "the Endless", "of Doom", "the Hungry", "the Broken", "of the Beat", "the Furious", "the Cold", "the Watcher", "the Great", "of Bass", "the Fallen", "the Mad", "the Ancient", "the Swift"};
            name = std::string(starts[rng.below(16)]) + ends[rng.below(16)] + " " + after[rng.below(16)];
        }
    };

    void draw(Canvas& g, Born const& b) {
        int8_t const z = ZB2;
        float const x = b.w / 2, y = b.h / 2;
        auto oval = [&](Vec p, float w, float h, Role role, int order) {
            auto& o = g.disc(p, 10, role, z, order, 0);
            o.sx = w / 50, o.sy = h / 50;
        };
        auto ring = [&](Vec p, float w, float h, Role role, int order) { oval(p, w + 8, h + 8, Role::Line, order), oval(p, w, h, role, order + 1); };
        auto box = [&](float x0, float y0, float x1, float y1, Role role, int order) { g.rect(x0 - 4, y0 - 4, x1 + 4, y1 + 4, Role::Line, z, order, 0), g.rect(x0, y0, x1, y1, role, z, order + 1, 0); };
        auto spike = [&](float px, float py, float w, float h, bool up, Role role, int order) {
            g.triangle(px - w / 2, py, w / 2, h, false, !up, role, z, order, 0);
            g.triangle(px, py, w / 2, h, true, !up, role, z, order, 0);
        };
        auto thorn = [&](float px, float py, float w, float h, bool up, Role role, int order) {  // with an edge
            spike(px, py, w + 9, h + 9, up, Role::Line, order), spike(px, up ? py : py + 5, w, h, up, role, order + 1);
        };
        auto limb = [&](Vec from, Vec to, float w, Role role, int order) { g.stroke(from, to, w + 7, Role::Line, z, order, 0), g.stroke(from, to, w, role, z, order + 1, 0); };
        g.orb({0, 0}, 260, Role::Glow, z, -20, 0);

        for (float s : {-1.f, 1.f}) switch (b.side) {
            case Born::Claws:
                limb({s * (x - 12), -4}, {s * 80, -22}, 9, Role::Detail, 0);
                ring({s * 82, -24}, 22, 22, Role::Fill, 2);
                for (int k = -1; k <= 1; ++k) g.stroke({s * (82 + k * 8.f), -32}, {s * (84 + k * 12.f), -50}, 6, Role::Line, z, 1, 0);
                break;
            case Born::Wings:
                for (int k = 0; k < 4; ++k) {
                    float const a = (52.f - k * 26) * kPi / 180, l = 60.f - k * 7;
                    Vec const from {s * (x - 20), 8}, to {from.x + s * std::cos(a) * l, 8 + std::sin(a) * l};
                    limb(from, to, 12, k % 2 ? Role::Detail : Role::Fill, 0), oval(to, 18, 18, Role::Line, 0), oval(to, 12, 12, k % 2 ? Role::Detail : Role::Fill, 1);
                }
                break;
            case Born::Tentacles:
                for (int k = 0; k < 2; ++k) {
                    Vec p {s * (x - 16), -8.f - k * 20};
                    float angle = 20.f - k * 30;
                    for (int n = 0; n < 4; ++n) {
                        float const w = 17 - n * 3.2f, a = angle * kPi / 180;
                        Vec const q {p.x + s * std::cos(a) * 15, p.y + std::sin(a) * 15};
                        g.stroke(p, q, w + 6, Role::Line, z, 0, 0), g.stroke(p, q, w, Role::Detail, z, 2, 0), oval(q, w + 6, w + 6, Role::Line, 0), oval(q, w, w, Role::Detail, 2);
                        p = q, angle += k ? -24.f : 26.f;
                    }
                }
                break;
            case Born::Guns:
                box(s > 0 ? x - 6 : -x - 18, -18, s > 0 ? x + 18 : -x + 6, 10, Role::Detail, 0);
                box(s * 78 - 8, -40, s * 78 + 8, 24, Role::Fill, 0), g.rect(s * 78 - 5, -46, s * 78 + 5, -38, Role::Accent, z, 2, 0);
                break;
            case Born::Blades:
                for (int k = 0; k < 3; ++k) {
                    float const top = 34.f - k * 30;
                    g.triangle(s > 0 ? x - 14 : -x - 34, top - 20, 48, 24, s > 0, true, Role::Line, z, 0, 0);
                    g.triangle(s > 0 ? x - 12 : -x - 26, top - 15, 38, 16, s > 0, true, Role::Detail, z, 1, 0);
                }
                break;
            case Born::Orbs:
                for (int k = 0; k < 3; ++k) ring({s * (82 - std::abs(k - 1) * 9.f), 36.f - k * 36}, k == 1 ? 24.f : 16.f, k == 1 ? 24.f : 16.f, k == 1 ? Role::Accent : Role::Detail, 1);
                break;
            default:  // hammers
                limb({s * (x - 12), 2}, {s * 80, 24}, 8, Role::Detail, 0), box(s * 80 - 14, 16, s * 80 + 14, 42, Role::Fill, 2);
        }

        switch (b.bottom) {
            case Born::Legs:
                for (float s : {-1.f, 1.f}) box(s * 26 - 9, -y - 20, s * 26 + 9, -y + 8, Role::Detail, 0), box(s * 30 - 15, -y - 26, s * 30 + 15, -y - 18, Role::Fill, 0);
                break;
            case Born::Flames: for (int k = -2; k <= 2; ++k) thorn(k * 18.f, -y - 22.f + std::abs(k) * 7, 18, 34, false, k % 2 ? Role::Detail : Role::Light, 0); break;
            case Born::Saucer:
                ring({0, -y + 6}, 150, 32, Role::Detail, 8);
                for (int k = -2; k <= 2; ++k) oval({k * 26.f, -y + 5}, 9, 9, Role::Accent, 10);
                break;
            case Born::Drips: for (int k = -2; k <= 2; ++k) limb({k * 17.f, -y + 14}, {k * 17.f, -y - (k % 2 ? 18.f : 4.f)}, 8, Role::Fill, 0), oval({k * 17.f, -y - (k % 2 ? 18.f : 4.f)}, 15, 15, Role::Line, 0), oval({k * 17.f, -y - (k % 2 ? 18.f : 4.f)}, 8, 8, Role::Fill, 1); break;
            case Born::Tail: for (int k = 0; k < 4; ++k) ring({std::sin(k * 1.1f) * 13, -y + 2 - k * 10.f}, 30.f - k * 6, 24.f - k * 4, k % 2 ? Role::Detail : Role::Fill, 4 - k); break;
            default: break;
        }

        switch (b.top) {
            case Born::Horns:
                for (float s : {-1.f, 1.f}) {
                    Vec p {s * 26, y - 12};
                    for (int k = 0; k < 3; ++k) {
                        float const a = (30.f + k * 30) * kPi / 180, w = 17.f - k * 5;
                        Vec const q {p.x + s * std::cos(a) * 17, p.y + std::sin(a) * 17};
                        g.stroke(p, q, w + 6, Role::Line, z, 0, 0), g.stroke(p, q, w, Role::Detail, z, 2, 0), oval(q, w + 4, w + 4, Role::Line, 0), oval(q, w - 2, w - 2, Role::Detail, 2);
                        p = q;
                    }
                }
                break;
            case Born::Antennae: for (float s : {-1.f, 1.f}) g.stroke({s * 16, y - 10}, {s * 32, y + 24}, 5, Role::Line, z, 0, 0), ring({s * 32, y + 26}, 11, 11, Role::Accent, 1); break;
            case Born::Crown:
                box(-30, y - 8, 30, y + 4, Role::Detail, 10);
                for (int k = -1; k <= 1; ++k) thorn(k * 21.f, y + 4, 16, k ? 17.f : 25.f, true, Role::Detail, 8), oval({k * 21.f, y - 2}, 7, 7, Role::Light, 12);
                break;
            case Born::Mohawk: for (int k = -2; k <= 2; ++k) thorn(k * 11.f, y - 12.f - std::abs(k) * 3, 14, 34.f - std::abs(k) * 6, true, k % 2 ? Role::Accent : Role::Detail, 0); break;
            case Born::Halo: oval({0, y + 18}, 70, 20, Role::Line, 0), oval({0, y + 18}, 62, 13, Role::Accent, 1), oval({0, y + 18}, 44, 5, Role::Line, 2); break;
            case Born::Hat: box(-38, y - 8, 38, y - 2, Role::Detail, 10), box(-23, y, 23, y + 25, Role::Detail, 8), g.rect(-23, y + 2, 23, y + 9, Role::Light, z, 10, 0); break;
            default: for (int k = -2; k <= 2; ++k) thorn(k * 19.f, y - 14.f - std::abs(k) * 6, 15, 32.f - std::abs(k) * 5, true, Role::Accent, 0);
        }

        switch (b.body) {
            case Born::Ball: ring({0, 0}, b.w, b.h, Role::Fill, 4); break;
            case Born::Box: box(-x + 4, -y + 4, x - 4, y - 4, Role::Fill, 4); break;
            case Born::Egg: ring({0, -10}, b.w + 4, b.h - 14, Role::Fill, 4), ring({0, 12}, b.w - 16, b.h - 22, Role::Fill, 4), oval({0, -10}, b.w + 4, b.h - 14, Role::Fill, 6); break;
            case Born::Stack:
                box(-x + 14, -y, x - 14, -y + 26, Role::Detail, 2), box(-x + 2, -y + 28, x - 2, y - 2, Role::Fill, 4);
                break;
            case Born::Plates:
                g.rect(-x + 14, -y - 4, x - 14, y + 4, Role::Line, z, 4, 0), g.rect(-x - 4, -y + 14, x + 4, y - 14, Role::Line, z, 4, 0);
                g.rect(-x + 18, -y, x - 18, y, Role::Fill, z, 5, 0), g.rect(-x, -y + 18, x, y - 18, Role::Fill, z, 5, 0);
                break;
            case Born::Spiky:
                for (int k = 0; k < 12; ++k) {
                    float const a = k * 30 * kPi / 180;
                    g.stroke({std::cos(a) * (x - 10), std::sin(a) * (y - 10)}, {std::cos(a) * (x + 13), std::sin(a) * (y + 13)}, 13, Role::Line, z, 2, 0);
                    g.stroke({std::cos(a) * (x - 10), std::sin(a) * (y - 10)}, {std::cos(a) * (x + 9), std::sin(a) * (y + 9)}, 7, Role::Detail, z, 3, 0);
                }
                ring({0, 0}, b.w, b.h, Role::Fill, 4);
                break;
            default:  // diamond
                for (bool up : {true, false}) spike(0, up ? 0.f : -y - 22, b.w + 46, y + 22, up, Role::Line, 4), spike(0, up ? 0.f : -y - 14, b.w + 28, y + 14, up, Role::Fill, 5);
        }

        float const low = -y * 0.62f;  // the room for a mouth
        switch (b.pattern) {
            case Born::Spots: oval({-x * 0.5f, y * 0.62f}, 13, 13, Role::Detail, 7), oval({x * 0.42f, y * 0.7f}, 9, 9, Role::Detail, 7), oval({x * 0.62f, -y * 0.3f}, 11, 11, Role::Detail, 7), oval({-x * 0.6f, -y * 0.35f}, 8, 8, Role::Detail, 7); break;
            case Born::Stripes: for (int k = -1; k <= 1; ++k) g.rect(k * 20.f - 4, y * 0.55f, k * 20.f + 4, y * (k ? 0.72f : 0.85f), Role::Detail, z, 7, 0); break;
            case Born::Bolts: for (float s : {-1.f, 1.f}) for (float v : {-0.5f, 0.55f}) oval({s * x * 0.62f, y * v}, 8, 8, Role::Line, 7), oval({s * x * 0.62f, y * v}, 4, 4, Role::Detail, 8); break;
            case Born::Cracks: g.stroke({x * 0.2f, y * 0.8f}, {x * 0.36f, y * 0.6f}, 3, Role::Line, z, 7, 0), g.stroke({x * 0.36f, y * 0.6f}, {x * 0.28f, y * 0.48f}, 3, Role::Line, z, 7, 0), g.stroke({-x * 0.64f, -y * 0.2f}, {-x * 0.48f, -y * 0.42f}, 3, Role::Line, z, 7, 0); break;
            case Born::Belly: oval({0, low}, b.w * 0.6f, b.h * 0.3f, Role::Detail, 7); break;
            default: break;
        }

        switch (b.mouth) {
            case Born::Teeth: g.rect(-28, low - 7, 28, low + 9, Role::Line, z, 20, 0); for (int k = -2; k <= 2; ++k) g.rect(k * 10.f - 3.5f, low - 4, k * 10.f + 3.5f, low + 6, Role::Shine, z, 21, 0); break;
            case Born::Grin: for (int k = -2; k < 2; ++k) g.stroke({k * 13.f, low + k * k * 2.5f}, {(k + 1) * 13.f, low + (k + 1) * (k + 1) * 2.5f}, 6, Role::Line, z, 20, 0); break;
            case Born::Fangs: g.rect(-27, low - 1, 27, low + 7, Role::Line, z, 20, 0); for (float s : {-1.f, 1.f}) spike(s * 17, low - 11, 10, 14, false, Role::Shine, 21); break;
            case Born::Round: oval({0, low}, 30, 24, Role::Line, 20), oval({0, low - 4}, 17, 10, Role::Light, 21); break;
            case Born::Grille: g.rect(-30, low - 9, 30, low + 9, Role::Line, z, 20, 0); for (int k = -2; k <= 2; ++k) g.rect(k * 11.f - 2, low - 6, k * 11.f + 2, low + 6, Role::Accent, z, 21, 0); break;
            default: for (int k = -2; k < 2; ++k) g.stroke({k * 14.f, low + (k % 2 ? 6.f : -3.f)}, {(k + 1) * 14.f, low + (k % 2 ? -3.f : 6.f)}, 5, Role::Line, z, 20, 0);
        }

        auto brow = [&](float px, float s, float size) { g.stroke({px - s * size * 0.75f, b.eye.y + size * 0.3f}, {px + s * size * 0.75f, b.eye.y + size * 0.85f}, size * 0.3f, Role::Line, z, 24, 0); };
        if (b.eyeKind == Born::One) {
            oval({0, b.eye.y}, b.size * 1.3f, b.size * 1.2f, Role::Line, 20), oval({0, b.eye.y}, b.size * 1.1f, b.size, Role::Accent, 21);
            oval({0, b.eye.y}, b.size * 0.4f, b.size * 0.62f, Role::Line, 22), oval({-4, b.eye.y + 6}, 6, 6, Role::Shine, 23);
            for (float s : {-1.f, 1.f}) brow(s * b.size * 0.5f, s, b.size * 0.72f);
        } else for (float s : {-1.f, 1.f}) {
            Vec const p {s * b.eye.x, b.eye.y};
            switch (b.eyeKind) {
                case Born::Square:
                    g.rect(p.x - b.size * 0.6f, p.y - b.size * 0.5f, p.x + b.size * 0.6f, p.y + b.size * 0.5f, Role::Line, z, 20, 0), g.rect(p.x - b.size * 0.45f, p.y - b.size * 0.35f, p.x + b.size * 0.45f, p.y + b.size * 0.35f, Role::Accent, z, 21, 0);
                    g.rect(p.x - b.size * 0.3f, p.y - b.size * 0.2f, p.x, p.y + b.size * 0.1f, Role::Line, z, 22, 0);
                    break;
                case Born::Slits: oval(p, b.size * 1.4f, b.size * 0.8f, Role::Line, 20), oval(p, b.size * 1.15f, b.size * 0.5f, Role::Accent, 21); break;
                case Born::Hollow: oval(p, b.size * 1.35f, b.size * 1.35f, Role::Line, 20), oval(p, b.size * 0.55f, b.size * 0.55f, Role::Accent, 21); break;
                default: oval(p, b.size * 1.25f, b.size * 1.25f, Role::Line, 20), oval(p, b.size, b.size, Role::Accent, 21), oval({p.x - b.size * 0.16f, p.y}, b.size * 0.36f, b.size * 0.5f, Role::Line, 22);
            }
            brow(p.x, s, b.size);
        }
        if (b.eyeKind == Born::Three) ring({0, b.eye.y + b.size * 0.95f}, b.size * 0.55f, b.size * 0.55f, Role::Accent, 25), oval({0, b.eye.y + b.size * 0.95f}, b.size * 0.2f, b.size * 0.3f, Role::Line, 27);
    }

    // The parts of a boss, around (0, 0) and about 150 wide
    void draw(Canvas& g, Kind kind) {
        int8_t const z = ZB2;
        Vec const eye = kLooks[static_cast<size_t>(kind)].eye;
        auto oval = [&](Vec p, float w, float h, Role role, int order) {
            auto& o = g.disc(p, 10, role, z, order, 0);
            o.sx = w / 50, o.sy = h / 50;
        };
        auto glow = [&](float size) { g.orb({0, 0}, size, Role::Glow, z, -20, 0); };
        auto spike = [&](float x, float y, float w, float h, bool up, Role role, int order) {
            g.triangle(x - w / 2, y, w / 2, h, false, !up, role, z, order, 0);
            g.triangle(x, y, w / 2, h, true, !up, role, z, order, 0);
        };
        auto eyes = [&](float x, float y, float size) {
            for (float side : {-1.f, 1.f}) {
                oval({side * x, y}, size * 1.25f, size * 1.25f, Role::Line, 20);
                oval({side * x, y}, size, size, Role::Accent, 21);
                oval({side * x - size * 0.16f, y}, size * 0.4f, size * 0.55f, Role::Line, 22);
                // Angry
                g.stroke({side * (x - size * 0.75f), y + size * 0.3f}, {side * (x + size * 0.75f), y + size * 0.85f}, size * 0.34f, Role::Line, z, 23, 0);
            }
        };
        switch (kind) {
            case Kind::Pumpkin:
                glow(250);
                g.stroke({0, 50}, {10, 78}, 13, Role::Detail, z, 1, 0);
                for (float x : {-44.f, 44.f, -22.f, 22.f, 0.f}) {
                    int const order = x == 0 ? 6 : std::abs(x) > 30 ? 2 : 4;
                    oval({x, 0}, 78, 116, Role::Line, order), oval({x, 0}, 71, 109, Role::Fill, order + 1);
                }
                for (float side : {-1.f, 1.f}) spike(side * 30, 6, 38, 34, true, Role::Line, 20), spike(side * 30, 10, 26, 23, true, Role::Accent, 21);
                g.rect(-46, -32, 46, -12, Role::Line, z, 20, 0);
                g.rect(-43, -29, 43, -15, Role::Accent, z, 21, 0);
                for (int i = -2; i <= 2; ++i) spike(i * 18.f, i % 2 ? -32.f : -24.f, 14, 13, i % 2 != 0, Role::Line, 22);
                break;
            case Kind::Octopus:
                glow(260);
                for (int i = -3; i <= 3; ++i) {
                    Vec p {i * 17.f, -28};
                    float angle = -90 + i * 16.f;
                    for (int k = 0; k < 4; ++k) {
                        float const w = 19 - k * 3.6f, rad = angle * kPi / 180;
                        Vec const q {p.x + std::cos(rad) * 17, p.y + std::sin(rad) * 17};
                        g.stroke(p, q, w + 4, Role::Line, z, 1, 0), g.stroke(p, q, w, Role::Fill, z, 3, 0);
                        oval(q, w + 4, w + 4, Role::Line, 1), oval(q, w, w, Role::Fill, 3);
                        p = q, angle += i == 0 ? 0 : (i > 0 ? 24.f : -24.f);
                    }
                }
                oval({0, 18}, 122, 112, Role::Line, 6), oval({0, 18}, 114, 104, Role::Fill, 7);
                oval({-30, 48}, 15, 15, Role::Detail, 8), oval({24, 54}, 11, 11, Role::Detail, 8), oval({38, 38}, 8, 8, Role::Detail, 8);
                eyes(eye.x, eye.y, 30);
                oval({0, -20}, 22, 15, Role::Line, 20);
                break;
            case Kind::Demon:
                glow(260);
                for (float side : {-1.f, 1.f}) {
                    for (int k = 0; k < 3; ++k) {  // wings
                        Vec const a {side * 38, 12}, b {side * (88.f - k * 9), 58.f - k * 36};
                        g.stroke(a, b, 10.f - k * 2, Role::Line, z, 0, 0);
                        g.triangle(std::min(a.x, b.x), std::min(a.y, b.y) - 14, std::abs(b.x - a.x), 30, side > 0, true, Role::Detail, z, -1, 0);
                    }
                    Vec p {side * 34, 42};
                    for (int k = 0; k < 3; ++k) {  // horns
                        float const angle = (side > 0 ? 30.f + k * 32 : 150.f - k * 32) * kPi / 180;
                        Vec const q {p.x + std::cos(angle) * 19, p.y + std::sin(angle) * 19};
                        g.stroke(p, q, 19.f - k * 5.5f, Role::Line, z, 1, 0), oval(q, 17.f - k * 5.5f, 17.f - k * 5.5f, Role::Line, 1);
                        p = q;
                    }
                }
                oval({0, 0}, 112, 116, Role::Line, 4), oval({0, 0}, 103, 107, Role::Fill, 5);
                eyes(eye.x, eye.y, 27);
                g.rect(-32, -38, 32, -20, Role::Line, z, 20, 0);
                for (int i = -2; i <= 2; ++i) spike(i * 12.f, -33, 11, 12, false, Role::Light, 21);
                break;
            case Kind::Snowman:
                glow(260);
                for (float side : {-1.f, 1.f}) {
                    g.stroke({side * 42, -8}, {side * 84, 22}, 6, Role::Detail, z, 0, 0);
                    g.stroke({side * 70, 12}, {side * 76, 34}, 4, Role::Detail, z, 0, 0);
                }
                oval({0, -34}, 124, 88, Role::Line, 1), oval({0, -34}, 117, 81, Role::Fill, 2);
                oval({0, 24}, 92, 86, Role::Line, 3), oval({0, 24}, 85, 79, Role::Fill, 4);
                g.rect(-40, -14, 40, -2, Role::Light, z, 8, 0);
                g.rect(14, -44, 27, -8, Role::Light, z, 8, 0);
                g.rect(-46, 56, 46, 64, Role::Line, z, 9, 0), g.rect(-29, 62, 29, 92, Role::Line, z, 9, 0), g.rect(-29, 66, 29, 74, Role::Light, z, 10, 0);
                eyes(eye.x, eye.y, 19);
                g.triangle(-36, 14, 36, 11, false, false, Role::Light, z, 24, 0);
                for (int i = -2; i <= 2; ++i) oval({i * 9.f, 6.f + std::abs(i) * 2.5f}, 6, 6, Role::Line, 20);
                break;
            case Kind::Cube:
                glow(250);
                for (float side : {-1.f, 1.f}) for (float y : {-62.f, 62.f}) g.rect(side * 62 - 11, y - 11, side * 62 + 11, y + 11, Role::Line, z, 0, 0), g.rect(side * 62 - 7, y - 7, side * 62 + 7, y + 7, Role::Detail, z, 1, 0);
                g.rect(-57, -57, 57, 57, Role::Line, z, 2, 0), g.rect(-52, -52, 52, 52, Role::Fill, z, 3, 0), g.rect(-42, -42, 42, 42, Role::Detail, z, 4, 0);
                for (float side : {-1.f, 1.f}) g.rect(side * eye.x - 15, eye.y - 13, side * eye.x + 15, eye.y + 13, Role::Line, z, 20, 0), g.rect(side * eye.x - 11, eye.y - 9, side * eye.x + 11, eye.y + 9, Role::Accent, z, 21, 0),
                    g.rect(side * eye.x - 9, eye.y - 4, side * eye.x - 1, eye.y + 4, Role::Line, z, 22, 0);
                g.stroke({-44, 34}, {-10, 22}, 8, Role::Line, z, 23, 0), g.stroke({44, 34}, {10, 22}, 8, Role::Line, z, 23, 0);
                g.rect(-32, -33, 32, -19, Role::Line, z, 20, 0);
                for (int i = -2; i <= 2; ++i) g.rect(i * 12.f - 4, -30, i * 12.f + 4, -22, Role::Accent, z, 21, 0);
                break;
            case Kind::Spirit:
                glow(300), glow(190);
                for (int i = 0; i < 10; ++i) {  // rays
                    float const a = i * 36 * kPi / 180;
                    g.stroke({std::cos(a) * 62, 4 + std::sin(a) * 62}, {std::cos(a) * (i % 2 ? 78.f : 90.f), 4 + std::sin(a) * (i % 2 ? 78.f : 90.f)}, 7, Role::Fill, z, 1, 0);
                }
                oval({0, 4}, 112, 112, Role::Detail, 2), oval({0, 4}, 100, 100, Role::Fill, 3);
                eyes(eye.x, eye.y, 24);
                oval({0, -22}, 30, 22, Role::Detail, 20);
                break;
            case Kind::Monolith:
                glow(230);
                g.ring({0, 0}, 160, Role::Detail, z, 0, 0);
                oval({0, 0}, 122, 122, Role::Line, 2), oval({0, 0}, 115, 115, Role::Fill, 3);
                for (float side : {-1.f, 1.f}) oval({side * eye.x, eye.y}, 22, 22, Role::Line, 20), oval({side * eye.x, eye.y}, 12, 12, Role::Accent, 21);
                g.stroke({-38, 26}, {-12, 18}, 6, Role::Line, z, 22, 0), g.stroke({38, 26}, {12, 18}, 6, Role::Line, z, 22, 0);
                g.rect(-20, -28, 20, -23, Role::Line, z, 20, 0);
                break;
            case Kind::Skull:
                glow(260);
                for (float side : {-1.f, 1.f}) g.stroke({side * 70, -46}, {-side * 70, -70}, 13, Role::Detail, z, 0, 0), oval({side * 74, -46}, 20, 20, Role::Detail, 0), oval({side * 74, -70}, 20, 20, Role::Detail, 0);
                oval({0, 16}, 126, 110, Role::Detail, 2), g.rect(-38, -56, 38, -20, Role::Detail, z, 2, 0);
                oval({0, 16}, 116, 100, Role::Fill, 3), g.rect(-33, -51, 33, -20, Role::Fill, z, 3, 0);
                for (float side : {-1.f, 1.f}) oval({side * eye.x, eye.y}, 40, 38, Role::Line, 20), oval({side * eye.x, eye.y}, 22, 22, Role::Accent, 21);
                g.stroke({-50, 34}, {-10, 20}, 8, Role::Detail, z, 23, 0), g.stroke({50, 34}, {10, 20}, 8, Role::Detail, z, 23, 0);
                spike(0, -20, 14, 15, true, Role::Line, 20);
                for (int i = -2; i <= 2; ++i) g.rect(i * 13.f - 1.5f, -51, i * 13.f + 1.5f, -32, Role::Detail, z, 20, 0);
                break;
            case Kind::Phoenix:
                glow(290);
                for (float side : {-1.f, 1.f}) for (int k = 0; k < 5; ++k) {  // wings
                    float const a = (64.f - k * 27) * kPi / 180, l = 72.f - std::abs(k - 1) * 7;
                    Vec const from {side * 18, 4}, to {side * (18 + std::cos(a) * l), 4 + std::sin(a) * l};
                    g.stroke(from, to, 19, Role::Line, z, 0, 0), oval(to, 19, 19, Role::Line, 0);
                    g.stroke(from, to, 13, k % 2 ? Role::Detail : Role::Fill, z, 1, 0), oval(to, 13, 13, k % 2 ? Role::Detail : Role::Fill, 1);
                }
                for (int k = -1; k <= 1; ++k) spike(k * 15.f, -78.f + std::abs(k) * 12, 18, 46, false, k ? Role::Detail : Role::Fill, 1), spike(k * 11.f, 46, 14, 34.f - std::abs(k) * 10, true, k ? Role::Detail : Role::Fill, 1);
                oval({0, -14}, 64, 82, Role::Line, 4), oval({0, -14}, 57, 75, Role::Fill, 5), oval({0, 22}, 66, 60, Role::Line, 6), oval({0, 22}, 59, 53, Role::Fill, 7);
                oval({0, -22}, 34, 44, Role::Detail, 6);
                eyes(eye.x, eye.y, 19);
                spike(0, -4, 20, 22, false, Role::Line, 24), spike(0, 2, 12, 14, false, Role::Detail, 25);
                break;
            case Kind::Golem:
                glow(250);
                for (float side : {-1.f, 1.f}) {
                    g.stroke({side * 52, 8}, {side * 80, -22}, 26, Role::Line, z, 0, 0), g.stroke({side * 52, 8}, {side * 78, -20}, 18, Role::Detail, z, 1, 0);
                    g.rect(side * 82 - 17, -54, side * 82 + 17, -20, Role::Line, z, 2, 0), g.rect(side * 82 - 13, -50, side * 82 + 13, -24, Role::Fill, z, 3, 0);
                    spike(side * 46, 24, 26, 48, true, Role::Line, 0), spike(side * 46, 28, 17, 36, true, Role::Accent, 1);
                }
                g.rect(-54, -56, 54, 8, Role::Line, z, 4, 0), g.rect(-49, -51, 49, 4, Role::Detail, z, 5, 0);
                g.rect(-42, -2, 42, 54, Role::Line, z, 6, 0), g.rect(-37, 3, 37, 49, Role::Fill, z, 7, 0);
                for (int k = -1; k <= 1; ++k) spike(k * 24.f, 52, 24, k ? 22.f : 34.f, true, Role::Line, 5), spike(k * 24.f, 52, 16, k ? 15.f : 26.f, true, Role::Accent, 6);
                g.stroke({-34, -14}, {-10, -42}, 4, Role::Accent, z, 8, 0), g.stroke({-10, -42}, {12, -24}, 4, Role::Accent, z, 8, 0), g.stroke({12, -24}, {34, -46}, 4, Role::Accent, z, 8, 0);
                eyes(eye.x, eye.y, 20);
                break;
            case Kind::Alien:
                glow(260);
                for (float side : {-1.f, 1.f}) g.stroke({side * 20, 44}, {side * 40, 78}, 5, Role::Line, z, 0, 0), oval({side * 40, 80}, 17, 17, Role::Line, 0), oval({side * 40, 80}, 11, 11, Role::Light, 1);
                oval({0, 14}, 104, 92, Role::Line, 2), oval({0, 14}, 96, 84, Role::Fill, 3);
                oval({0, -42}, 172, 46, Role::Line, 5), oval({0, -42}, 164, 38, Role::Detail, 6);  // its saucer
                for (int i = -3; i <= 3; ++i) oval({i * 22.f, -43.f - std::abs(i) * -1.5f}, 10, 10, Role::Light, 7);
                for (float side : {-1.f, 1.f}) oval({side * eye.x, eye.y}, 36, 42, Role::Line, 20), oval({side * eye.x, eye.y}, 30, 36, Role::Accent, 21), oval({side * eye.x - 6, eye.y + 8}, 9, 9, Role::Shine, 22);
                break;
            case Kind::Treant:
                glow(240);
                for (auto [x, y, size] : {std::array {-50.f, 54.f, 62.f}, {50.f, 54.f, 62.f}, {0.f, 72.f, 76.f}, {-26.f, 44.f, 52.f}, {26.f, 44.f, 52.f}}) oval({x, y}, size + 8, size + 8, Role::Line, 1), oval({x, y}, size, size, Role::Detail, 2);
                for (float side : {-1.f, 1.f}) g.stroke({side * 34, 4}, {side * 78, 18}, 12, Role::Line, z, 0, 0), g.stroke({side * 64, 14}, {side * 78, 40}, 7, Role::Line, z, 0, 0), spike(side * 38, -72, 34, 34, true, Role::Line, 2);
                g.rect(-44, -70, 44, 36, Role::Line, z, 3, 0), g.rect(-39, -66, 39, 32, Role::Fill, z, 4, 0);
                for (float x : {-31.f, 31.f, 4.f}) g.rect(x - 1.5f, -62, x + 1.5f, x == 4 ? -50.f : -26.f, Role::Line, z, 5, 0);
                eyes(eye.x, eye.y, 21);
                oval({0, -32}, 34, 24, Role::Line, 20);
                for (int i = -1; i <= 1; ++i) spike(i * 9.f, -29, 8, 9, false, Role::Accent, 21);
                break;
            case Kind::Drone:
                glow(260);
                for (float side : {-1.f, 1.f}) {
                    g.stroke({side * 40, 14}, {side * 76, 34}, 9, Role::Line, z, 0, 0), g.rect(side * 78 - 3, 30, side * 78 + 3, 50, Role::Line, z, 0, 0);
                    oval({side * 78, 52}, 62, 10, Role::Detail, 1), g.stroke({side * 38, -20}, {side * 62, -48}, 8, Role::Line, z, 0, 0), g.rect(side * 62 - 13, -56, side * 62 + 13, -46, Role::Detail, z, 1, 0);
                }
                g.rect(-62, -22, 62, 30, Role::Line, z, 2, 0), g.rect(-46, -42, 46, 46, Role::Line, z, 2, 0);
                g.rect(-57, -17, 57, 25, Role::Fill, z, 3, 0), g.rect(-41, -37, 41, 41, Role::Fill, z, 3, 0);
                g.rect(-50, eye.y - 13, 50, eye.y + 13, Role::Line, z, 20, 0);
                for (float side : {-1.f, 1.f}) g.rect(side * eye.x - 14, eye.y - 7, side * eye.x + 14, eye.y + 7, Role::Accent, z, 21, 0);
                for (int i = -3; i <= 3; ++i) g.stroke({i * 12.f - 4, -35}, {i * 12.f + 4, -24}, 5, Role::Detail, z, 5, 0);  // warning lines
                g.rect(-28, 27, 28, 32, Role::Detail, z, 5, 0);
                break;
            case Kind::Furnace:
                glow(250);
                for (float side : {-1.f, 1.f}) {
                    g.rect(side * 36 - 14, 50, side * 36 + 14, 88, Role::Line, z, 0, 0), g.rect(side * 36 - 10, 50, side * 36 + 10, 84, Role::Detail, z, 1, 0), g.rect(side * 36 - 18, 82, side * 36 + 18, 92, Role::Line, z, 2, 0);
                    g.stroke({side * 56, 8}, {side * 84, 0}, 16, Role::Line, z, 0, 0), oval({side * 86, -2}, 34, 34, Role::Line, 1), oval({side * 86, -2}, 24, 24, Role::Detail, 2), oval({side * 86, -2}, 9, 9, Role::Line, 3);
                }
                g.rect(-62, -64, 62, 58, Role::Line, z, 3, 0), g.rect(-57, -59, 57, 53, Role::Fill, z, 4, 0);
                eyes(eye.x, eye.y, 26);
                g.rect(-42, -50, 42, 2, Role::Line, z, 20, 0), g.rect(-37, -45, 37, -3, Role::Accent, z, 21, 0);
                for (int i = -1; i <= 1; ++i) spike(i * 22.f, -45, 22, i ? 22.f : 32.f, true, Role::Light, 22);
                for (int i = -2; i <= 2; ++i) g.rect(i * 15.f - 2, -47, i * 15.f + 2, -1, Role::Line, z, 23, 0);
                for (float x : {-50.f, 50.f}) for (float y : {-52.f, 46.f}) oval({x, y}, 7, 7, Role::Line, 5);
                break;
            case Kind::Cupcake:
                glow(250);
                for (int i = 0; i < 7; ++i) {  // paper
                    float const x = -42 + i * 14.f;
                    g.stroke({x * 1.15f, -20}, {x * 0.85f, -72}, 17, Role::Line, z, 1, 0);
                }
                for (int i = 0; i < 7; ++i) {
                    float const x = -42 + i * 14.f;
                    g.stroke({x * 1.12f, -22}, {x * 0.85f, -68}, 11, i % 2 ? Role::Accent : Role::Detail, z, 2, 0);
                }
                for (auto [y, w] : {std::array {-6.f, 136.f}, {24.f, 106.f}, {50.f, 68.f}}) oval({0, y}, w + 9, 49, Role::Line, 3);
                for (auto [y, w] : {std::array {-6.f, 136.f}, {24.f, 106.f}, {50.f, 68.f}}) oval({0, y}, w, 40, Role::Fill, 4);
                oval({0, 76}, 30, 30, Role::Line, 4), oval({0, 76}, 23, 23, Role::Light, 5), g.stroke({2, 86}, {12, 100}, 4, Role::Line, z, 4, 0);
                for (auto [x, y, a] : {std::array {-40.f, 24.f, 1.f}, {36.f, 28.f, -1.f}, {0.f, 34.f, 1.f}, {-52.f, -8.f, -1.f}, {54.f, -6.f, 1.f}, {-14.f, 56.f, 1.f}, {16.f, 52.f, -1.f}}) g.stroke({x - 4, y - 3 * a}, {x + 4, y + 3 * a}, 4, Role::Detail, z, 6, 0);
                eyes(eye.x, eye.y, 24);
                break;
            case Kind::Pharaoh:
                glow(260);
                spike(0, -64, 168, 122, true, Role::Line, 1);  // the cloth
                for (int i = 0; i < 4; ++i) g.rect(-72.f + i * 14, -60.f + i * 22, 72.f - i * 14, -49.f + i * 22, i % 2 ? Role::Fill : Role::Detail, z, 2, 0);
                oval({0, 4}, 88, 104, Role::Line, 3), oval({0, 4}, 80, 96, Role::Fill, 4);
                g.rect(-42, 32, 42, 47, Role::Line, z, 8, 0), g.rect(-39, 35, 39, 44, Role::Detail, z, 9, 0);
                g.stroke({0, 44}, {0, 68}, 11, Role::Line, z, 9, 0), g.stroke({0, 44}, {0, 66}, 6, Role::Fill, z, 10, 0), oval({0, 70}, 18, 18, Role::Line, 9), oval({0, 70}, 11, 11, Role::Light, 10);
                eyes(eye.x, eye.y, 21);
                for (float side : {-1.f, 1.f}) g.stroke({side * 30, eye.y - 4}, {side * 40, eye.y - 14}, 4, Role::Line, z, 24, 0);
                g.rect(-14, -24, 14, -19, Role::Line, z, 20, 0);
                g.rect(-9, -78, 9, -42, Role::Line, z, 20, 0);
                for (int i = 0; i < 3; ++i) g.rect(-6, -74.f + i * 11, 6, -68.f + i * 11, Role::Detail, z, 21, 0);
                break;
            case Kind::Eye:
                glow(250);
                for (int i = 0; i < 12; ++i) {  // lashes
                    float const a = i * 30 * kPi / 180, l = i % 3 ? 82.f : 96.f;
                    g.stroke({std::cos(a) * 60, eye.y + std::sin(a) * 60}, {std::cos(a) * l, eye.y + std::sin(a) * l}, 6, i % 2 ? Role::Detail : Role::Fill, z, 0, 0);
                }
                oval({0, eye.y}, 132, 132, Role::Fill, 2), oval({0, eye.y}, 122, 122, Role::Line, 3);
                oval({0, eye.y}, 106, 78, Role::Accent, 4);
                oval({0, eye.y}, 60, 60, Role::Line, 20), oval({0, eye.y}, 46, 46, Role::Detail, 21), oval({0, eye.y}, 28, 28, Role::Line, 22), oval({-9, eye.y + 10}, 11, 11, Role::Shine, 23);
                break;
            case Kind::Door:
                glow(240);
                g.rect(-56, -78, 56, 78, Role::Line, z, 1, 0), g.rect(-51, -78, 51, 73, Role::Fill, z, 2, 0);
                g.rect(-37, -78, 37, 59, Role::Line, z, 3, 0);
                for (int i = 0; i < 3; ++i) g.rect(-30.f + i * 8, -78, 30.f - i * 8, 50.f - i * 13, i % 2 ? Role::Line : Role::Detail, z, 4 + i, 0);
                for (float side : {-1.f, 1.f}) {  // hands around the frame
                    for (int k = 0; k < 3; ++k) g.stroke({side * 34, -20.f - k * 9}, {side * 70, -14.f - k * 11}, 6, Role::Line, z, 24, 0);
                    oval({side * eye.x, eye.y}, 25, 25, Role::Line, 20), oval({side * eye.x, eye.y}, 17, 17, Role::Accent, 21);
                }
                g.rect(-24, -6, 24, 4, Role::Accent, z, 21, 0);
                for (int i = -2; i <= 2; ++i) g.rect(i * 9.f - 1, -6, i * 9.f + 1, 4, Role::Line, z, 22, 0);
                for (float y : {-46.f, 14.f, 62.f}) g.rect(-66, y, -40, y + 5, Role::Fill, z, 25, 0), g.rect(44, y - 16, 72, y - 11, Role::Detail, z, 25, 0);  // glitches
                break;
            case Kind::Rings:
                glow(260);
                for (int i = 0; i < 12; ++i) {  // teeth of a gear
                    float const a = i * 30 * kPi / 180;
                    g.stroke({std::cos(a) * 58, std::sin(a) * 58}, {std::cos(a) * 80, std::sin(a) * 80}, 19, Role::Line, z, 0, 0);
                    g.stroke({std::cos(a) * 58, std::sin(a) * 58}, {std::cos(a) * 76, std::sin(a) * 76}, 12, Role::Detail, z, 1, 0);
                }
                for (int i = 0; i < 9; ++i) oval({0, 0}, 140.f - i * 14, 140.f - i * 14, i % 3 == 0 ? Role::Line : i % 3 == 1 ? Role::Fill : Role::Detail, 2 + i);
                eyes(eye.x, eye.y, 34);
                g.rect(-26, -34, 26, -22, Role::Line, z, 20, 0);
                for (int i = -1; i <= 1; ++i) spike(i * 15.f, -24, 12, 9, false, Role::Accent, 21);
                break;
            case Kind::Heart:
                glow(250);
                g.heart({0, 0}, 160, Role::Line, z, 1, 0), g.heart({0, 1}, 142, Role::Fill, z, 2, 0);
                g.rect(-62, 22, -50, 34, Role::Shine, z, 3, 0);
                for (int i = 0; i < 4; ++i) g.stroke({i % 2 ? 8.f : -7.f, 46.f - i * 22}, {i % 2 ? -7.f : 8.f, 24.f - i * 22}, 5, Role::Line, z, 4, 0);  // the crack
                eyes(eye.x, eye.y, 30);
                for (int i = -1; i <= 1; ++i) spike(i * 13.f, -20, 12, 10, false, Role::Line, 20);
                break;
            case Kind::Tiki:
                glow(250);
                for (int i = -3; i <= 3; ++i) {  // feathers
                    float const a = (90 - i * 21) * kPi / 180, l = 92.f - std::abs(i) * 6;
                    Vec const from {std::cos(a) * 40, 14 + std::sin(a) * 30}, to {std::cos(a) * l, 14 + std::sin(a) * (l - 10)};
                    g.stroke(from, to, 18, Role::Line, z, 0, 0), oval(to, 18, 18, Role::Line, 0), g.stroke(from, to, 11, i % 2 ? Role::Detail : Role::Light, z, 1, 0), oval(to, 11, 11, i % 2 ? Role::Detail : Role::Light, 1);
                }
                g.rect(-46, -72, 46, 52, Role::Line, z, 2, 0), g.rect(-41, -67, 41, 47, Role::Fill, z, 3, 0);
                for (float side : {-1.f, 1.f}) oval({side * 52, 0}, 24, 46, Role::Line, 1), oval({side * 52, 0}, 15, 36, Role::Detail, 2), g.rect(side * 33 - 5, -22, side * 33 + 5, -8, Role::Detail, z, 5, 0);
                g.rect(-41, 34, 41, 40, Role::Detail, z, 4, 0);
                spike(0, -16, 22, 34, true, Role::Line, 20), spike(0, -13, 13, 22, true, Role::Detail, 21);
                g.rect(-32, -56, 32, -26, Role::Line, z, 20, 0);
                for (int i = -2; i <= 2; ++i) g.rect(i * 12.f - 4.5f, -40, i * 12.f + 4.5f, -29, Role::Accent, z, 21, 0), g.rect(i * 12.f - 4.5f, -53, i * 12.f + 4.5f, -43, Role::Accent, z, 21, 0);
                eyes(eye.x, eye.y, 26);
                break;
            case Kind::Knight:
                glow(250);
                g.stroke({-74, -66}, {-74, 40}, 11, Role::Line, z, 0, 0), g.stroke({-74, -32}, {-74, 42}, 6, Role::Shine, z, 1, 0), g.rect(-90, -42, -58, -34, Role::Line, z, 1, 0), spike(-74, 38, 13, 17, true, Role::Line, 0);  // a sword
                oval({76, -14}, 56, 70, Role::Line, 0), oval({76, -14}, 46, 60, Role::Detail, 1), g.rect(72, -40, 80, 12, Role::Fill, z, 2, 0), g.rect(58, -18, 94, -10, Role::Fill, z, 2, 0);
                for (int i = 0; i < 4; ++i) oval({i * 9.f - 4, 66.f + i * 7 - i * i * 2.4f}, 32.f - i * 5, 26.f - i * 4, Role::Light, 1);  // the plume
                oval({0, 4}, 100, 112, Role::Line, 2), g.rect(-50, -64, 50, 4, Role::Line, z, 2, 0);
                oval({0, 4}, 91, 103, Role::Fill, 3), g.rect(-45, -59, 45, 4, Role::Fill, z, 3, 0);
                g.rect(-5, -59, 5, 54, Role::Detail, z, 5, 0);
                g.rect(-43, eye.y - 11, 43, eye.y + 11, Role::Line, z, 20, 0);
                for (float side : {-1.f, 1.f}) g.rect(side * eye.x - 10, eye.y - 5, side * eye.x + 10, eye.y + 5, Role::Accent, z, 21, 0), g.stroke({side * 8, eye.y + 13}, {side * 42, eye.y + 22}, 7, Role::Line, z, 22, 0);
                for (int i = 0; i < 3; ++i) for (float side : {-1.f, 1.f}) g.rect(side * 24 - 11, -20.f - i * 12, side * 24 + 11, -15.f - i * 12, Role::Line, z, 20, 0);
                break;
            case Kind::Geode:
                glow(280);
                for (int i = 0; i < 11; ++i) {  // crystals all around
                    float const a = (i * 360.f / 11 + 8) * kPi / 180, l = i % 2 ? 94.f : 80.f;
                    for (auto [w, reach, role, o] : {std::tuple {22.f, l, Role::Line, 0}, {13.f, l - 5, i % 3 ? Role::Detail : Role::Accent, 1}}) g.stroke({std::cos(a) * 40, std::sin(a) * 40}, {std::cos(a) * (reach - 12), std::sin(a) * (reach - 12)}, w, role, z, o, 0), g.stroke({std::cos(a) * 60, std::sin(a) * 60}, {std::cos(a) * reach, std::sin(a) * reach}, w * 0.5f, role, z, o, 0);
                }
                oval({0, 0}, 122, 116, Role::Line, 3), oval({0, 0}, 112, 106, Role::Fill, 4), oval({0, 0}, 84, 78, Role::Line, 5), oval({0, 0}, 76, 70, Role::Detail, 6);
                for (int i = 0; i < 7; ++i) spike(-30.f + i * 10, i % 2 ? -32.f : -28.f, 11, 14, true, Role::Accent, 7);
                eyes(eye.x, eye.y, 24);
                g.stroke({-16, -14}, {0, -19}, 5, Role::Line, z, 20, 0), g.stroke({16, -14}, {0, -19}, 5, Role::Line, z, 20, 0);
                break;
            case Kind::Oni:
                glow(250);
                for (int i = -4; i <= 4; ++i) spike(i * 15.f, 18.f - std::abs(i) * 5, 28, 62.f - std::abs(i) * 5, true, Role::Line, 0);  // wild hair
                for (float side : {-1.f, 1.f}) {
                    spike(side * 28, 46, 21, 46, true, Role::Line, 5), spike(side * 28, 46, 12, 35, true, Role::Accent, 6);
                    g.stroke({side * 52, 10}, {side * 78, 22}, 12, Role::Line, z, 1, 0), spike(side * 80, 12, 16, 22, true, Role::Line, 1);
                }
                oval({0, 4}, 118, 110, Role::Line, 2), g.rect(-36, -64, 36, -20, Role::Line, z, 2, 0), oval({0, 4}, 109, 101, Role::Fill, 3), g.rect(-31, -59, 31, -20, Role::Fill, z, 3, 0);
                for (float side : {-1.f, 1.f}) oval({side * 37, -12}, 22, 17, Role::Detail, 4), g.stroke({side * 8, 32}, {side * 20, 42}, 4, Role::Detail, z, 5, 0);
                oval({0, -4}, 25, 17, Role::Detail, 20);
                g.rect(-33, -42, 33, -20, Role::Line, z, 20, 0);
                for (int i = -2; i <= 2; ++i) g.rect(i * 12.f - 4.5f, -38, i * 12.f + 4.5f, -24, Role::Accent, z, 21, 0);
                for (float side : {-1.f, 1.f}) spike(side * 25, -27, 13, 24, true, Role::Line, 22), spike(side * 25, -26, 8, 18, true, Role::Accent, 23);
                eyes(eye.x, eye.y, 25);
                break;
            case Kind::Owl:
                glow(250);
                for (float side : {-1.f, 1.f}) {
                    for (int k = 0; k < 4; ++k) {  // wings of metal
                        Vec const from {side * 44, 22.f - k * 15}, to {side * (90.f - k * 7), 10.f - k * 21};
                        g.stroke(from, to, 17, Role::Line, z, k, 0), g.stroke(from, to, 10, k % 2 ? Role::Detail : Role::Fill, z, k + 1, 0);
                    }
                    spike(side * 34, 44, 28, 34, true, Role::Line, 5), spike(side * 34, 44, 17, 24, true, Role::Detail, 6);
                    for (int k = -1; k <= 1; ++k) g.stroke({side * 22, -62}, {side * 22 + k * 9.f, -78}, 5, Role::Line, z, 4, 0);
                }
                oval({0, -8}, 106, 124, Role::Line, 6), oval({0, -8}, 97, 115, Role::Fill, 7);
                for (int row = 0; row < 3; ++row) for (int i = 0; i < 4 - row; ++i) oval({(i - (3 - row) / 2.f) * 18, -24.f - row * 13}, 15, 12, Role::Detail, 8);  // plates
                for (float side : {-1.f, 1.f}) {
                    for (int i = 0; i < 8; ++i) g.stroke({side * eye.x + std::cos(i * kPi / 4) * 15, eye.y + std::sin(i * kPi / 4) * 15}, {side * eye.x + std::cos(i * kPi / 4) * 26, eye.y + std::sin(i * kPi / 4) * 26}, 7, Role::Line, z, 9, 0);
                    oval({side * eye.x, eye.y}, 42, 42, Role::Line, 10), oval({side * eye.x, eye.y}, 35, 35, Role::Detail, 11);
                }
                eyes(eye.x, eye.y, 22);
                spike(0, -14, 19, 24, false, Role::Line, 24), spike(0, -8, 10, 14, false, Role::Accent, 25);
                break;
            case Kind::Ghost: {
                glow(260);
                constexpr float u = 10;
                constexpr std::array<float, 12> half {2, 4, 5, 6, 6, 7, 7, 7, 7, 7, 7, 7};
                for (int i = 0; i < 12; ++i) {  // made of large pixels
                    float const y = 66.f - i * u;
                    g.rect(-half[i] * u - 6, y - 6, half[i] * u + 6, y + u + 6, Role::Line, z, 1, 0), g.rect(-half[i] * u, y, half[i] * u, y + u + 0.2f, Role::Fill, z, 2, 0);
                }
                for (int i = 0; i < 4; ++i) g.rect(-70.f + i * 40, -66, -50.f + i * 40, -43, Role::Line, z, 1, 0), g.rect(-65.f + i * 40, -61, -55.f + i * 40, -43, Role::Fill, z, 2, 0);
                g.rect(-60, 6, -50, 36, Role::Detail, z, 3, 0), g.rect(-50, 36, -40, 46, Role::Detail, z, 3, 0);
                for (float side : {-1.f, 1.f}) {
                    g.rect(side * eye.x - 16, eye.y - 18, side * eye.x + 16, eye.y + 18, Role::Line, z, 20, 0), g.rect(side * eye.x - 12, eye.y - 14, side * eye.x + 12, eye.y + 14, Role::Accent, z, 21, 0);
                    g.rect(side * eye.x - 12, eye.y - 8, side * eye.x, eye.y + 4, Role::Line, z, 22, 0), g.stroke({side * 10, eye.y + 14}, {side * 44, eye.y + 26}, 8, Role::Line, z, 23, 0);
                }
                for (int i = -2; i <= 2; ++i) g.rect(i * 10.f - 5, i % 2 ? -28.f : -20.f, i * 10.f + 5, i % 2 ? -18.f : -10.f, Role::Line, z, 20, 0);
                break;
            }
            case Kind::Slime:
                glow(270);
                for (float side : {-1.f, 1.f}) g.stroke({side * 46, -14}, {side * 80, 8}, 22, Role::Line, z, 0, 0), g.stroke({side * 46, -14}, {side * 80, 8}, 14, Role::Fill, z, 3, 0), oval({side * 82, 10}, 31, 31, Role::Line, 0), oval({side * 82, 10}, 22, 22, Role::Fill, 3);
                for (auto [x, y, w, h] : {std::array {0.f, 12.f, 112.f, 104.f}, {0.f, -38.f, 152.f, 62.f}, {-34.f, -56.f, 58.f, 36.f}, {38.f, -58.f, 52.f, 32.f}}) oval({x, y}, w + 9, h + 9, Role::Line, 1), oval({x, y}, w, h, Role::Fill, 2);
                for (auto [x, y, size] : {std::array {-32.f, 46.f, 15.f}, {36.f, 36.f, 10.f}, {52.f, -34.f, 15.f}, {-54.f, -42.f, 12.f}, {16.f, 56.f, 8.f}}) oval({x, y}, size, size, Role::Detail, 5);
                for (int k = -1; k <= 1; ++k) spike(k * 18.f, 60.f - std::abs(k) * 4, 17, k ? 18.f : 27.f, true, Role::Line, 5), spike(k * 18.f, 60.f - std::abs(k) * 4, 10, k ? 12.f : 19.f, true, Role::Light, 6);  // a crown
                eyes(eye.x, eye.y, 28);
                oval({0, -24}, 52, 26, Role::Line, 20), oval({0, -30}, 30, 10, Role::Light, 21);
                for (float side : {-1.f, 1.f}) spike(side * 15, -23, 9, 10, false, Role::Accent, 22);
                break;
            case Kind::Cloud:
                glow(280);
                for (auto [x, y] : {std::pair {-42.f, -38.f}, {4.f, -44.f}, {46.f, -38.f}}) for (auto [w, role, o] : {std::tuple {13.f, Role::Line, 0}, {7.f, Role::Accent, 1}}) g.stroke({x, y}, {x - 12, y - 20}, w, role, z, o, 0), g.stroke({x - 14, y - 18}, {x + 4, y - 22}, w * 0.8f, role, z, o, 0), g.stroke({x + 3, y - 20}, {x - 8, y - 42}, w * 0.8f, role, z, o, 0);
                for (float extra : {9.f, 0.f}) for (auto [x, y, size] : {std::array {-56.f, -8.f, 62.f}, {56.f, -8.f, 62.f}, {-30.f, 26.f, 74.f}, {32.f, 28.f, 68.f}, {0.f, 40.f, 70.f}, {0.f, -12.f, 92.f}, {-30.f, -24.f, 56.f}, {30.f, -24.f, 56.f}}) oval({x, y}, size + extra, size + extra, extra > 0 ? Role::Line : Role::Fill, extra > 0 ? 2 : 3);
                for (auto [x, y, size] : {std::array {-36.f, 40.f, 34.f}, {8.f, 56.f, 28.f}, {46.f, 36.f, 24.f}}) oval({x, y}, size, size * 0.8f, Role::Detail, 4);
                eyes(eye.x, eye.y, 28);
                g.rect(-25, -36, 25, -18, Role::Line, z, 20, 0);
                for (int i = -2; i <= 2; ++i) spike(i * 10.f, -29, 9, 10, false, Role::Accent, 21);
                break;
            case Kind::Angel:
                glow(300), glow(180);
                for (float side : {-1.f, 1.f}) for (int k = 0; k < 4; ++k) {  // wings
                    float const a = (44.f - k * 24) * kPi / 180, l = 66.f - k * 8;
                    Vec const from {side * 34, 6}, to {side * (34 + std::cos(a) * l), 6 + std::sin(a) * l};
                    g.stroke(from, to, 21, Role::Line, z, 0, 0), oval(to, 21, 21, Role::Line, 0), g.stroke(from, to, 13, k % 2 ? Role::Detail : Role::Fill, z, 1, 0), oval(to, 13, 13, k % 2 ? Role::Detail : Role::Fill, 1);
                }
                for (int i = 0; i < 12; ++i) g.stroke({std::cos(i * kPi / 6) * 48, std::sin(i * kPi / 6) * 48}, {std::cos(i * kPi / 6) * 70, std::sin(i * kPi / 6) * 70}, i % 2 ? 9.f : 14.f, Role::Detail, z, 2, 0);
                oval({0, 0}, 108, 108, Role::Line, 3), oval({0, 0}, 99, 99, Role::Fill, 4), oval({0, 0}, 80, 80, Role::Detail, 5), oval({0, 0}, 74, 74, Role::Fill, 6);
                oval({0, 78}, 76, 22, Role::Line, 2), oval({0, 78}, 67, 14, Role::Detail, 3), oval({0, 78}, 48, 6, Role::Line, 4);  // the halo
                eyes(eye.x, eye.y, 25);
                g.stroke({-15, -21}, {0, -17}, 5, Role::Line, z, 20, 0), g.stroke({15, -21}, {0, -17}, 5, Role::Line, z, 20, 0);
                break;
            case Kind::Clown:
                glow(260);
                for (float side : {-1.f, 1.f}) for (auto [x, y, size] : {std::array {58.f, 22.f, 46.f}, {66.f, -8.f, 40.f}, {50.f, 46.f, 34.f}}) oval({side * x, y}, size + 8, size + 8, Role::Line, 0), oval({side * x, y}, size, size, Role::Light, 1);  // hair
                oval({0, 0}, 114, 118, Role::Line, 2), oval({0, 0}, 105, 109, Role::Fill, 3);
                g.rect(-30, 50, 30, 58, Role::Line, z, 8, 0), spike(0, 54, 54, 48, true, Role::Line, 6), spike(0, 57, 40, 37, true, Role::Detail, 7), oval({0, 100}, 17, 17, Role::Line, 7), oval({0, 100}, 11, 11, Role::Accent, 8);
                for (float side : {-1.f, 1.f}) spike(side * eye.x, eye.y + 2, 17, 32, true, Role::Detail, 5), spike(side * eye.x, eye.y - 26, 17, 24, false, Role::Detail, 5), oval({side * 36, -20}, 19, 19, Role::Detail, 5);
                eyes(eye.x, eye.y, 25);
                for (int i = -2; i < 2; ++i) g.stroke({i * 16.f, -38 + i * i * 4.5f}, {(i + 1) * 16.f, -38 + (i + 1) * (i + 1) * 4.5f}, 14, Role::Line, z, 20, 0), g.stroke({i * 14.f, -36 + i * i * 4.f}, {(i + 1) * 14.f, -36 + (i + 1) * (i + 1) * 4.f}, 6, Role::Accent, z, 21, 0);
                oval({0, -6}, 29, 29, Role::Line, 24), oval({0, -6}, 22, 22, Role::Light, 25);
                break;
            case Kind::Butcher:
                glow(280);
                for (float side : {-1.f, 1.f}) {  // an arm with a cleaver
                    g.stroke({side * 40, -18}, {side * 72, -34}, 17, Role::Line, z, 0, 0), g.stroke({side * 40, -18}, {side * 72, -34}, 9, Role::Fill, z, 1, 0);
                    g.stroke({side * 72, -42}, {side * 76, 2}, 11, Role::Line, z, 1, 0);
                    g.rect(side * 80 - 21, -2, side * 80 + 21, 54, Role::Line, z, 2, 0), g.rect(side * 80 - 16, 3, side * 80 + 16, 49, Role::Detail, z, 3, 0), g.rect(side * 80 - 16, 3, side * 80 + 16, 9, Role::Shine, z, 4, 0), oval({side * 72, 41}, 8, 8, Role::Line, 4);
                    for (auto [w, role, o] : {std::tuple {18.f, Role::Line, 0}, {10.f, Role::Detail, 2}}) g.stroke({side * 34, 42}, {side * 54, 62}, w, role, z, o, 0), g.stroke({side * 54, 60}, {side * 46, 88}, w * 0.66f, role, z, o, 0);  // horns
                }
                for (int i = -3; i <= 3; ++i) spike(i * 17.f, -50 + std::abs(i) * 9.f, 21, 25, false, Role::Line, 2);
                oval({0, 4}, 118, 112, Role::Line, 3), oval({0, 4}, 108, 102, Role::Fill, 4);
                for (int i = -1; i <= 1; ++i) g.stroke({i * 9.f - 8, 34}, {i * 9.f + 8, 55}, 3, Role::Line, z, 6, 0);
                eyes(eye.x, eye.y, 27);
                g.rect(-38, -36, 38, -13, Role::Line, z, 20, 0);
                for (int i = -3; i <= 3; ++i) spike(i * 10.f, -26, 10, 11, false, Role::Detail, 21), spike(i * 10.f + 5, -35, 9, 10, true, Role::Detail, 21);
                break;
            case Kind::Shark:
                glow(270);
                spike(0, 46, 52, 48, true, Role::Line, 0), spike(0, 46, 38, 36, true, Role::Fill, 1);  // the fin
                for (float side : {-1.f, 1.f}) {
                    for (auto [w, role, o] : {std::tuple {26.f, Role::Line, 0}, {17.f, Role::Fill, 1}}) g.stroke({side * 46, -4}, {side * 76, -30}, w, role, z, o, 0), g.stroke({side * 72, -27}, {side * 88, -48}, w * 0.55f, role, z, o, 0);
                }
                oval({0, 4}, 138, 112, Role::Line, 2), oval({0, 4}, 129, 103, Role::Fill, 3), oval({0, -15}, 104, 64, Role::Detail, 4);
                for (float side : {-1.f, 1.f}) for (int k = 0; k < 3; ++k) g.stroke({side * (53 - k * 1.5f), 7.f - k * 8}, {side * (44 - k * 1.5f), 4.f - k * 8}, 2.4f, Role::Line, z, 5, 0);
                eyes(eye.x, eye.y, 22);
                oval({0, -19}, 82, 46, Role::Line, 20), oval({0, -27}, 40, 17, Role::Accent, 21);
                for (int i = -3; i <= 3; ++i) spike(i * 10.f, -14 + std::abs(i) * -1.5f, 10, 13, false, Role::Shine, 22);
                for (int i = -2; i <= 2; ++i) spike(i * 11.f, -40 + std::abs(i) * 2.f, 9, 10, true, Role::Shine, 22);
                for (float side : {-1.f, 1.f}) oval({side * 7, 24}, 4, 6, Role::Line, 20);
                break;
            case Kind::Count: break;
            case Kind::Machine:
                glow(250);
                for (float side : {-1.f, 1.f}) {
                    g.stroke({side * 50, 6}, {side * 82, 26}, 13, Role::Line, z, 0, 0), g.stroke({side * 82, 30}, {side * 82, -34}, 18, Role::Line, z, 0, 0);
                    g.stroke({side * 82, 26}, {side * 82, -30}, 11, Role::Detail, z, 1, 0), g.rect(side * 82 - 5, -46, side * 82 + 5, -36, Role::Accent, z, 1, 0);
                    g.stroke({side * 26, 48}, {side * 38, 74}, 5, Role::Line, z, 0, 0), oval({side * 38, 76}, 12, 12, Role::Accent, 1);
                }
                g.rect(-58, -30, 58, 52, Role::Line, z, 2, 0), g.rect(-54, -26, 54, 48, Role::Fill, z, 3, 0);
                g.rect(-40, -58, 40, -30, Role::Line, z, 2, 0), g.rect(-36, -54, 36, -30, Role::Detail, z, 3, 0);
                for (int i = -2; i <= 2; ++i) g.rect(i * 14.f - 2, -54, i * 14.f + 2, -32, Role::Line, z, 4, 0);
                g.rect(-48, 38, 48, 44, Role::Detail, z, 4, 0);
                for (float x : {-47.f, 47.f}) for (float y : {-19.f, 31.f}) oval({x, y}, 6, 6, Role::Line, 5);
                eyes(eye.x, eye.y, 33);
                break;
        }
    }
}

    std::string bossName(int style, uint32_t seed) { return seed ? Born(seed).name : kLooks[static_cast<size_t>(kindOf(style))].name; }

    Vec bossEye(int style, uint32_t seed) { return seed ? Born(seed).eye : kLooks[static_cast<size_t>(kindOf(style))].eye; }

    std::vector<Placement> bossBody(int style, uint32_t seed) {
        Canvas g;
        if (seed) draw(g, Born(seed));
        else draw(g, kindOf(style));
        return std::move(g.out);
    }

    RoleLook bossLook(int style, uint32_t seed, Role role) {
        auto const kind = kindOf(style);
        auto looks = kLooks[static_cast<size_t>(kind)];
        if (seed) {
            Born const born(seed);
            looks.body = born.main, looks.detail = born.detail, looks.eyes = born.eyes;
            if (role == Role::Glow) return {born.detail, 0.45f, true};
        }
        auto const& palette = builtinStyles()[static_cast<size_t>(kind)].palette;
        switch (role) {
            case Role::Fill: return {looks.body, 1, false};
            case Role::Line: return {{10, 8, 16}, 1, false};
            case Role::Detail: return {looks.detail, 1, false};
            case Role::Accent: return {looks.eyes, 1, false};
            case Role::Glow: return {palette.roles[static_cast<size_t>(Role::Glow)], 0.45f, true};
            default: return {{255, 64, 64}, 1, false};  // lasers, and what is bright on the boss
        }
    }

    void addBoss(BuildResult& level, BuildConfig const& config) {
        if (config.boss == BossMode::None || !level.verified) return;
        int const hard = static_cast<int>(config.difficulty);
        auto rng = Rng(config.seed).fork(0xB055);

        // ------------------------------------------------------------ the way of the player
        struct Step { float x, y, half; bool dual; float low, high; };  // low to high: a spider is at all heights in one step
        auto first = [&] {
            Simulator::State s;
            s.mode = config.startMode, s.speed = config.startSpeed, s.mini = config.startMini;
            s.y = halfOf(s.mode, s.mini);
            return s;
        };
        auto stepOf = [](Simulator::State const& s, double before) {
            return Step {static_cast<float>(s.x), static_cast<float>(s.y), halfOf(s.mode, s.mini), s.dual, static_cast<float>(std::min(s.y, before)), static_cast<float>(std::max(s.y, before))};
        };
        auto walk = [&](std::vector<BuildObject> const& objects) {
            std::vector<Step> out;
            Simulator const sim(objects);
            auto s = first();
            size_t next = 0;
            bool down = false;
            while (s.x < level.endX && !s.dead) {
                while (next < level.solution.size() && level.solution[next].x <= s.x + 0.01f) down = level.solution[next++].down;
                double const before = s.y;
                sim.step(s, down);
                out.push_back(stepOf(s, before));
            }
            return out;
        };
        auto const way = walk(level.objects);
        int const steps = static_cast<int>(way.size());
        float const total = steps / 240.f;
        if (total < 9) return;
        auto at = [&](double time) -> Step const& { return way[std::clamp(static_cast<int>(time * 240), 0, steps - 1)]; };

        // The ways to the coins have to stay open as well.
        std::vector<Step> sides;
        {
            Simulator const sim(level.objects);
            for (auto const& d : level.detours) {
                auto s = first();
                size_t next = 0;
                bool down = false;
                for (int i = 0; i < d.from && !s.dead; ++i) {
                    while (next < level.solution.size() && level.solution[next].x <= s.x + 0.01f) down = level.solution[next++].down;
                    sim.step(s, down);
                }
                for (char held : d.downs) {
                    if (s.dead) break;
                    double const before = s.y;
                    sim.step(s, held);
                    sides.push_back(stepOf(s, before));
                }
                if (!d.downs.empty()) sides.push_back({d.x, d.y, 20, false, d.y, d.y});
            }
            std::sort(sides.begin(), sides.end(), [](Step const& a, Step const& b) { return a.x < b.x; });
        }
        // Room between a band around y and everybody who comes by between two places. None when two players are there.
        auto room = [&](float x0, float x1, float y, float half) {
            float least = 1e9f;
            for (auto const* list : {&way, static_cast<std::vector<Step> const*>(&sides)}) {
                auto it = std::lower_bound(list->begin(), list->end(), x0, [](Step const& s, float x) { return s.x < x; });
                for (; it != list->end() && it->x <= x1; ++it) least = it->dual ? -1e9f : std::min(least, std::max({it->low - y, y - it->high, 0.f}) - it->half - half);
            }
            return least;
        };

        // ------------------------------------------------------------ when
        BossPlan plan;
        plan.name = bossName(config.bossStyle, config.bossSeed);
        plan.to = total - 1.7f;
        plan.from = config.boss == BossMode::Whole ? 0.5f : plan.to - std::clamp(total * 0.4f, 7.f, 20.f);
        double const beat = config.beat.period;
        auto beatAfter = [&](double time) {
            int n = static_cast<int>(std::floor((time - config.beat.offset) / beat)) - 1;
            while (config.beat.at(n * 4) < time) ++n;
            return n;
        };
        // Every kind of trigger has a line of its own, high above the level.
        auto add = [&](int id, int row, double time, int group, float value = 0, float in = 0) -> EffectTrigger& {
            EffectTrigger t;
            t.id = id, t.x = at(std::max(0.02, time)).x, t.y = 435.f + row * 30, t.group = group, t.value = value, t.in = in;
            return plan.triggers.emplace_back(t);
        };
        auto move = [&](int row, double time, int group, float dx, float dy, float in, int ease) -> EffectTrigger& {
            auto& t = add(trigger::Move, row, time, group, 0, in);
            t.dx = dx, t.dy = dy, t.ease = ease;
            return t;
        };
        auto show = [&](int row, double time, int group, float opacity, float in) { add(trigger::Alpha, row, time, group, opacity, in); };
        auto hideBefore = [&](float x, int row, int group) { add(trigger::Alpha, row, 0, group).x = std::max(1.f, x - 950); };

        // ------------------------------------------------------------ the boss itself
        Vec const home {at(plan.from).x + kAhead + kEnter, kHeight};
        auto hang = [&](Placement p, std::vector<int> groups) {
            p.highDetail = false;
            p.x += home.x, p.y += home.y;
            plan.parts.push_back({p, std::move(groups)});
        };
        Canvas body, bar;
        if (config.bossSeed) draw(body, Born(config.bossSeed));
        else draw(body, kindOf(config.bossStyle));
        for (auto const& p : body.out) hang(p, {All, p.x < -0.5f ? Left : p.x > 0.5f ? Right : rng.chance(0.5f) ? Left : Right});
        // How much of it is left
        bar.rect(-52, 96, 52, 106, Role::Line, ZB2, 30, 0);
        hang(bar.out[0], {All, Bar});
        for (int i = 0; i < 8; ++i) hang(bar.rect(-50 + i * 12.5f, 98, -38.5f + i * 12.5f, 104, Role::Light, ZB2, 31, 0), {All, Segments + i});
        plan.groups = First;

        move(12, plan.from, All, 0, 0, total - plan.from + 2, 0).follow = true;
        move(13, plan.from + 0.02, All, -kEnter, 0, 1.1f, 3);
        add(trigger::Shake, 14, plan.from + 0.9, -1, 3, 0.4f);
        // The lasers hang on its eyes: a thin line to aim with, and the beam itself.
        Vec const eye = config.bossSeed ? Born(config.bossSeed).eye : kLooks[static_cast<size_t>(kindOf(config.bossStyle))].eye;
        for (float side : {1.f, -1.f}) {
            if (side < 0 && eye.x == 0) continue;  // one eye
            float const end = side * eye.x, start = -kAhead - 240, w = (end - start) / 4;
            for (int i = 0; i < 4; ++i) {
                float const a = start + i * w, b = a + w;
                Canvas g;
                g.rect(a, eye.y - 1, b, eye.y + 1, Role::Light, ZT1, 40, 0);
                g.rect(a, eye.y - 8, b, eye.y + 8, Role::Light, ZT1, 41, 0);
                g.rect(a, eye.y - 3.5f, b, eye.y + 3.5f, Role::Shine, ZT1, 43, 0);  // white
                g.fade(a, b, eye.y + 8, 16, Role::Glow, ZT1, 39, 0);
                g.fade(a, b, eye.y - 8, -16, Role::Glow, ZT1, 39, 0);
                if (side > 0 && i < 3 && eye.x > 0) continue;  // the other one covers this
                for (size_t k = 0; k < g.out.size(); ++k) hang(g.out[k], {All, k ? Beam : Aim});
            }
            Canvas g;  // the light in the eye
            g.orb({end, eye.y}, 64, Role::Glow, ZT1, 44, 0);
            g.disc({end, eye.y}, 23, Role::Light, ZT1, 44, 0);
            g.disc({end, eye.y}, 14, Role::Shine, ZT1, 45, 0);
            for (auto const& o : g.out) hang(o, {All, Beam});
        }
        for (int group : {Aim, Beam}) add(trigger::Alpha, group == Aim ? 15 : 16, 0, group);

        // Where it hangs. It only goes up and down to aim, one move after the other.
        struct Climb { double from, to; float low, high; };
        std::vector<Climb> climbs;
        auto heightAt = [&](double time) {
            float y = kHeight;
            for (auto const& c : climbs) {
                if (time <= c.from) break;
                double const k = std::min(1.0, (time - c.from) / (c.to - c.from));
                y = c.low + (c.high - c.low) * static_cast<float>(k < 0.5 ? 2 * k * k : 1 - 2 * (1 - k) * (1 - k));
            }
            return y;
        };
        double quiet = plan.from + 1.2;  // until then it is busy
        auto recoil = [&](double time, float far) {
            move(23, time, All, far, 0, 0.07f, 3);
            move(23, time + 0.08, All, -far, 0, 0.25f, 1);
        };
        for (int i = 0; i < 8; ++i) show(14, plan.from + (plan.to - plan.from) * (i + 1) / 8.2, Segments + 7 - i, 0, 0.25f);

        // ------------------------------------------------------------ attacks
        // Room around the player, and how much earlier or later a click may come
        constexpr std::array<float, kDifficultyCount> rooms {58, 50, 42, 36, 31, 28, 24, 20, 16, 12};
        constexpr std::array<float, kDifficultyCount> slacks {0.1f, 0.09f, 0.08f, 0.07f, 0.06f, 0.05f, 0.045f, 0.04f, 0.035f, 0.03f};
        constexpr std::array<int, kDifficultyCount> every {4, 4, 2, 2, 2, 2, 1, 1, 1, 1};  // beats
        float const free = rooms[hard], slack = slacks[hard];
        int const gap = every[hard] * (beat < 0.36 ? 2 : 1);
        std::vector<BuildObject> added;
        std::map<int, std::vector<BuildObject>> nearby;  // what is in every 300 units
        for (auto const& o : level.objects) if (!o.look) nearby[static_cast<int>(std::floor(o.x / 300))].push_back(o);
        auto overlaps = [&](float x0, float x1, float y0, float y1) {
            auto hit = [&](BuildObject const& o) {
                auto const size = hitbox(o.id);
                return o.x + size.w / 2 > x0 && o.x - size.w / 2 < x1 && o.y + size.h / 2 * o.tall > y0 && o.y - size.h / 2 * o.tall < y1;
            };
            for (int c = static_cast<int>(std::floor((x0 - 40) / 300)); c <= static_cast<int>(std::floor((x1 + 40) / 300)); ++c) {
                if (auto it = nearby.find(c); it != nearby.end() && std::any_of(it->second.begin(), it->second.end(), hit)) return true;
            }
            return std::any_of(added.begin(), added.end(), hit);
        };
        auto flash = [&](double time, int channel, float out) {
            auto& t = add(trigger::Pulse, 19, time, -1);
            t.channel = channel, t.role = static_cast<int>(Role::Accent), t.out = out;
        };

        // A beam out of its eyes, over the whole screen. It only burns where the player is at that moment, so that is where the spikes are.
        auto laser = [&](double t) {
            float const hold = std::clamp(static_cast<float>(beat) * 0.6f, 0.2f, 0.34f);
            float const x0 = at(t - 0.05).x, x1 = at(t + hold).x;
            float const r0 = std::min(at(t - slack - 0.05).x, x0 - 20), r1 = std::max(at(t + hold + slack).x, x1 + 27);
            float const now = at(t).y, before = at(t - beat).y;
            float const hangs = heightAt(quiet) + eye.y;
            // Time to aim, and how far it can go in that time
            double const aim = std::max(quiet, t - beat * (hard < 3 ? 2 : 1)), still = t - 0.1;
            if (still - aim < 0.16) return false;
            float const far = static_cast<float>(still - aim) * 620;
            float best = 190, height = -1;
            for (float y = 24; y <= 246; y += 3) {
                if (std::abs(y - hangs) > far) continue;
                float const space = room(r0, r1, y, 7);
                if (space < free) continue;
                // As close as it may be, and best where the player was a moment ago
                float cost = space + std::abs(y - before) * 0.35f + rng.range(0, 14) + std::max(0.f, std::abs(y - now) - 130) * 2 + std::abs(y - hangs) * 0.1f;
                if (cost < best && overlaps(x0, x1, y - 7, y + 7)) cost += 60;
                if (cost < best) best = cost, height = y;
            }
            if (height < 0) return false;
            for (float x = x0; x <= x1 + 7; x += 14) {
                added.push_back({part::Spike, x, height});
                added.back().hidden = true;
            }
            if (float const rise = height - hangs; std::abs(rise) > 0.5f) {
                move(13, aim, All, 0, rise, static_cast<float>(still - aim), 1);
                climbs.push_back({aim, still, hangs - eye.y, height - eye.y});
            }
            show(17, aim, Aim, 0.75f, 0.1f);
            show(17, t, Aim, 0, 0.05f);
            show(18, t - 0.05, Beam, 1, 0.05f);
            show(18, t + hold, Beam, 0, 0.1f);
            recoil(t - 0.04, 9);
            quiet = t + hold + 0.1;
            flash(t - 0.05, 0, 0.35f);
            ++plan.lasers;
            return true;
        };

        // A block that flies from the boss to a place next to the player
        auto block = [&](double t) {
            float const x = (std::floor(at(t).x / kCell) + 0.5f) * kCell, reach = 31 + slack * 320;
            float const now = at(t).y;
            float best = 150, height = -1;
            for (int r = 0; r < 10; ++r) {
                float const y = (r + 0.5f) * kCell, space = room(x - reach, x + reach, y, 15);
                if (space < free) continue;
                float const cost = space + rng.range(0, 22) + std::max(0.f, std::abs(y - now) - 120) * 2;
                if (cost < best && !overlaps(x - 44, x + 44, y - 29, y + 29)) best = cost, height = y;
            }
            if (height < 0) return false;
            // It lies still when the player is this far away.
            int landed = std::clamp(static_cast<int>(t * 240), 0, steps - 1);
            while (landed > 0 && way[landed].x > x - 205) --landed;
            double const flight = 0.42, launch = landed / 240.0 - flight;
            if (launch < plan.from + 1.2) return false;
            int const group = plan.groups++;
            float const dx = at(launch).x + kAhead - 30 - x, dy = heightAt(launch) - height;
            added.push_back({part::Block, x, height});
            added.back().hidden = true, added.back().group = group + 1;
            plan.throws.push_back({group, dx, dy});
            Canvas g;
            float const px = x + dx, py = height + dy;
            g.orb({px, py}, 70, Role::Glow, ZT1, 30, 0);
            g.rect(px - 15, py - 15, px + 15, py + 15, Role::Light, ZT1, 31, 0);
            g.rect(px - 12.5f, py - 12.5f, px + 12.5f, py + 12.5f, Role::Line, ZT1, 32, 0);
            g.rect(px - 6, py - 6, px + 6, py + 6, Role::Light, ZT1, 33, 0).rot = 45;
            for (auto& p : g.out) p.highDetail = false, plan.parts.push_back({p, {group}});
            hideBefore(std::min(px, x), 15, group);
            show(16, launch, group, 1, 0.08f);
            recoil(launch, -10);
            move(20, launch + 0.01, group, -dx, -dy, static_cast<float>(flight), 3);
            ++plan.blocks;
            return true;
        };

        // Every four bars it has another way of attacking.
        int const start = beatAfter(std::max(plan.from + 2.2, 2.4));
        int i = 0;
        for (int n = start; config.beat.at(n * 4) < plan.to - 0.5; n += gap, ++i) {
            double const t = config.beat.at(n * 4);
            constexpr std::array lasers {0.6f, 0.25f, 0.9f};
            float const chance = lasers[(n - start) / 16 % 3];
            if (gap == 1 && i % 8 == 7) continue;  // takes a breath
            if (rng.chance(chance)) (void)(laser(t) || block(t));
            else (void)(block(t) || laser(t));
        }

        // ------------------------------------------------------------ the end of it
        add(trigger::Shake, 14, plan.to, -1, 5, 0.9f);
        flash(plan.to, 1000, 0.8f);
        move(20, plan.to + 0.05, Left, -70, -190, 1.2f, 2);
        move(21, plan.to + 0.05, Right, 60, -210, 1.2f, 2);
        show(22, plan.to + 0.25, All, 0, 0.9f);

        // The same clicks have to lead along exactly the same way.
        auto objects = level.objects;
        objects.insert(objects.end(), added.begin(), added.end());
        auto const again = walk(objects);
        bool same = again.size() == way.size();
        for (size_t k = 0; same && k < way.size(); ++k) same = again[k].x == way[k].x && again[k].y == way[k].y;
#ifdef YFAD_TESTS
        if (!same) {
            size_t k = 0;
            while (k < std::min(way.size(), again.size()) && again[k].y == way[k].y) ++k;
            std::printf("  other way at %zu of %zu (%zu), x %.1f y %.1f half %.0f dual %d: ", k, way.size(), again.size(), way[k].x, way[k].y, way[k].half, way[k].dual);
            for (auto const& o : added) if (std::abs(o.x - way[k].x) < 45) std::printf("%d at %.1f %.1f  ", o.id, o.x, o.y);
            std::printf("\n");
        }
#endif
        if (!same) return;
        level.objects = std::move(objects);
        level.boss = std::make_shared<BossPlan>(std::move(plan));
    }

    BuildResult buildWithBoss(BuildConfig const& config) {
        auto level = LevelBuilder::build(config);
        addBoss(level, config);
        return level;
    }
}
