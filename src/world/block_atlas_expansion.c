#include "world/block_atlas_artwork_internal.h"

static Color ExpansionLayered(Color base, Color band, int y,
                              unsigned int hash, int spacing)
{
    Color color = AtlasColorWithNoise(base, 14, hash);
    if ((y + (int)(hash % 3u)) % spacing == 0) {
        color = AtlasColorWithNoise(band, 8, hash);
    }
    return color;
}

static Color LandscapeSoil(BlockTexture texture, int x, int y, unsigned hash)
{
    if (texture == TEX_WET_SAND) {
        static const int drift[] = {0, 1, 2, 1, 0, -1, -1, 0};
        int ripple = (y + drift[x / 2] + 8) % 8;
        Color sand = ripple == 0 ? (Color){192, 168, 124, 255}
                   : ripple == 1 ? (Color){152, 126, 89, 255}
                                 : (Color){175, 150, 105, 255};
        return AtlasColorWithNoise(sand, 8, hash);
    }
    if (texture == TEX_RIVER_PEBBLES) {
        static const Color stones[] = {{155, 150, 130, 255}, {130, 141, 143, 255},
                                       {172, 151, 131, 255}, {103, 117, 121, 255}};
        int row = y / 4, u = (x + row * 3) % 16;
        int dx = (u % 8) * 2 - 7, dy = (y % 4) * 2 - 3;
        Color stone = stones[(row * 3 + u / 8) % 4];
        if (dx*dx + 4*dy*dy > 56) stone = (Color){82, 85, 81, 255};
        else if (dy == -3) stone = (Color){191, 187, 164, 255};
        return AtlasColorWithNoise(stone, 7, hash);
    }
    if (texture == TEX_CRACKED_MUD) {
        static const int fracture[] = {0, 0, 1, 2, 2, 1, 1, 0};
        int seam = (x + fracture[y % 8]) % 8;
        bool gap = seam == 0 || (y + 3 * (x / 8) + fracture[x % 8]) % 8 == 3;
        Color clay = gap ? (Color){94, 67, 48, 255} : (Color){161, 119, 82, 255};
        return AtlasColorWithNoise(clay, 10, hash);
    }
    static const int root[] = {4, 4, 5, 6, 6, 6, 7, 8, 8, 7, 7, 7, 6, 6, 5, 4};
    int dx = x - root[y];
    bool fork = (y >= 4 && x + y == 10) || (y > 7 && x == y);
    Color dirt = fork || dx == 0 ? (Color){172, 121, 64, 255}
               : dx == 1 ? (Color){87, 52, 32, 255} : (Color){117, 75, 46, 255};
    return AtlasColorWithNoise(dirt, 14, hash);
}

/* Pixel art is anchored at the bottom of each crossed plane. The last two
 * motifs lie flat, so their transparent margins separate adjacent patches. */
static Color LandscapePlant(BlockTexture texture, int x, int y, unsigned hash)
{
    static const char art[][16][17] = {
        [TEX_DAISY - TEX_DAISY] = {
            "................", "................", ".......ww.......", ".....wwwww......",
            "......wyyww.....", ".....wwyyw......", "......www.......", ".......s...ww...",
            ".......s..wyww..", "...ll..s...ww...", "....gg.s..s.....", ".....ggs.sgll...",
            ".......sgg......", ".......sg.......", "......ggs.......", ".......ss.......",
        },
        [TEX_BUTTERCUP - TEX_DAISY] = {
            "................", "................", "................", "................",
            "....yy..........", "..yyYYy.........", "...YYYy...yy....", "....yg..yyYYy...",
            ".....s...yYY....", "......s..sg.....", "..l...s..s......", "..gl..s.s..ll...",
            "...gg.s.s.gg....", "....ggssgg......", "......ss........", "......ss........",
        },
        [TEX_CORNFLOWER - TEX_DAISY] = {
            "................", "................", "......b.b.......", ".....bbBbb......",
            "....bBBbBBb.....", ".....bBBBb......", "......bgB.......", ".......s...bb...",
            ".......s..bBBb..", "..g....s...gs...", "..lg...s..sg....", "...lg..s.sg.....",
            "....gg.sgg......", "......gss.......", ".......ss.......", ".......ss.......",
        },
        [TEX_POPPY - TEX_DAISY] = {
            "................", "................", "................", ".....rr..rr.....",
            "....rRRrrRRr....", "....rRRRRRRr....", ".....rRkkRr.....", "......rkkg......",
            ".......g........", ".......s...g....", "....g..s..gl....", "...glg.s.gg.....",
            ".....ggsgg......", ".......s........", "......gs........", ".......s........",
        },
        [TEX_LUPINE - TEX_DAISY] = {
            ".......p........", "......Ppp.......", ".......Pp.......", "......pPpp......",
            ".....PppPp......", "......pPppp.....", ".....pPpPp......", "......pgpp......",
            ".......s....p...", ".......s...Ppp..", "...l...s...gp...", "....gl.s..gs....",
            ".....ggs.gg.....", "..lll.ggsgll....", "....gggsgg......", ".......ss.......",
        },
        [TEX_WILD_STRAWBERRY - TEX_DAISY] = {
            "................", "................", "................", "................",
            "................", "......ll........", ".....lggl..ww...", "...ll.ggl.wyw...",
            "..lgglsgg..ws...", "..gggg.s.llg....", "....sg.sglgg....", "...rrsgsggg.....",
            "..rRrrsg.rr.....", "...rr.sgRrrr....", "....ggsg.rr.....", "......s.........",
        },
        [TEX_BERRY_BUSH - TEX_DAISY] = {
            "................", "................", "................", "................",
            "......ggll......", ".....lgllg......", "..gllgggRgg.....", "..ggRggggrgll...",
            ".lgrrgllggggl...", "..ggglgggRggg...", ".lggggRgggrgg...", ".ggglgrgggllgg..",
            "..ggrgggggggg...", "....ggdgggg.....", "......ddg.......", ".......d........",
        },
        [TEX_WOOD_SORREL - TEX_DAISY] = {
            "................", "................", "................", "................",
            "................", "................", "................", "....ww..........",
            "....wyp...ll....", "..ll.ws..llll...", ".lggl.s.lgggl...", "..ggl.s..ggg....",
            "...gs.s.sg.ll...", "....gs.ss.ggl...", "......ssgggg....", ".......s........",
        },
        [TEX_CHANTERELLE - TEX_DAISY] = {
            "................", "................", "................", "................",
            "................", "................", "................", "....y..yy.......",
            "...yYyyYYy......", "..yYYYYYYYy.....", "...ooYYooo......", ".....oo...yy....",
            ".....wo..yYYy...", ".....wo...oo....", "....wwwo..wo....", "....wwwo..wo....",
        },
        [TEX_DRY_GRASS - TEX_DAISY] = {
            "................", "................", "................", "................",
            "................", "....t.....t.....", "....Tt...tT.....", "....T....T..t...",
            "..t..T...t.tT...", "..T..t..T..t....", "...T.t..t.t.....", "..t.T.t.t.t.....",
            "...t.Ttt.t......", "....ttttt.......", ".....tttt.......", "......tt........",
        },
        [TEX_DESERT_SCRUB - TEX_DAISY] = {
            "................", "................", "................", "................",
            "................", "................", "......t.........", "...t..d...tT....",
            "..T.d.d..td.....", "..dt.dd.tt...t..", "...dd.ddd..tt...", "....d.dd..td....",
            "..tt.dddd.d.....", "...dd.dddd......", ".....ddd........", "......dd........",
        },
        [TEX_CATTAIL - TEX_DAISY] = {
            "................", "....d...........", "....o....d......", "....o....o......",
            "....o....o......", "....o....o..l...", "....s....o..g...", "..l.s....s.g....",
            "..g.s..l.s.g....", "...gs..g.sg.....", "...gs..g.sg.....", "....gs.gsg......",
            "....gs.gsg......", ".....gsgsg......", "......gsg.......", "......gsg.......",
        },
        [TEX_MARSH_IRIS - TEX_DAISY] = {
            "................", "................", "......pp........", ".....pPPp.......",
            "....pPPPpp......", "....PpyypP......", "....p.ys.p......", ".......s...l....",
            "..l....s..g.....", "..g....s..g.....", "..lg...s.gg.....", "...gl..s.g......",
            "....g..sg.......", "....gg.sg.......", ".....ggsg.......", "......gsg.......",
        },
        [TEX_EELGRASS - TEX_DAISY] = {
            "................", "................", "................", ".........e......",
            "........e.......", "....e...e.......", "....E...E..e....", ".....E...E.e....",
            ".....E...E..e...", "..e...E..E..E...", "..E...E..E.E....", "..EE.E..E.E.....",
            "...E.E..E.E.....", "...EE.E.EE......", "....EEEEE.......", ".....EEE........",
        },
        [TEX_PINE_LITTER - TEX_DAISY] = {
            "................", "..t.......o.....", "....t....o......", ".....t..o...tt..",
            "..oo.......t....", "....oo...t......", "......o.t.......", "..t....t....o...",
            "...t.......o....", "....t.oooo......", "...t......o.....", "..t....t...o....",
            "......t.....o...", ".....t...tt.....", "...........t....", "................",
        },
        [TEX_CLOVER - TEX_DAISY] = {
            "................", "........ll......", "..ll...lgll.....", ".lgll...gg......",
            "..ggll.gggl.....", "..glgg..gg......", ".....g...s..ll..", ".......lg..lgg..",
            "..ll..lggl..gg..", ".lggl..gg..gl...", "..gg..ggll......", "..ggl..gg..ww...",
            "...g......wyw...", "......ll...w....", ".....lgg........", "................",
        },
    };
    static const Color palette[128] = {
        ['g'] = {54, 114, 54, 255}, ['l'] = {129, 175, 70, 255}, ['s'] = {69, 118, 49, 255},
        ['e'] = {70, 171, 123, 255}, ['E'] = {32, 111, 86, 255}, ['w'] = {250, 243, 214, 255},
        ['y'] = {255, 221, 66, 255}, ['Y'] = {238, 160, 25, 255}, ['o'] = {179, 96, 33, 255},
        ['b'] = {113, 168, 255, 255}, ['B'] = {50, 87, 195, 255}, ['k'] = {62, 39, 52, 255},
        ['r'] = {248, 74, 46, 255}, ['R'] = {174, 32, 49, 255}, ['p'] = {195, 152, 243, 255},
        ['P'] = {120, 76, 178, 255}, ['d'] = {96, 66, 41, 255}, ['t'] = {180, 135, 64, 255},
        ['T'] = {223, 193, 111, 255}
    };
    Color pixel = palette[(unsigned char)art[texture - TEX_DAISY][y][x]];
    return pixel.a ? AtlasColorWithNoise(pixel, 8, hash) : BLANK;
}

Color BlockExpansionAtlasPixel(BlockTexture texture, int x, int y,
                                unsigned int hash)
{
    if (texture >= TEX_WET_SAND && texture <= TEX_ROOTED_DIRT)
        return LandscapeSoil(texture, x, y, hash);
    if (texture >= TEX_DAISY && texture <= TEX_CLOVER)
        return LandscapePlant(texture, x, y, hash);
    switch (texture) {
    case TEX_ANDESITE: {
        Color color = AtlasColorWithNoise((Color){ 105, 108, 109, 255 }, 15,
                                          hash);
        if (hash % 13u == 0u) color = (Color){ 71, 75, 77, 255 };
        if (hash % 19u == 0u) color = (Color){ 145, 145, 139, 255 };
        return color;
    }
    case TEX_DIORITE: {
        Color color = AtlasColorWithNoise((Color){ 165, 166, 162, 255 }, 12,
                                          hash);
        if (hash % 7u == 0u) color = (Color){ 67, 71, 73, 255 };
        if (hash % 11u == 0u) color = (Color){ 220, 216, 205, 255 };
        return color;
    }
    case TEX_RHYOLITE: {
        Color color = AtlasColorWithNoise((Color){ 157, 132, 121, 255 }, 15,
                                          hash);
        if ((x + y + (int)(hash % 4u)) % 11 == 0) {
            color = (Color){ 205, 180, 165, 255 };
        }
        if (hash % 23u == 0u) color = (Color){ 104, 86, 85, 255 };
        return color;
    }
    case TEX_TUFF:
        if (hash % 9u == 0u) return (Color){ 75, 72, 67, 255 };
        if (hash % 13u == 0u) return (Color){ 187, 174, 145, 255 };
        return AtlasColorWithNoise((Color){ 132, 126, 109, 255 }, 20, hash);
    case TEX_SCHIST: {
        int foliation = (x + y * 2 + (int)(hash % 4u)) % 7;
        Color base = foliation < 2 ? (Color){ 66, 70, 66, 255 }
                                   : (Color){ 112, 115, 102, 255 };
        Color color = AtlasColorWithNoise(base, 10, hash);
        if (foliation == 4 && hash % 3u == 0u) {
            color = (Color){ 174, 166, 132, 255 };
        }
        return color;
    }
    case TEX_SLATE:
        return ExpansionLayered((Color){ 69, 79, 85, 255 },
                                (Color){ 42, 51, 57, 255 }, y, hash, 4);
    case TEX_SERPENTINITE: {
        Color color = AtlasColorWithNoise((Color){ 74, 108, 78, 255 }, 15,
                                          hash);
        int vein = (x * 2 + y + (int)(hash % 7u)) % 13;
        if (vein < 2) color = (Color){ 153, 176, 135, 255 };
        if (hash % 31u == 0u) color = (Color){ 36, 63, 49, 255 };
        return color;
    }
    case TEX_DOLOMITE:
        return ExpansionLayered((Color){ 180, 174, 159, 255 },
                                (Color){ 142, 136, 125, 255 }, y, hash, 7);
    case TEX_GYPSUM: {
        Color color = AtlasColorWithNoise((Color){ 222, 216, 205, 255 }, 7,
                                          hash);
        if ((x + y * 3 + (int)(hash % 5u)) % 11 < 2) {
            color = (Color){ 247, 241, 231, 255 };
        }
        if (hash % 29u == 0u) color = (Color){ 183, 173, 168, 255 };
        return color;
    }
    case TEX_TRAVERTINE:
        return ExpansionLayered((Color){ 198, 177, 137, 255 },
                                (Color){ 156, 130, 94, 255 }, y, hash, 5);
    case TEX_BAUXITE: {
        Color color = AtlasColorWithNoise((Color){ 156, 75, 49, 255 }, 20,
                                          hash);
        if (hash % 7u == 0u) color = (Color){ 92, 50, 39, 255 };
        if (hash % 17u == 0u) color = (Color){ 211, 119, 67, 255 };
        return color;
    }
    case TEX_HEMATITE_ORE: {
        Color color = AtlasColorWithNoise((Color){ 95, 94, 91, 255 }, 15,
                                          hash);
        if (hash % 8u == 0u) color = (Color){ 132, 65, 55, 255 };
        if (hash % 27u == 0u) color = (Color){ 192, 91, 66, 255 };
        return color;
    }
    case TEX_MAGNETITE_ORE: {
        Color color = AtlasColorWithNoise((Color){ 86, 90, 91, 255 }, 13,
                                          hash);
        if (hash % 7u == 0u) color = (Color){ 32, 38, 41, 255 };
        if (hash % 29u == 0u) color = (Color){ 132, 139, 141, 255 };
        return color;
    }
    case TEX_PHOSPHATE_ROCK:
        if (hash % 11u == 0u) return (Color){ 184, 172, 120, 255 };
        if (hash % 23u == 0u) return (Color){ 77, 76, 61, 255 };
        return AtlasColorWithNoise((Color){ 141, 132, 99, 255 }, 14, hash);
    case TEX_CHERNOZEM: {
        Color color = AtlasColorWithNoise((Color){ 48, 40, 31, 255 }, 12,
                                          hash);
        if (hash % 13u == 0u) color = (Color){ 84, 67, 44, 255 };
        return color;
    }
    case TEX_TERRA_ROSSA:
        return ExpansionLayered((Color){ 134, 51, 34, 255 },
                                (Color){ 93, 38, 30, 255 }, y, hash, 6);
    case TEX_ALLUVIUM:
        return ExpansionLayered((Color){ 126, 108, 80, 255 },
                                (Color){ 90, 83, 68, 255 }, y, hash, 4);
    case TEX_LEAF_LITTER: {
        // Keep the edges sparse so isolated litter blocks blend into the grass.
        static const char leaves[16][17] = {
            "                ",
            "    g      a    ",
            "   gg     aao   ",
            "  gg     aoo    ",
            "         oo     ",
            "   o      s   g ",
            "   oaa       gg ",
            "    oaa         ",
            "     ss    ggg  ",
            "         sgg    ",
            "  aao           ",
            "  ao       oo   ",
            "  s       oaa   ",
            "      gg    a   ",
            "     gg         ",
            "                "
        };
        Color base;
        switch (leaves[y][x]) {
        case 'a': base = (Color){ 193, 139, 59, 255 }; break;
        case 'o': base = (Color){ 147, 91, 42, 255 }; break;
        case 'g': base = (Color){ 125, 129, 55, 255 }; break;
        case 's': base = (Color){ 96, 71, 40, 255 }; break;
        default: return (Color){ 0, 0, 0, 0 };
        }
        return AtlasColorWithNoise(base, 7, hash);
    }
    case TEX_HUMUS:
        if (hash % 9u == 0u) return (Color){ 91, 65, 39, 255 };
        return AtlasColorWithNoise((Color){ 55, 43, 30, 255 }, 11, hash);
    case TEX_COMPOST:
        if (hash % 7u == 0u) return (Color){ 112, 82, 46, 255 };
        if (hash % 17u == 0u) return (Color){ 43, 52, 29, 255 };
        return AtlasColorWithNoise((Color){ 72, 54, 35, 255 }, 14, hash);
    case TEX_SHELL_BED: {
        Color color = AtlasColorWithNoise((Color){ 203, 192, 163, 255 }, 11,
                                          hash);
        if ((x * 2 + y + (int)(hash % 5u)) % 9 < 2) {
            color = (Color){ 239, 226, 196, 255 };
        }
        if (hash % 31u == 0u) color = (Color){ 126, 111, 91, 255 };
        return color;
    }
    case TEX_CORAL_LIMESTONE: {
        Color color = AtlasColorWithNoise((Color){ 196, 181, 154, 255 }, 12,
                                          hash);
        int fossil = (x - 8) * (x - 8) + (y - 8) * (y - 8);
        if ((fossil + (int)(hash % 11u)) % 19 < 3) {
            color = (Color){ 224, 203, 169, 255 };
        }
        return color;
    }
    case TEX_GUANO:
        if (hash % 8u == 0u) return (Color){ 218, 207, 167, 255 };
        if (hash % 19u == 0u) return (Color){ 105, 98, 73, 255 };
        return AtlasColorWithNoise((Color){ 177, 164, 121, 255 }, 18, hash);
    case TEX_CHARRED_WOOD: {
        Color color = AtlasColorWithNoise(
            x % 4 == 0 ? (Color){ 18, 20, 20, 255 }
                       : (Color){ 43, 34, 28, 255 }, 9, hash);
        if (hash % 23u == 0u) color = (Color){ 101, 55, 31, 255 };
        return color;
    }
    case TEX_CHARCOAL:
        if (hash % 7u == 0u) return (Color){ 58, 59, 56, 255 };
        if (hash % 19u == 0u) return (Color){ 11, 14, 15, 255 };
        return AtlasColorWithNoise((Color){ 31, 31, 29, 255 }, 10, hash);
    case TEX_FIRE_ASH:
        if (hash % 9u == 0u) return (Color){ 105, 102, 97, 255 };
        if (hash % 17u == 0u) return (Color){ 196, 191, 181, 255 };
        return AtlasColorWithNoise((Color){ 151, 147, 139, 255 }, 12, hash);
    default:
        return MAGENTA;
    }
}
