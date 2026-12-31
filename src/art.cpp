#include "art.h"
#include "battle.h"
#include <cardgfx_canvas.h>
#include <initializer_list>

namespace wb {
namespace {

// Local 24 x 24 coordinates. The drawings below are composited and packed
// at compile time, so a frame costs 288 bytes of flash and no scratch RAM.
constexpr int edge = 24;
constexpr char codes[] = ".12345678PWYCRDx";
constexpr uint16_t rgb(uint32_t color) {
    return uint16_t(((color >> 8) & 0xf800) | ((color >> 5) & 0x07e0) |
                    ((color >> 3) & 0x1f));
}

struct Palette {
    uint16_t colors[16];
    // 1..5 = body ramp, 6..8 = details. Shared highlights and outline.
    constexpr Palette(uint32_t a, uint32_t b, uint32_t c, uint32_t d,
                      uint32_t e, uint32_t f, uint32_t g, uint32_t h)
        : colors{0,rgb(a),rgb(b),rgb(c),rgb(d),rgb(e),rgb(f),rgb(g),rgb(h),
                 rgb(0xff8c99),rgb(0xfffeef),rgb(0xffdf52),rgb(0xffedb6),
                 rgb(0xff783c),rgb(0x37315b),rgb(0x111934)} {}
};

constexpr Palette palettes[] = {
    {0x325bc2,0x168ac7,0x1fcbe3,0x61f7ef,0xb7fff9,0x6c5cd2,0xb99fff,0xb2d8ff},
    {0xb43b32,0xea6421,0xffac21,0xffdb33,0xfff287,0x5e438f,0xab83ed,0xd2ddff},
    {0x06615f,0x0c9462,0x63d44a,0xb4f23d,0xe2ff9c,0x996480,0xe4ad87,0x82e7bf},
    {0x952f59,0xe2394e,0xff6645,0xff9864,0xffc48e,0x91444b,0xcf7043,0xf09d54},
    {0x3745ac,0x366eee,0x28b0ef,0x6de5fa,0xaceeff,0x1ca178,0x74e45d,0xc7fa8e},
    {0x553da1,0x8a61cd,0xaf85f1,0xd3abff,0xf1e4ff,0x108b89,0x31d8a2,0xaaffce},
};

struct Frame {
    uint8_t pixels[edge][edge/2] = {};

    constexpr uint8_t get(int x, int y) const {
        return (pixels[y][x/2] >> ((x&1)*4)) & 15;
    }
    constexpr void draw(int x, int y, std::initializer_list<const char*> rows) {
        for (auto line : rows) {
            for (int i=0; line[i]; ++i) {
                if (line[i]=='.') continue;
                uint8_t k=1;
                while (codes[k]!=line[i]) ++k;
                auto& value=pixels[y][(x+i)/2];
                int shift=((x+i)&1)*4;
                value=uint8_t((value & ~(15<<shift)) | (k<<shift));
            }
            ++y;
        }
    }
    // Expressions stay inside the face, independent of wing and foot motion.
    constexpr void eyes(int l, int r, int y, int pose) {
        if (pose == 3) {
            draw(l,y,{"x.",".x","x."});
            draw(r,y,{".x","x.",".x"});
            draw(18,0,{"..R..","..Y..","RYWYR","..Y..","..R.."});
            draw(0,2,{".Y.","YWY",".Y."});
        } else if (pose == 2) {
            draw(l-1,y,{"xx.","..x",".xx"});
            draw(r,y,{".xx","x..","xx."});
        } else {
            draw(l,y,{"Wx","xx","xx"});
            draw(r,y,{"Wx","xx","xx"});
        }
    }
};

constexpr int bob(int pose) {
    return pose == 1 ? -1 : pose == 3 ? 1 : 0;
}

// Mistfin: curled tail and swept, spotted wings behind the head.
constexpr Frame mistfin(int pose) {
    Frame f;
    const int y = bob(pose);
    if (pose == 1 || pose == 2) {
        f.draw(0,13+y,{
            ".........xx",
            "........x3x",
            "..xx...x32x",
            ".xW4x.x32x",
            ".x34xx32x",
            "..x3321x",
            "...xxxx"});
        f.draw(0,7+y,{
            "xx....................xx",
            "x4xxx...............xx4x",
            ".x534xxx..........xx54x",
            ".x344434x........x3432x",
            "..x233334x......x3321x",
            "...x261233x....x3261x",
            "....xx82222x..x228xx",
            "......xxxx......xx"});
    } else {
        f.draw(0,13+y,{
            ".........xx",
            "........x3x",
            ".......x32x",
            ".xx....x32x",
            "xW4x..x32x",
            "x43xxx32x",
            ".x23321x",
            "..xxxxx"});
        f.draw(0,4+y,{
            ".xx.................xx",
            ".x4x...............x4x",
            ".x54x.............x45x",
            ".x434x...........x434x",
            "..x434xx........x434x",
            "..x34433x......x3433x",
            "...x34334x....x3332x",
            "...x233333x..x23321x",
            "....x26233x..x2261x",
            ".....x8222x..x218x",
            "......xxxx....xxx"});
    }
    f.draw(5,3+y,{
        "..xx.......xx",
        "..x4x.....x4x",
        "..x53xxxxx34x",
        "..x3455W5543x",
        ".x33444W44433x",
        ".x3343W4W33332x",
        "x2333334333332x",
        "x2333333333333x",
        "x1233333WWW333x",
        ".x23PPWWWWWWPPx",
        ".x128WWxWWxWW8x",
        "..x128WWxxWW8x",
        "...xx1888888x",
        ".....xxxxxxx"});
    f.eyes(10,16,9+y,pose);
    return f;
}

// Sunchime: sunlight held in a gold shell with a little clapper.
constexpr Frame sunchime(int pose) {
    Frame f;
    const int y = bob(pose);
    if (pose == 1 || pose == 2) {
        f.draw(0,6+y,{
            ".xxx................xxx",
            "xWWWxx............xxWWx",
            "xWWWW8x..........x8WWWx",
            ".xW8888x........x8888x",
            "..x87777x......x7778x",
            ".xxxx66x........x66xxx",
            "xWW888x..........x88WWx",
            "x8887x............x788x",
            ".xxxx..............xxx"});
    } else {
        f.draw(1,8+y,{
            "..xxx.............xxx",
            ".xWW8x...........x8Wx",
            "xWW88x...........x88x",
            "xW877x...........x77x",
            ".x76x.............x6x",
            "..xx..............xx",
            ".xW8x............x8Wx",
            ".x87x............x78x",
            "..xx..............xx"});
    }
    f.draw(3,1+y,{
        "...xx........xx",
        "..x54x......x45x",
        "..x33x......x33x",
        "...x1xxxxxxxx1x",
        "....x34444443x",
        "...x34W55WW543x",
        "..x24W543334443x",
        ".x1345311111113x",
        ".x1443155WWW5513x",
        "x234415555555551x",
        "x21Y415555555551x",
        "x234315555555551x",
        "x12431PP55555PP1x",
        ".x13221555555511x",
        ".x1112211111111x",
        ".xDxx1x344443xxDx",
        ".xx.x235W554432xx",
        "....x1222222221x",
        ".....xxxxYxxxx",
        "........x3x",
        ".........x"});
    f.eyes(10,15,10+y,pose);
    f.draw(12,13+y,{"x.x",".x."});
    return f;
}

// Kitecap: the cap acts as a segmented leaf parachute.
constexpr Frame kitecap(int pose) {
    Frame f;
    const int y = bob(pose);
    if (pose == 1 || pose == 2) {
        f.draw(2,15+y,{
            ".xx..............xx",
            "x85x............x58x",
            ".x38x..........x83x",
            "..xxx..........xxx",
            ".....xxx.....xxx",
            "....x82x.....x28x",
            ".....xx.......xx"});
    } else {
        f.draw(3,16+y,{
            "...xx........xx",
            "..x38x......x83x",
            ".x58x........x85x",
            ".xxx..........xx",
            ".....xx.....xx",
            ".....x8x...x8x",
            "......x.....x"});
    }
    f.draw(6,11+y,{
        "x67777777776x",
        "x7CCCCCCCCC7x",
        "x7WWWWWWWWW7x",
        "x7WWWWWWWWW7x",
        "x7WWWWWWWWW7x",
        "x7WWWWWWWWW7x",
        ".xPPWWWWWWPPx",
        ".x8CCCCCCC8x",
        "..x2288882x",
        "...xxxxxxxx"});
    f.draw(12,17+y,{"xx"});
    f.eyes(9,15,14+y,pose);
    f.draw(0,1+y,{
        "............xxxx",
        "...........x445x",
        "..........x23xx",
        "........xxx2xxxx",
        "......xx44334333xx",
        "....xx455333243334xx",
        "...x45W3234532344323x",
        "..x4543234W5432344323x",
        ".x33432334544323344323x",
        ".x34322333333322333323x",
        "x2332223344443322333222x",
        "x2xxx12xxx22xxx21xxx12x",
        ".x...xx.............xx"});
    return f;
}

// Bramble: a crown of coral quills and bright amber paws.
constexpr Frame bramble(int pose) {
    Frame f;
    const int y = bob(pose);
    f.draw(0,2+y,{
        "........xx......x",
        "...xx...x4x....x4x",
        "...x4x.x433x..x43x",
        "...x43x43333xx432x",
        "....x33322334332xxxxx",
        ".xxxx33221223323xx32x",
        ".x44322133322222222x",
        "..x432234533222221x",
        "...x3234663332111x",
        "....x36C7633322111x",
        "xxxx23CC683333211x",
        "x43322C7833333211x",
        ".x432233332222211x",
        "..x32222332222111x",
        "...x33222222111111x",
        "..x432221111116666x",
        "..x221116666667776x",
        "...xxxxxx7xx77777x",
        "........x88xxxxxx",
        "........xxx"});
    f.draw(8,10+y,{
        "...xxxxxxxx",
        "..xCCWWWWCCx",
        ".xCCWWWWWWWCx",
        ".xCWWWWWWWWWCxxx",
        ".xCWWWWWWWWWWCxx",
        ".xCPPPWWWWWWCCx",
        ".xCCCCWWWWW7x",
        "..x77CCCCC7x",
        "..x88x7777x",
        "...xx77777x",
        ".....x888x",
        "......xxx"});
    f.eyes(12,17,12+y,pose);
    if (pose == 1) {
        f.draw(6,4,{"...W....W","...4",".........","......4"});
    }
    if (pose == 2) {
        f.draw(0,1,{"..xx",".xYx","xYx","xx"});
        f.draw(20,6,{"..Y.",".YWY","..Y."});
    }
    return f;
}

// Puddle: a little frog with a folded storm hood and wake-shaped cape.
constexpr Frame puddle(int pose) {
    Frame f;
    const int y = bob(pose);
    f.draw(1,1+y,{
        "...........xxx",
        "..........x45x",
        "......xxxx431x",
        "....xx45554431xx",
        "...x455443333331x",
        "..x45433xx3333xx1x",
        "..x4433x88xxxx88x2x",
        ".x4332x8778CC8778x3x",
        ".x332x877778877778x3x",
        ".x332x777777777777x3x",
        ".x332x777777777777x2x",
        ".x332x77PP788887PPx2x",
        "..x22x7888x888x888x1x",
        "...x12x8CCCxxxCCCx1x",
        "....x12x88CCCCC8x1x",
        "...x2312xxxxxxxx2x",
        ".xx433112223Y321x",
        "x4332123333YYY33x",
        "x3211x423333Y332x",
        ".xxxx3xxx22222221x",
        "....x6777xxxx7776x",
        ".....xxxx....xxxx"});
    f.eyes(9,16,9+y,pose);
    if (pose == 2) {
        f.draw(0,5,{"..x.",".x4x","xW4x",".xx."});
        f.draw(17,14,{"....xx","...x87x","..x47x",".x43x","..xx"});
    } else {
        f.draw(7,16+y,{".xx","x43x","x32x","x67x",".xx"});
    }
    return f;
}

// Whistle: a night owl with a pair of trailing green pennants.
constexpr Frame whistle(int pose) {
    Frame f;
    const int y = bob(pose);
    if (pose == 1 || pose == 2) {
        f.draw(0,8+y,{
            "xx....................xx",
            "x8xx................xx8x",
            "x788xx............xx887x",
            "x67778x..........x87776x",
            ".x6776x..........x6776x",
            "x87666x..........x66678x",
            "x67766x..........x66776x",
            ".x666x............x666x",
            "..xxx..............xxx"});
    } else {
        f.draw(2,13+y,{
            "..xxx...........xxx",
            ".x878x.........x878x",
            "x8776x.........x677x",
            "x7766x.........x667x",
            "x6766x.........x676x",
            "x66xx...........x66x",
            ".xx..............xx"});
    }
    f.draw(3,2+y,{
        ".xx.............xx",
        ".x8xx.........xx8x",
        ".x778xxxxxxxxx877x",
        "..x7634444443376x",
        "..x62343Y3433326x",
        ".x2323YYYYY332232x",
        ".x244433Y33444432x",
        ".x4555W4345WW5542x",
        ".x55WWW545WWWW552x",
        ".x5WWWWW5WWWWWW52x",
        ".x5WWWWWYYYWWWW52x",
        ".x45WWWWWRWWWW542x",
        "..x4555544555542x",
        "...x23WW44WWW32x",
        "...x245WW5WW542x",
        "...x1245WWW5421x",
        "....x124555421x",
        ".....x1122211x",
        ".....xYYxxxYYx",
        "......xx...xx"});
    if (pose == 2 || pose == 3) {
        f.eyes(7,15,10+y,pose);
    } else {
        f.draw(6,9+y,{".xxx.","xWxxx","xx67x","x767x",".xxx."});
        f.draw(14,9+y,{".xxx.","xWxxx","xx67x","x767x",".xxx."});
    }
    return f;
}

constexpr Frame sprites[][4] = {
    {mistfin(0),mistfin(1),mistfin(2),mistfin(3)},
    {sunchime(0),sunchime(1),sunchime(2),sunchime(3)},
    {kitecap(0),kitecap(1),kitecap(2),kitecap(3)},
    {bramble(0),bramble(1),bramble(2),bramble(3)},
    {puddle(0),puddle(1),puddle(2),puddle(3)},
    {whistle(0),whistle(1),whistle(2),whistle(3)}
};
static_assert(sizeof(sprites) / sizeof(*sprites) == Count);
static_assert(sizeof(palettes) / sizeof(*palettes) == Count);

} // namespace

void creature(CardGFX::Canvas& canvas, uint8_t id, int x, int y, bool right,
              uint8_t pose, int size) {
    if (!canvas.valid() || id >= Count || pose >= 4 || (size != 24 && size != 48)) return;
    const Frame& sprite = sprites[id][pose];
    const int scale = size / edge;
    // Coalesce runs of one color. Mirror each whole run for left-facing art.
    for (int row = 0; row < edge; ++row) {
        for (int i = 0; i < edge;) {
            int start = i;
            uint8_t shade = sprite.get(i++, row);
            while (i < edge && sprite.get(i, row) == shade) ++i;
            if (!shade) continue;
            const int col = right ? start : edge - i;
            canvas.fillRect(x + col * scale, y + row * scale,
                            (i - start) * scale, scale, palettes[id].colors[shade]);
        }
    }
}
} // namespace wb
