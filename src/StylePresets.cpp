#include "StylePresets.hpp"

namespace yfad {
    using P = Pattern;
    using B = Backdrop;
    using I = Interior;

    std::array<StyleDef, kBuiltinStyles> const& builtinStyles() {
        // Palette order: fill, tile, line, detail, accent, glow, far background, light background | sky, ground
        static std::array<StyleDef, kBuiltinStyles> const styles {{
            {"modern", "Modern", "Dark panels, crisp white outlines and clean shapes.",
             {{{{24,26,38},{38,42,62},{240,244,255},{96,122,255},{255,92,138},{110,130,255},{46,52,84},{70,84,150}}}, {30,34,58}, {20,22,34}},
             2.0f, true, 0.5f, 0.6f, 0.5f, 0.8f, 0.5f, 0.2f, 0.5f, 0.5f,
             {P::Frame, P::Diagonal, P::Core, P::Plain}, {B::Panels, B::City},
             {I::Panels, I::Frames, I::Diamonds, I::Facets, I::Panels}, Trim::Tabs, Support::Pillar},
            {"glow", "Glow", "Soft light everywhere: wide glows and bright edges.",
             {{{{10,12,28},{20,28,60},{150,238,255},{70,160,255},{255,255,255},{40,150,255},{24,60,130},{40,110,220}}}, {14,30,80}, {8,16,44}},
             1.5f, false, 1.0f, 1.0f, 0.25f, 0.6f, 0.6f, 0.5f, 1.0f, 0.8f,
             {P::Plain, P::Core, P::Scatter}, {B::Bokeh, B::Hills, B::Cosmos},
             {I::Frames, I::Clouds, I::Facets, I::Lattice}, Trim::None, Support::Light},
            {"minimal", "Minimal", "Light, calm and almost empty. Only the essentials.",
             {{{{238,240,244},{222,226,232},{60,66,80},{170,178,190},{255,120,90},{255,255,255},{122,144,174},{150,170,200}}}, {150,172,200}, {110,130,160}},
             2.0f, false, 0.0f, 0.25f, 0.12f, 0.35f, 0.2f, 0.1f, 0.15f, 0.25f,
             {P::Plain, P::Core, P::Plain}, {B::Hills, B::Mountains},
             {I::Lattice, I::Plain, I::Diamonds}, Trim::None, Support::None},
            {"tech", "Tech", "Circuit boards, data lines and teal light.",
             {{{{8,20,28},{16,64,74},{0,230,200},{0,150,140},{160,255,230},{0,190,170},{10,56,66},{0,90,100}}}, {6,34,44}, {4,20,26}},
             1.5f, true, 0.4f, 0.6f, 0.9f, 0.7f, 0.5f, 0.4f, 0.7f, 0.6f,
             {P::Full, P::Rows, P::Frame, P::Columns}, {B::Circuit, B::City},
             {I::Circuit, I::Panels, I::Pixels, I::Circuit}, Trim::Tabs, Support::Pillar},
            {"neon", "Neon", "Night club colors with thick luminous outlines.",
             {{{{14,4,24},{44,10,66},{255,40,200},{0,230,255},{255,240,60},{255,30,180},{60,10,90},{0,90,160}}}, {36,6,60}, {20,2,36}},
             3.0f, true, 0.6f, 1.0f, 0.3f, 0.7f, 0.6f, 0.5f, 0.7f, 1.0f,
             {P::Plain, P::Checker, P::Core}, {B::Retro, B::City},
             {I::Frames, I::Panels, I::Pixels, I::Lattice}, Trim::None, Support::Light},
            {"hell", "Hell", "Scorched stone, thorns, chains and red heat.",
             {{{{22,4,4},{60,14,10},{255,70,30},{170,24,14},{255,170,60},{255,40,10},{70,8,6},{130,20,6}}}, {60,6,4}, {24,2,2}},
             2.0f, false, 0.9f, 0.8f, 0.8f, 0.6f, 0.9f, 0.9f, 0.8f, 0.4f,
             {P::Full, P::Scatter, P::Frame}, {B::Spires, B::Volcano},
             {I::Cracks, I::Stones, I::Tiles, I::Bricks}, Trim::Drips, Support::Chains},
            {"fire", "Fire", "Flames on every ledge and drifting embers.",
             {{{{38,14,4},{88,34,10},{255,190,60},{255,110,20},{255,230,120},{255,130,20},{120,40,8},{190,80,10}}}, {110,36,8}, {56,16,4}},
             2.0f, false, 1.0f, 0.9f, 0.6f, 0.5f, 1.0f, 0.3f, 1.0f, 0.5f,
             {P::Scatter, P::Full, P::Plain}, {B::Volcano, B::Spires},
             {I::Cracks, I::Bubbles, I::Tiles}, Trim::Drips, Support::Chains},
            {"ice", "Ice", "Frozen blocks with crystals, icicles and frost.",
             {{{{20,52,84},{54,108,150},{225,250,255},{150,215,245},{255,255,255},{120,210,255},{70,130,180},{110,180,220}}}, {60,120,170}, {40,90,140}},
             2.5f, false, 0.8f, 0.6f, 0.8f, 0.5f, 0.8f, 1.0f, 0.7f, 0.4f,
             {P::Full, P::Diagonal, P::Scatter}, {B::Snow, B::Shards},
             {I::Facets, I::Gems, I::Tiles}, Trim::Snow, Support::None},
            {"space", "Space", "Cratered rock floating between stars and orbits.",
             {{{{16,12,34},{42,34,78},{190,170,255},{120,90,220},{255,250,210},{130,80,255},{44,26,90},{90,40,150}}}, {14,8,36}, {10,6,26}},
             1.5f, false, 0.6f, 0.7f, 0.7f, 0.8f, 0.5f, 0.3f, 1.4f, 0.8f,
             {P::Scatter, P::Full, P::Core}, {B::Cosmos, B::Cosmos, B::Shards},
             {I::Tiles, I::Gems, I::Panels, I::Facets}, Trim::None, Support::Light},
            {"nature", "Nature", "Earth and wood, overgrown with grass and bushes.",
             {{{{74,48,28},{104,70,42},{120,200,70},{70,160,60},{255,220,110},{190,240,120},{60,130,110},{120,190,130}}}, {110,190,220}, {60,110,60}},
             4.0f, false, 0.2f, 0.3f, 0.9f, 0.3f, 1.6f, 0.9f, 0.4f, 0.2f,
             {P::Full, P::Scatter, P::Full}, {B::Forest, B::Mountains, B::Hills},
             {I::Soil, I::Stones, I::Soil, I::Tiles}, Trim::Teeth, Support::None},
            {"cyberpunk", "Cyberpunk", "Yellow warning lines over a dark neon city.",
             {{{{12,10,22},{38,28,60},{255,220,0},{0,220,230},{255,40,120},{255,30,130},{36,20,66},{90,20,90}}}, {24,12,46}, {14,6,26}},
             2.0f, true, 0.6f, 0.8f, 0.7f, 0.6f, 0.7f, 0.6f, 0.7f, 0.7f,
             {P::Rows, P::Columns, P::Frame, P::Full}, {B::City, B::Retro},
             {I::Panels, I::Stripes, I::Pixels, I::Circuit}, Trim::Tabs, Support::Pillar},
            {"industrial", "Industrial", "Steel plates, turning gears and heavy chains.",
             {{{{46,44,42},{78,74,68},{214,150,50},{120,112,100},{255,190,80},{230,140,40},{74,68,60},{110,90,60}}}, {88,82,74}, {50,46,42}},
             3.0f, true, 0.2f, 0.35f, 1.0f, 1.2f, 0.5f, 1.1f, 0.3f, 0.3f,
             {P::Full, P::Frame, P::Rows}, {B::Factory, B::City},
             {I::Stripes, I::Gears, I::Panels, I::Ribs, I::Bricks}, Trim::Tabs, Support::Pillar},
            {"aqua", "Aqua", "Under water: corals, seaweed, fish and bubbles in the sea.",
             {{{{6,44,74},{16,84,116},{150,245,240},{30,170,160},{255,80,80},{70,210,255},{20,90,130},{60,170,200}}}, {12,92,140}, {10,62,96}},
             2.5f, false, 0.8f, 0.6f, 0.8f, 0.5f, 1.4f, 0.9f, 1.1f, 0.4f,
             {P::Full, P::Scatter, P::Core}, {B::Ocean},
             {I::Tiles, I::Bubbles, I::Facets}, Trim::Snow, Support::None},
            {"candy", "Candy", "Sweet pink land with lollipops, icing and sugar hills.",
             {{{{150,50,110},{196,84,146},{255,240,250},{255,130,190},{130,240,255},{255,170,220},{236,130,186},{255,200,225}}}, {250,170,210}, {190,90,150}},
             3.0f, false, 0.5f, 0.4f, 0.6f, 0.8f, 1.1f, 0.4f, 0.7f, 0.4f,
             {P::Plain, P::Checker, P::Core}, {B::Candy},
             {I::Stripes, I::Diamonds, I::Bubbles, I::Tiles}, Trim::Drips, Support::None},
            {"halloween", "Halloween", "A spooky graveyard with pumpkins, bats and a full moon.",
             {{{{24,12,34},{52,28,66},{255,140,30},{120,70,160},{150,255,90},{255,110,20},{50,24,74},{110,60,130}}}, {46,20,72}, {22,10,34}},
             2.0f, false, 0.7f, 0.7f, 0.7f, 0.6f, 1.2f, 0.9f, 0.8f, 0.4f,
             {P::Full, P::Scatter, P::Frame}, {B::Graveyard},
             {I::Bricks, I::Planks, I::Cracks, I::Tiles}, Trim::Drips, Support::Chains},
            {"christmas", "Christmas", "A snowy winter village with decorated trees and lights.",
             {{{{104,18,28},{146,34,42},{250,252,255},{40,140,76},{255,214,90},{255,220,140},{44,82,124},{120,160,200}}}, {32,54,104}, {190,206,226}},
             2.5f, false, 0.4f, 0.5f, 0.7f, 0.7f, 1.1f, 0.6f, 1.3f, 0.3f,
             {P::Plain, P::Diagonal, P::Core}, {B::Village},
             {I::Bricks, I::Stripes, I::Planks, I::Plain}, Trim::Snow, Support::None},
            {"desert", "Desert", "Hot sand, pyramids and cactuses under a big sun.",
             {{{{124,78,40},{162,108,58},{255,226,160},{92,146,74},{255,120,50},{255,190,90},{206,140,80},{244,196,130}}}, {250,178,100}, {188,128,70}},
             2.0f, true, 0.3f, 0.3f, 0.9f, 0.7f, 0.9f, 0.3f, 0.5f, 0.2f,
             {P::Full, P::Rows, P::Scatter}, {B::Desert},
             {I::Bricks, I::Stones, I::Tiles, I::Cracks}, Trim::Tabs, Support::Pillar},
            {"null", "NULL", "Pure black and white: hard lines, dark monoliths and empty signs.",
             {{{{6,6,6},{36,36,36},{255,255,255},{200,200,200},{255,255,255},{235,235,235},{64,64,64},{110,110,110}}}, {10,10,10}, {4,4,4}},
             2.5f, true, 0.15f, 0.5f, 0.45f, 0.8f, 0.3f, 0.3f, 0.4f, 0.5f,
             {P::Checker, P::Plain, P::Frame, P::Diagonal}, {B::Void},
             {I::Frames, I::Diamonds, I::Stripes, I::Lattice}, Trim::None, Support::Light},
            {"nullscapes", "Nullscapes", "A pale, empty place in black, white and gray: endless doorways and glitches.",
             {{{{24,24,26},{60,60,63},{238,238,240},{150,150,154},{255,255,255},{205,205,210},{118,118,122},{190,190,194}}}, {172,172,176}, {96,96,100}},
             1.5f, false, 0.3f, 0.3f, 0.6f, 0.5f, 0.25f, 0.5f, 0.3f, 0.35f,
             {P::Rows, P::Plain, P::Columns, P::Scatter}, {B::Liminal},
             {I::Plain, I::Stones, I::Panels, I::Lattice}, Trim::None, Support::Pillar},
            {"nine-circles", "Nine Circles", "Black and deep red: rails in the blocks, gears and nine glowing circles.",
             {{{{14,2,6},{58,8,16},{222,66,90},{190,4,14},{255,206,30},{255,24,34},{104,8,24},{170,12,28}}}, {88,0,22}, {112,0,10}},
             1.5f, true, 0.35f, 0.7f, 0.3f, 0.6f, 0.5f, 0.4f, 0.6f, 0.5f,
             {P::Plain, P::Scatter}, {B::Circles},
             {I::Rails, I::Gears, I::Frames}, Trim::None, Support::Chains},
            {"final-fantasy", "Final Fantasy", "Bright pink and black: torn edges and pixel hearts everywhere.",
             {{{{16,6,14},{46,18,38},{255,222,244},{255,120,206},{255,255,255},{255,140,220},{214,92,172},{255,178,230}}}, {255,147,221}, {20,6,16}},
             2.0f, false, 0.2f, 0.5f, 0.2f, 0.4f, 0.5f, 0.3f, 0.6f, 0.5f,
             {P::Plain, P::Scatter}, {B::Hearts},
             {I::Hearts, I::Pixels}, Trim::None, Support::None},
            {"jungle", "Jungle", "Deep in the jungle: palms, vines, ferns and forgotten temples.",
             {{{{18,38,26},{36,70,42},{170,220,90},{58,150,62},{255,110,90},{150,230,90},{30,92,70},{90,170,110}}}, {86,168,150}, {34,74,44}},
             3.0f, false, 0.4f, 0.4f, 0.8f, 0.5f, 1.5f, 1.4f, 0.9f, 0.3f,
             {P::Scatter, P::Full}, {B::Jungle},
             {I::Stones, I::Soil}, Trim::Teeth, Support::Chains},
            {"castle", "Castle", "Knights at night: towers with flags, stone walls, banners and torches.",
             {{{{40,40,54},{66,66,86},{214,206,190},{150,40,48},{255,190,80},{255,150,60},{58,64,104},{110,110,160}}}, {44,48,92}, {34,38,60}},
             2.5f, true, 0.3f, 0.45f, 0.7f, 0.5f, 0.7f, 0.9f, 0.5f, 0.3f,
             {P::Frame, P::Plain}, {B::Castle},
             {I::Stones, I::Bricks}, Trim::Tabs, Support::Pillar},
            {"crystal-cave", "Crystal Cave", "A dark cave full of glowing crystals, mushrooms and hanging rock.",
             {{{{16,14,34},{38,32,70},{130,240,255},{150,80,230},{255,120,240},{90,200,255},{44,34,92},{90,70,180}}}, {18,14,44}, {14,10,34}},
             2.0f, false, 0.9f, 0.9f, 0.5f, 0.7f, 1.1f, 1.2f, 1.1f, 0.6f,
             {P::Scatter, P::Core}, {B::Cave},
             {I::Gems, I::Facets}, Trim::None, Support::Light},
            {"sakura", "Sakura", "Spring in Japan: pink blossom trees, gates, pagodas and petals in the wind.",
             {{{{62,36,48},{96,58,72},{255,244,246},{244,150,186},{255,90,80},{240,130,165},{150,112,160},{120,70,100}}}, {230,164,190}, {140,92,116}},
             2.5f, false, 0.4f, 0.4f, 0.4f, 0.6f, 1.0f, 0.7f, 0.9f, 0.3f,
             {P::Plain, P::Checker}, {B::Sakura},
             {I::Planks, I::Frames}, Trim::Snow, Support::Pillar},
            {"steampunk", "Steampunk", "Brass and steam: turning gears, big clocks, pipes and airships.",
             {{{{48,32,22},{86,60,38},{224,172,92},{176,104,52},{255,220,140},{255,180,90},{104,72,50},{160,116,72}}}, {120,88,62}, {64,44,30}},
             3.0f, true, 0.35f, 0.4f, 0.9f, 1.1f, 0.5f, 1.0f, 0.4f, 0.4f,
             {P::Frame, P::Rows}, {B::Clockwork},
             {I::Gears, I::Panels}, Trim::Tabs, Support::Pillar},
            {"arcade", "Arcade", "An old arcade game: pixel ghosts, space ships, coins and falling blocks.",
             {{{{10,10,26},{30,30,70},{80,255,120},{255,70,120},{255,240,80},{255,200,60},{40,40,120},{90,60,190}}}, {12,10,40}, {16,12,50}},
             3.0f, false, 0.2f, 0.6f, 0.3f, 0.6f, 0.4f, 0.3f, 0.9f, 0.6f,
             {P::Checker, P::Plain}, {B::Arcade},
             {I::Pixels, I::Frames}, Trim::Tabs, Support::Light},
            {"toxic", "Toxic", "Radioactive slime: leaking pipes, barrels and bubbles of gas.",
             {{{{24,28,20},{48,56,34},{170,255,40},{110,150,40},{220,255,90},{150,255,30},{52,70,40},{110,140,50}}}, {62,78,40}, {34,42,22}},
             2.5f, false, 0.7f, 0.8f, 0.6f, 0.6f, 0.8f, 1.2f, 1.0f, 0.4f,
             {P::Scatter, P::Rows}, {B::Toxic},
             {I::Bubbles, I::Stripes}, Trim::Drips, Support::Chains},
            {"storm", "Storm", "Thunder over the sea: lightning, rain, high waves and a lighthouse.",
             {{{{18,24,36},{38,48,68},{200,224,255},{84,110,150},{255,240,150},{120,170,255},{40,54,80},{90,120,170}}}, {36,48,72}, {20,30,48}},
             2.0f, true, 0.5f, 0.7f, 0.4f, 0.5f, 0.5f, 0.6f, 0.7f, 0.9f,
             {P::Diagonal, P::Scatter}, {B::Storm},
             {I::Bolts, I::Tiles}, Trim::None, Support::Chains},
            {"cloud-kingdom", "Cloud Kingdom", "High in the sky: floating islands, white temples, clouds and a rainbow.",
             {{{{88,120,190},{116,150,214},{255,250,236},{255,206,96},{255,255,210},{250,200,110},{122,168,222},{70,100,150}}}, {92,152,226}, {150,186,232}},
             2.5f, false, 0.5f, 0.5f, 0.3f, 0.7f, 0.9f, 0.6f, 0.8f, 0.5f,
             {P::Plain, P::Core}, {B::Heaven},
             {I::Clouds, I::Plain}, Trim::Snow, Support::Light},
            {"circus", "Circus", "Welcome to the circus: striped tents, a ferris wheel, balloons and confetti.",
             {{{{72,14,40},{108,24,56},{255,240,214},{226,44,60},{255,236,150},{255,200,70},{60,40,110},{130,80,170}}}, {38,26,84}, {50,24,60}},
             3.0f, true, 0.3f, 0.5f, 0.4f, 0.8f, 0.6f, 0.5f, 0.9f, 0.5f,
             {P::Checker, P::Plain}, {B::Circus},
             {I::Diamonds, I::Stripes}, Trim::Tabs, Support::Pillar},
            {"slaughter", "Slaughter", "Everything is red: black blocks, saws, hooks and long scratches.",
             {{{{12,2,4},{52,6,10},{255,34,38},{176,10,18},{255,150,140},{255,14,22},{104,4,10},{190,8,18}}}, {150,4,14}, {52,0,6}},
             2.5f, false, 0.8f, 0.9f, 0.4f, 0.4f, 0.6f, 0.8f, 0.7f, 0.5f,
             {P::Plain, P::Scatter}, {B::Slaughter},
             {I::Slashes, I::Cracks}, Trim::Drips, Support::Chains},
            {"tidal-wave", "Tidal Wave", "A sunny beach with palms, and gigantic waves that roll over it.",
             {{{{8,64,108},{18,100,150},{242,253,255},{70,206,220},{255,220,130},{120,224,255},{18,122,186},{130,214,244}}}, {122,208,242}, {236,206,146}},
             2.5f, false, 0.6f, 0.5f, 0.4f, 0.4f, 1.0f, 0.5f, 0.7f, 0.4f,
             {P::Plain, P::Scatter}, {B::Tide},
             {I::Swell, I::Bubbles}, Trim::Snow, Support::None},
        }};
        return styles;
    }

    static RGB mix(RGB a, RGB b, float t) {
        auto one = [t](uint8_t l, uint8_t r) { return static_cast<uint8_t>(std::lround(l + (r - l) * t)); };
        return {one(a.r, b.r), one(a.g, b.g), one(a.b, b.b)};
    }

    RoleLook roleLook(Palette const& p, Role role) {
        auto c = [&](Role r) { return p.roles[static_cast<size_t>(r)]; };
        constexpr RGB black {0, 0, 0}, white {255, 255, 255};
        // The hue of the background at the brightness of the blocks
        auto shadow = [&] {
            auto light = [](RGB v) { return 0.3f * v.r + 0.59f * v.g + 0.11f * v.b; };
            auto base = c(Role::BgA);
            float k = light(c(Role::Fill)) / std::max(1.f, light(base));
            auto one = [k](uint8_t v) { return static_cast<uint8_t>(std::clamp(v * k, 0.f, 255.f)); };
            return RGB {one(base.r), one(base.g), one(base.b)};
        };
        switch (role) {
            case Role::Tile: return {c(role), 0.8f, false};
            case Role::Detail: return {c(role), 0.85f, false};
            case Role::Accent: return {c(role), 0.8f, true};
            case Role::Glow: return {c(role), 0.55f, true};
            case Role::BgA: return {mix(c(Role::BgA), c(Role::BgB), 0.6f), 0.8f, false};
            case Role::BgB: return {c(role), 0.3f, true};
            // Far scenery takes on the colour of the air, near scenery that of the blocks.
            case Role::Far: return {mix(p.sky, c(Role::BgA), 0.7f), 1.f, false};
            case Role::Mid: return {mix(mix(p.sky, c(Role::BgA), 0.5f), shadow(), 0.42f), 1.f, false};
            case Role::Near: return {mix(mix(p.sky, c(Role::BgA), 0.4f), shadow(), 0.74f), 1.f, false};
            case Role::Haze: return {mix(c(Role::BgB), c(Role::Glow), 0.35f), 0.42f, true};
            case Role::Light: return {mix(c(Role::Glow), c(Role::Accent), 0.3f), 0.5f, true};
            case Role::Sun: return {mix(c(Role::Glow), c(Role::Accent), 0.55f), 0.9f, false};
            case Role::SkyTop: return {mix(p.sky, black, 0.5f), 1.f, false};
            case Role::Cloud: return {mix(p.sky, white, 0.5f), 0.65f, false};
            case Role::Shade: return {mix(c(Role::Fill), black, 0.85f), 0.3f, false};
            case Role::Shine: return {mix(c(Role::Line), white, 0.3f), 0.17f, false};
            case Role::Sky: return {p.sky, 1.f, false};
            default: return {c(role), 1.f, false};
        }
    }

    int styleIndex(std::string const& key) {
        auto const& s = builtinStyles();
        for (int i = 0; i < kBuiltinStyles; ++i) if (s[i].key == key) return i;
        // Styles of older versions, which saved presets may still use
        if (key == "ninecircles" || key == "slaughterhouse") return styleIndex("hell");
        if (key == "acheron") return styleIndex("space");
        return -1;
    }

    GenerationConfig GenerationConfig::forStyle(int style) {
        GenerationConfig c;
        c.style = std::clamp(style, 0, kBuiltinStyles - 1);
        c.palette = builtinStyles()[c.style].palette;
        c.name = builtinStyles()[c.style].name;
        return c;
    }
}
