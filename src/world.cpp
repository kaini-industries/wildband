#include "world.h"
#include <algorithm>
#include <cstdlib>

namespace wb::world {
namespace {
// Cells are 16 px. Multi-tile landmarks are drawn from their lower middle
// cell, H blocks the rest of the footprint. B and Z are the two bridge axes.
constexpr const char tiles[][Width+1] = {
    "TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT",
    "TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT",
    "TTTT....TTT****TTTT...***TTTT..rr...***r.TT",
    "TTTT..~~~..****TTT..*****TTT.....T..***..TT",
    "TTT..=BBB==****.T...*****TrTS.======...TTTT",
    "TT..HHH=~T=========.**=========..FF=FF.F.TT",
    "TTr~HLH=~~TTTTT=**==S==.....*****..=HHH=.TT",
    "TT~~====~~TTTTT=**=**.TTTT.T*****..=HWH..TT",
    "TT~~~FF~~~~TTTT=**=***TTTTTT..***======.rTT",
    "TT~~~~~~~~~~T===TT=***TTTTTTT.T..=.TTT...TT",
    "TT***~~~~~~~T=TTTT=.....~~~~rr.===TTTTTT.TT",
    "TT***~~~~~~~~=TTT.====~~~~~~...=**TTTTTTTTT",
    "TT***~~~~~~~~==TFHHHT=..~***.TT=**TTTrTTTTT",
    "TT.**=~~~~~~~~~SFHhH.=S*****.TF=*****T...TT",
    "TT.======BBBBB========.*****.===**=====.TTT",
    "TTT=S.rTT~~~~~=~~.=..=.*****S=....=.S.~..TT",
    "TTT=.TTTTT~T~~=~~~TFF==============.~~~~~TT",
    "TT*=**TTTTTTTT=~~~~TT=F.FT...T.***=r..~TTTT",
    "TT*.**TTTT.**T=~~~~~~Z~TTT.TTTT***==...TTTT",
    "TT*=**TTTr***T=.~~~~~Z~..rTrTTT***....TTTTT",
    "TT.=====BBB=*.=...~~S=.****TTTT=====.TTTTTT",
    "TT...==~~~============.****TTTT=FFF..****TT",
    "TTTT.T.~~~~TTT.*****HHH**TTTTTT=TTTT.****TT",
    "TTTT.T.~~~TTTTT*****HRH**TTTTTT=TTTrT***TTT",
    "TTTTTT.T~~~TTT.******=.rrTTTTT...TTTr.**TTT",
    "TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT",
    "TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT",
};
static_assert(sizeof(tiles)/sizeof(tiles[0]) == Height, "Incomplete trail map");

// Overlay existing obstacles so every historic save still lands on exactly
// the same terrain. Only the last site, the introductory patch, is walkable.
struct Site { int x,y; };
constexpr Site sites[] = {
    {20,16},{8,15},{9,19},{9,5},{16,4},{33,5},{35,17},{30,22},{18,20},
    {26,4},{2,6},{40,8},{23,14}
};
constexpr int firstCache=9, firstGrass=12;
static_assert(sizeof(sites)/sizeof(sites[0])==firstGrass+1, "Incomplete trail sites");
constexpr int dx[]={0,-1,1,0}, dy[]={1,0,0,-1};

int siteAt(int x,int y) {
    for (int i=0;i<firstGrass;++i)
        if (x==sites[i].x && y==sites[i].y) return i;
    return -1;
}
} // namespace

int siteX(int goal) { return unsigned(goal)<=firstGrass ? sites[goal].x : -1; }
int siteY(int goal) { return unsigned(goal)<=firstGrass ? sites[goal].y : -1; }

char terrainAt(int x, int y) {
    if (unsigned(x) >= Width || unsigned(y) >= Height) return 'T';
    return tiles[y][x];
}

bool walkable(int x, int y) {
    switch (terrainAt(x,y)) {
        case '.': case '=': case 'B': case 'Z': case '*': return true;
        default: return false;
    }
}
bool wild(int x, int y) { return terrainAt(x,y)=='*'; }
Weather region(int x, int) {
    return x<14 ? Weather::Rain : x<28 ? Weather::Sun : Weather::Gale;
}
const char* area(int x, int y) {
    constexpr const char* names[] = {"Ember Meadow", "Mirror Lake", "Kite Ridge"};
    return names[int(region(x,y))];
}
const char* hint(int x, int y) {
    if (!walkable(x,y)) return nullptr;
    struct Point { int x,y; const char* text; };
    constexpr Point signs[] = {
        {22,13,"Head east into the tall grass."},
        {15,13,"Cross west to Mirror Lake."},
        {28,15,"Kite Ridge. Watch for Whistle!"},
        {20,6,"Sunchime loves the sunny meadow."},
        {4,15,"Look for Mistfin in the reeds."},
        {36,15,"The mill turns in the north."},
        {28,4,"Kitecap rides the ridge winds."},
        {20,20,"South to the old relay tower."}
    };
    for (const Point& p : signs) {
        if (std::abs(x-p.x)<=1 && std::abs(y-p.y)<=1) return p.text;
    }
    if (x>=16 && x<=20 && y>=11 && y<=14) return "Base camp. The lake lies west.";
    if (x>=3 && x<=7 && y>=4 && y<=7) return "Puddle sings beneath the beacon.";
    if (x>=35 && x<=39 && y>=5 && y<=8) return "The mill hums to a windy tune.";
    if (x>=19 && x<=23 && y>=21 && y<=24) return "Dawn's raft is west of the tower.";
    return nullptr;
}

namespace {
bool inReach(int x,int y,int goal) {
    const auto& s=sites[goal];
    return std::abs(x-s.x)<=1 && std::abs(y-s.y)<=1 &&
           walkable(x,y) && !wild(x,y) && !hint(x,y);
}

// Build directions backwards from all valid approaches at once. Fill the
// safe roads first, then connect grass and isolated clearings to this network.
// This avoids steering the player into a wild fight on the way to a trainer.
void chart(int goal,int8_t* steps) {
    uint16_t queue[Height*Width];
    int count=0;
    auto visit=[&](int x,int y,int direction) {
        const int key=y*Width+x;
        steps[key]=direction;
        queue[count++]=key;
    };
    std::fill(steps,steps+Height*Width,-1);
    const auto& s=sites[goal];
    if (goal==firstGrass) visit(s.x,s.y,4); // 4 marks an arrived tile.
    else for (int y=s.y-1;y<=s.y+1;++y) for (int x=s.x-1;x<=s.x+1;++x)
        if (inReach(x,y,goal)) visit(x,y,4);
    for (int pass=0;pass<2;++pass) for (int i=0;i<count;++i) {
        const int x=queue[i]%Width,y=queue[i]/Width;
        for (int d=0;d<4;++d) {
            const int a=x-dx[d],b=y-dy[d];
            if (walkable(a,b) && steps[b*Width+a]<0 && (pass || !wild(a,b)))
                visit(a,b,d);
        }
    }
}
} // namespace

int trainer(int x,int y) {
    if (!walkable(x,y)) return -1;
    for (int i=0;i<firstCache;++i) if (inReach(x,y,i)) return i;
    return -1;
}

int cache(int x,int y) {
    if (!walkable(x,y)) return -1;
    for (int i=firstCache;i<firstGrass;++i) if (inReach(x,y,i)) return i-firstCache;
    return -1;
}

int nextStep(int x,int y,int goal) {
    if (!walkable(x,y) || unsigned(goal)>firstGrass) return -1;
    static int lastGoal=-1;
    static int8_t steps[Height*Width];
    if (goal!=lastGoal) {
        chart(goal,steps);
        lastGoal=goal;
    }
    const int direction=steps[y*Width+x];
    return direction==4 ? -1 : direction;
}

namespace {
using Color = uint16_t;
constexpr Color rgb(unsigned c) {
    return ((c >> 8) & 0xf800) | ((c >> 5) & 0x07e0) | ((c >> 3) & 31);
}
constexpr Color ink=rgb(0x17213d), cream=rgb(0xfff6cb), gold=rgb(0xffd54d),
    red=rgb(0xdf4947), coral=rgb(0xff8655), ochre=rgb(0xd88b48),
    earth=rgb(0x915044), wine=rgb(0x562e42), wood=rgb(0xf7bf68),
    sky=rgb(0x78e9fa), blue=rgb(0x237cac), steel=rgb(0x466083),
    rock=rgb(0x829db0), silver=rgb(0xbed8d6);
struct Palette {
    Color field, speck, light, shade, deep, leaf, frond, tip, petal;
};
constexpr Palette colors[] = {
    {rgb(0x96d965),rgb(0x70bf59),rgb(0xc6e970),rgb(0x51a55b),rgb(0x215850),
     rgb(0x258155),rgb(0x5cbb45),rgb(0xb6e344),rgb(0xfa6242)},
    {rgb(0x63cba4),rgb(0x51b499),rgb(0x9ee486),rgb(0x379486),rgb(0x164967),
     rgb(0x236c85),rgb(0x299f91),rgb(0x7bddaa),rgb(0xff99bb)},
    {rgb(0xeaca71),rgb(0xd4ad66),rgb(0xffe789),rgb(0xbf8951),rgb(0x673f61),
     rgb(0xa4595e),rgb(0xe28048),rgb(0xffbe57),rgb(0xbc5ee3)},
};
// Wild patches on the dry ridge grow violet reeds.
const Palette& grassColors(Weather sky) {
    static constexpr Palette reed{0,0,0,0,rgb(0x504069),rgb(0x72518d),
                                 rgb(0xb484d3),rgb(0xffc7d8),0};
    return sky==Weather::Gale ? reed : colors[int(sky)];
}
// Clip directly to the viewport. A single dirty rectangle covers the frame.
struct Paint {
    CardGFX::Canvas& c;
    int right, bottom;
    explicit Paint(CardGFX::Canvas& canvas) : c(canvas),
        right(std::min<int>(240,canvas.width())),bottom(std::min<int>(120,canvas.height())) {}
    void pixel(int x, int y, Color color) {
        if (x>=0 && x<right && y>=14 && y<bottom) c.row(y)[x]=color;
    }
    void box(int x, int y, int w, int h, Color color) {
        const int x1=std::max(x,0), x2=std::min(right,x+w);
        if (x2<=x1) return;
        const int y2=std::min(bottom,y+h);
        for (int j=std::max(y,14); j<y2; ++j) {
            Color* row=c.row(j);
            std::fill(row+x1,row+x2,color);
        }
    }
    void bar(int x, int y, int w, Color color) { box(x,y,w,1,color); }
    template <unsigned N, unsigned M>
    void sprite(int x, int y, const char (&rows)[N][M], const Color* palette, bool flip=false) {
        for (int j=0; j<int(N); ++j) {
            if (j+y<14 || j+y>=bottom) continue;
            for (int i=0;i<int(M)-1;++i) {
                const char s=rows[j][flip?M-2-i:i];
                if (s>='a') pixel(x+i,y+j,palette[s-'a']);
            }
        }
    }
};

unsigned variant(int x, int y) {
    unsigned h=unsigned(x)*37u+unsigned(y)*139u;
    h=(h^(h>>3))*0x9e3779b9u;
    return h^(h>>12);
}

void flower(Paint& p, int x, int y, Color bloom, Color leaf) {
    p.bar(x-2,y+2,4,leaf);
    p.box(x-1,y-1,2,3,bloom);
    p.bar(x-2,y,4,cream);
    p.pixel(x,y,gold);
}

void terrain(Paint& p, int x, int y, const Palette& pal, unsigned v) {
    p.box(x,y,16,16,pal.field);
    for (int i=0;i<4;i++) {
        const int a=x+((v>>(i*5))&7)+(i%2)*7;
        const int b=y+((v>>(i*5+3))&7)+(i/2)*7;
        p.bar(a,b,2,i==1?pal.light:pal.speck);
        if (!i) { p.pixel(a-1,b-1,pal.speck); p.pixel(a+2,b-1,pal.speck); }
    }
    if (v%6==0) {
        flower(p,x+5,y+4,pal.petal,pal.shade);
        flower(p,x+11,y+9,cream,pal.shade);
    } else if (v%7==0) {
        p.bar(x+4,y+9,5,pal.speck);
        p.bar(x+5,y+8,2,cream);
        p.bar(x+10,y+6,2,pal.speck);
    }
}

bool route(char t) { return t=='=' || t=='B' || t=='Z'; }
void road(Paint& p, int x, int y, int tx, int ty, unsigned v) {
    constexpr Color sand=rgb(0xf9d187), light=rgb(0xffeaab), edge=rgb(0xd89962);
    const bool left=!route(terrainAt(tx-1,ty)), right=!route(terrainAt(tx+1,ty)),
        top=!route(terrainAt(tx,ty-1)), bottom=!route(terrainAt(tx,ty+1));
    const int a=x+left, w=16-left-right;
    p.box(a,y+top,w,16-top-bottom,sand);
    if (left) p.box(a,y,1,16,edge);
    if (right) p.box(x+14,y,1,16,edge);
    if (top) {
        p.bar(a,y+1,w,edge);
        p.bar(a+1,y+2,w-2,light);
        p.bar(x+4+(v&3),y,3,edge);
    }
    if (bottom) {
        p.bar(a,y+14,w,edge);
        p.bar(x+5+(v%7),y+15,3,edge);
    }
    const int dx=v%6, dy=(v>>8)%4;
    p.bar(x+3+dx,y+4+dy,3,wood);
    p.bar(x+9-dx,y+10-dy,2,light);
    if ((v&3)==0) {
        p.bar(x+10,y+9,3,edge);
        p.pixel(x+11,y+8,light);
    }
}

void water(Paint& p,int x,int y,int tx,int ty,unsigned v,uint32_t ms) {
    constexpr Color wave=rgb(0x50c7da), deep=rgb(0x368fcc), foam=rgb(0x99eddb);
    const auto shore=[](int a,int b) {
        const char t=terrainAt(a,b);
        return t!='~' && t!='B' && t!='Z';
    };
    p.box(x,y,16,16,deep);
    for (int j=0;j<2;j++) {
        int i=x+2+((v>>(j*4))&7);
        int h=y+3+7*j+((v>>(j+8))&3);
        int t=(ms/440+v+j*2)%4;
        p.bar(i,h,4,wave); p.bar(i+3,h-1,3,wave);
        if (t==0) p.bar(i+1,h-1,2,foam);
        if (t==1) p.bar(i+4,h-2,2,foam);
    }
    if (shore(tx,ty-1)) {
        p.box(x,y,16,4,blue);
        p.bar(x,y,16,earth); p.bar(x,y+1,16,steel);
        p.bar(x,y+4,16,wave); p.bar(x+v%9,y+4,4,foam);
    }
    if (shore(tx,ty+1)) {
        p.box(x,y+13,16,3,wave);
        p.bar(x,y+14,16,foam); p.bar(x,y+15,16,blue);
    }
    if (shore(tx-1,ty)) {
        p.box(x,y,2,16,blue); p.box(x+2,y+2,1,11,wave);
    }
    if (shore(tx+1,ty)) {
        p.box(x+14,y,2,16,wave); p.box(x+15,y,1,16,blue);
    }
    if (v%8==0) {
        p.box(x+5,y+8,8,4,blue);p.box(x+4,y+7,9,3,colors[0].leaf);
        p.box(x+5,y+6,7,3,colors[0].frond);
        p.bar(x+10,y+8,3,deep);
        if (v&64) flower(p,x+6,y+5,rgb(0xff97af),colors[0].leaf);
    }
}

void bridge(Paint& p,int x,int y,bool vertical) {
    p.box(x,y,16,16,blue);
    for(int i=0;i<16;i+=4) {
        if (vertical) {
            p.box(x+1,y+i,14,4,earth);p.box(x+2,y+i,12,3,wood);
            p.bar(x+3,y+i,10,cream);
        } else {
            p.box(x+i,y+1,4,14,earth);p.box(x+i,y+2,3,12,wood);
            p.box(x+i,y+3,1,10,cream);
        }
    }
    for(int i : {1,13}) {
        if (vertical) {
            p.box(x+i,y,2,16,wine); p.box(x+i,y,1,16,ochre);
            p.box(x+i-1,y+5,4,5,earth); p.box(x+i,y+5,2,2,wood);
        } else {
            p.box(x,y+i,16,2,wine); p.bar(x,y+i,16,ochre);
            p.box(x+5,y+i-2,4,5,earth); p.box(x+6,y+i-2,2,2,wood);
        }
    }
}

// Blades overlap at their base. Their tips ripple from one patch to the next.
void grass(Paint& p,int x,int y,const Palette& pal,unsigned v,uint32_t ms) {
    p.box(x,y,16,16,pal.leaf);
    for(int k=0;k<4;++k) {
        const int a=x+(k%2)*8,b=y+7+(k/2)*8;
        int lean=((ms/380+v+k/2)%4==0), stem=2+((v>>(k*3))%3);
        int rise=(v>>(k*4))&1;
        p.box(a+1,b-2,6,3,pal.deep);
        p.bar(a,b-3,8,pal.deep);
        p.box(a+stem,b-6+rise,2,5-rise,pal.frond);
        p.box(a+1,b-4,2,3,pal.frond); p.box(a+5,b-4,2,3,pal.frond);
        p.bar(a,b-5,2,pal.tip); p.bar(a+6,b-5+rise,2,pal.tip);
        p.bar(a+stem+lean,b-7+rise,2,pal.tip);
        p.bar(a+stem,b-6+rise,2,pal.tip);
        p.pixel(a+stem,b-1,pal.leaf);
        if ((v>>(k*4))%9==0) {
            p.bar(a+4,b-4,2,cream);
            p.pixel(a+4,b-5,gold);
        }
    }
}

void tree(Paint& p,int x,int y,const Palette& pal,unsigned v) {
    static constexpr char pine[][19]={
        ".......aaaa.......",
        ".....aadddda......",
        "....adedeccdaa....",
        "...adeeeecbcca....",
        "...addeccbddcaa...",
        "..adebccedcccbba..",
        ".adceecdeccbbbba..",
        ".acdeccccbbcccbaa.",
        ".abcccbbbbcceccba.",
        "..abcbbacccbbbaa..",
        ".adbaacccbaabbca..",
        ".accdcccbaadddcba.",
        "acdeccbbccbddccbaa",
        "adccbaccdcccbccbba",
        "abbbaeccbbccbbbaaa",
        ".aaccbbbabbbaabaa.",
        "..abbbaaaabbbaaa..",
        "...aaaaffffaaa....",
        "......affffa......",
        "......agghfa......",
        "......agghfa......",
        ".....agghhhfa.....",
        ".....aaaaaaaa.....",
    };
    const Color palette[]={pal.deep,pal.leaf,pal.frond,pal.tip,pal.light,wine,earth,ochre};
    p.box(x+1,y+10,14,5,pal.shade);p.bar(x-1,y+12,18,pal.shade);
    p.sprite(x-1,y-10,pine,palette,v&1);
    if (v%6==1) {
        p.box(x+10,y,3,3,pal.petal);
        p.pixel(x+11,y,cream);
        p.box(x+2,y+2,2,2,pal.petal);
    }
}
// Low flowering shrubs leave room for a trainer on the tile behind.
void shrub(Paint& p,int x,int y,const Palette& pal) {
    static constexpr char bush[][17]={
        ".....aaaaa......",
        "...aaddcccaaa...",
        "..adddccaadcca..",
        ".adccbbdddeccca.",
        ".acbbcccccebbaa.",
        "abccedddccbacca.",
        "abcdedccbbadcdca",
        "abcccccabbbcccca",
        "aabbbbabcccbbbaa",
        ".aabbbbabbbaaa..",
        "...aaaaaaaa....."
    };
    const Color palette[]={pal.deep,pal.leaf,pal.frond,pal.tip,pal.petal};
    p.box(x+1,y+9,14,5,pal.shade);
    p.sprite(x,y-1,bush,palette);
    p.pixel(x+4,y+4,cream);p.pixel(x+10,y+2,cream);
}
void sign(Paint& p,int x,int y,const Palette& pal) {
    p.box(x+3,y+11,10,3,pal.shade);
    p.box(x+6,y+6,4,7,wine); p.box(x+7,y+6,2,6,ochre);
    p.box(x+1,y-2,14,11,wine);
    p.box(x+2,y-1,12,8,wood);
    p.bar(x+2,y-1,12,cream); p.bar(x+2,y+6,12,ochre);
    p.bar(x+4,y+1,8,earth); p.bar(x+4,y+3,6,earth); p.pixel(x+11,y+3,earth);
}
void fence(Paint& p,int x,int y) {
    for (int j : {2,8}) {
        p.box(x,y+j,16,4,wine);p.box(x,y+j,16,3,ochre);
        p.bar(x,y+j,16,wood);
    }
    p.box(x+5,y-1,6,15,wine);p.box(x+6,y-1,4,13,earth);
    p.box(x+6,y-1,2,13,ochre);p.bar(x+6,y-1,4,cream);
    p.pixel(x+7,y+3,ink);p.pixel(x+7,y+9,ink);
}
void boulder(Paint& p,int x,int y,const Palette& pal) {
    p.box(x+1,y+10,14,5,pal.shade);
    p.box(x+1,y+5,14,8,steel);p.box(x+3,y+3,10,10,rock);
    p.box(x+2,y+6,8,6,rock);
    p.box(x+4,y+3,6,2,silver);p.box(x+3,y+4,2,4,silver);
    p.box(x+10,y+9,4,3,steel);p.box(x+12,y+6,2,3,steel);
    p.bar(x+3,y+13,10,ink);p.pixel(x+6,y+4,cream);
}

void window(Paint& p,int x,int y) {
    p.box(x,y,8,10,earth); p.box(x+1,y+1,6,8,blue);
    p.box(x+1,y+1,6,4,sky); p.box(x+3,y+1,1,8,earth);
    p.bar(x,y+5,8,earth); p.bar(x-1,y+10,10,wood);
    p.pixel(x+1,y+1,cream);
}
void door(Paint& p,int x,int y) {
    p.box(x-1,y+2,12,13,wine); p.box(x+1,y,8,3,wine);
    p.box(x+1,y+2,8,11,earth); p.box(x+2,y+3,6,9,ochre);
    p.box(x+2,y+3,6,4,blue); p.bar(x+2,y+3,6,sky);
    p.pixel(x+7,y+9,gold);
    p.bar(x-2,y+14,14,wood);
}
void smoke(Paint& p,int x,int y,uint32_t ms) {
    for(int i=0;i<3;++i) {
        int t=(ms/120+i*6)%18;
        if (t<15) p.box(x+20+t/3,y-27-t,2+t/5,2+t/8,cream);
    }
}
void cabin(Paint& p,int x,int y) {
    x-=16; y-=28;
    p.box(x+3,y+26,42,18,colors[0].shade);
    // Half timber walls with inset windows and a stoop.
    p.box(x+4,y+20,40,22,wine); p.box(x+6,y+22,36,18,wood);
    p.box(x+7,y+25,34,13,cream);
    for (int i : {7,33}) window(p,x+i,y+26);
    for (int i : {5,16,30,41}) p.box(x+i,y+22,2,18,earth);
    p.box(x+6,y+22,36,3,ochre);
    door(p,x+19,y+27);
    for(int i : {7,33}) {
        p.box(x+i,y+37,8,4,red);
        p.bar(x+i-1,y+37,10,wine);p.bar(x+i,y+36,8,colors[0].leaf);
        flower(p,x+i+3,y+35,gold,colors[0].leaf);
    }
    // The chimney and the orange tiled roof.
    p.box(x+34,y+4,6,9,wine);p.box(x+35,y+5,3,5,earth);
    p.box(x+33,y+3,8,4,ink);p.box(x+34,y+3,6,2,steel);
    for(int j=0;j<6;j++) {
        int a=x+10-j*2,b=y+5+j*3,w=28+j*4;
        p.box(a,b,w,6,wine); p.box(a+1,b+1,w-2,3,red);
        p.bar(a+2,b+1,w-4,coral);
        for(int i=a+4;i<a+w-2;i+=6) p.box(i,b+2,1,2,rgb(0xb63749));
    }
    p.bar(x+11,y+5,26,cream); p.bar(x+1,y+23,46,ochre);
    p.bar(x+1,y+24,46,earth);
    // Round brass radio dial above the entrance.
    p.box(x+18,y+12,12,12,wine);p.box(x+20,y+10,8,16,wine);
    p.box(x+19,y+13,10,10,gold);p.box(x+21,y+11,6,14,gold);
    p.box(x+21,y+14,6,8,blue); p.box(x+20,y+15,8,6,blue);
    p.box(x+23,y+15,2,6,cream);p.box(x+21,y+17,6,2,cream);
}
constexpr int mastHeight=24, mastOffset=8;
void relayWaves(Paint& p,int x,int y,uint32_t ms,bool restored) {
    x+=8+mastOffset;
    const int tip=y+14-mastHeight;
    const int rings=restored?1+int(ms/240%3):int(ms/340%3);
    for (int i=1;i<=rings;++i) for(int s : {-1,1}) {
        int r=5+i*4;
        const Color beam=restored?gold:cream;
        p.box(x+r*s,tip-8-r/2,2,r,beam);
        p.box(x+(r-2)*s,tip-10-r/2,2,2,beam);
        p.box(x+(r-2)*s,tip-8+r/2,2,2,beam);
        if (restored) p.box(x+r*s,tip-8-r/3,1,2*r/3,cream);
    }
}

void tower(Paint& p,int x,int y,char type,uint32_t ms,bool restored) {
    x+=8; y+=14;
    p.box(x-19,y-3,38,4,steel);
    if (type=='R') {
        // Set the mast beside the trail's centerline, with its controller
        // on the other half of the pad. Keep the lamp below eye level.
        p.box(x-20,y-18,18,17,ink);
        p.box(x-18,y-16,14,13,steel);
        p.box(x-18,y-16,14,3,rock);
        p.box(x-20,y-19,18,2,silver);
        for (int i : {6,8,10}) p.bar(x-16,y-i,5,ink);
        p.box(x-9,y-10,3,4,ink);
        p.box(x-9,y-10,2,2,restored?gold:(ms/450)%2?gold:sky);
        x+=mastOffset;
        const int tip=y-mastHeight;
        for(int j=0;j<mastHeight;j++) {
            int w=4+j/3;
            p.bar(x-w,tip+j,3,ink); p.bar(x+w-2,tip+j,3,ink);
            p.bar(x-w+1,tip+j,1,silver); p.bar(x+w-1,tip+j,1,silver);
            int q=(j%8)*(2*w-4)/7;
            p.bar(x-w+1+q,tip+j,2,steel);
            p.bar(x+w-2-q,tip+j,2,steel);
            if (j%8==0) p.bar(x-w-2,tip+j,2*w+5,restored?gold:ink);
        }
        p.box(x-8,tip-2,17,4,ink);p.bar(x-7,tip-1,15,restored?gold:coral);
        p.box(x-1,tip-8,3,8,ink);p.box(x-3,tip-12,7,7,wine);
        p.box(x-2,tip-11,5,5,restored?gold:(ms/450)%2?red:gold);
        if (restored) p.box(x-1,tip-10,3,3,cream);
        return;
    }
    // Lower the beacon roof where the lake path passes right behind it.
    const bool beacon=type=='L';
    if (beacon) {
        boulder(p,x+5,y-15,colors[int(Weather::Rain)]);
        x-=8;
    }
    const int height=beacon?21:30, top=y-height;
    for (int j=0;j<height;j++) {
        const int r=beacon?6+j/3:7+j/4;
        const int b=top+j;
        p.bar(x-r,b,2*r,ink); p.bar(x-r+2,b,2*r-4,silver);
        p.bar(x-r+2,b,r+1,cream);
        if (beacon && j>=3 && j<8) {
            p.bar(x-r+2,b,2*r-4,red);p.bar(x-r+2,b,r-2,coral);
        }
    }
    door(p,x-5,y-15);
    p.box(x-12,top-2,24,4,wine); p.bar(x-12,top-1,24,wood);
    p.box(x-8,top-11,16,9,ink);p.box(x-6,top-10,12,7,(ms/800)%2?gold:cream);
    p.box(x-4,top-10,1,7,earth);p.box(x+3,top-10,1,7,earth);
    for(int j=0;j<9;j++) {
        p.bar(x-j-2,top-19+j,4+j*2,wine);p.bar(x-j,top-19+j,2*j,red);
        p.bar(x-j,top-19+j,j,coral);
    }
    if(type=='W') {
        constexpr int arm[][2]={{16,0},{16,3},{15,6},{13,9},{11,11},{9,13},{6,15},{3,16}};
        int i=ms/110%8,dx=arm[i][0],dy=arm[i][1];
        for(int a=0;a<4;a++) {
            for(int j=1;j<=14;j++) for(int k=0;k<=(j<6?0:3);k++) {
                const int xx=x+(j*dx-k*dy)/16,yy=y-33+(j*dy+k*dx)/16;
                p.box(xx,yy,2,2,k==0?wine:k==3?ochre:j%4?cream:wood);
            }
            int tmp=dx;dx=-dy;dy=tmp;
        }
        p.box(x-3,y-36,7,7,wine);p.box(x-2,y-35,5,5,gold);
    }
}

void signalBox(Paint& p,int x,int y,const Palette& pal,uint32_t ms,bool tuned) {
    constexpr Color jade=rgb(0x18877b), mint=rgb(0x88ffb0);
    p.box(x+1,y+11,14,4,pal.shade);
    p.box(x+11,y-3,2,9,ink);p.box(x+11,y-2,1,6,silver);
    p.box(x+4,y,6,5,ink);p.box(x+5,y+1,4,3,pal.field);
    p.box(x,y+4,16,9,ink);p.box(x+1,y+3,14,11,ink);
    p.box(x+1,y+5,14,7,tuned?jade:red);
    p.bar(x+2,y+4,12,tuned?mint:coral);
    for (int i : {6,8,10}) p.bar(x+3,y+i,4,wine);
    p.box(x+8,y+6,6,5,ink);
    if (tuned) {
        for (int i=0;i<4;++i) p.box(x+9+i,y+9-i,1,i+1,mint);
        p.box(x+10,y-4,4,3,ink);p.bar(x+11,y-3,2,mint);
    } else {
        p.box(x+9,y+7,4,3,gold);p.box(x+10+(ms/400)%2,y+7,1,3,earth);
        const int radius=1+(ms/240)%3;
        p.bar(x+12-radius,y-4,2*radius+1,cream);
        p.box(x+12,y-4-radius,1,2*radius+1,cream);
        p.pixel(x+12,y-4,gold);
    }
}

void localTrainer(Paint& p,int x,int y,const Palette& pal,int id,uint32_t ms,
                  bool active,bool cleared) {
    // A shared jacket and boots, with a different silhouette for each local.
    static constexpr char hats[][6][17]={
        { // Pico, running cap
            ".......aaa......",
            ".....aacccaa....",
            "....addeeddda...",
            "...adddggdddca..",
            "..acdddddddcca..",
            ".aagggggggccca.."
        },{ // Nell, twin buns
            ".aaa........aaa.",
            "abbba.aaaa.abbba",
            "abbbgabbbbagbbba",
            ".aagbbaabbbbgga.",
            "...abbbbbbbaaa..",
            "..abbbbffbbbba.."
        },{ // Beck, straw hat
            ".....aaaaaa.....",
            "....aggeggga....",
            "...aggeggggga...",
            "...acddddddca...",
            ".aaggggggggggaa.",
            "agggggggggggggga"
        },{ // June, sailor cap
            "......aaaaa.....",
            "...aaaeeeeea....",
            "..aeeeeeeeeea...",
            "..aeeedgdeeea...",
            "...acddddddca...",
            "....aaaaaaaaa..."
        },{ // Aero, windswept curls
            "......aa....aaa.",
            "...aaabbbaaaaba.",
            ".aabbbbbbbbbba..",
            "..abbbbbbbbba...",
            "...abbbbaabba...",
            "..abbbbfabbbba.."
        },{ // Mica, flying goggles
            ".....aaaaaa.....",
            "...aabbbbbbaa...",
            "..abaaaabaaaab..",
            "..aaeggaagegaa..",
            "..caaggcaaggac..",
            "..abaaaabaaaab.."
        },{ // Rue, turned-up brim
            "....aaa..aaa....",
            "...adddaaddda...",
            "...adddddddda...",
            "aa.acccggccca.aa",
            "adaacccggcccaada",
            ".acddddddddddca."
        },{ // Otis, bobble hat
            "......aaaa......",
            ".....aeggga.....",
            "....aaccccaa....",
            "...adcddcddca...",
            "..addcddcddcda..",
            "..acccccggccca.."
        },{ // Dawn, winged headset
            "aa............aa",
            "aea..aaaaaa..aea",
            "aeeaaggggggaaeea",
            ".aeeggegegggeea.",
            "..agggeeeeggga..",
            ".aagbbggggbbgaa."
        }
    };
    static constexpr char jacket[][17]={
        "..abbbffffbbba..",
        "..abfaffffafba..",
        "..abfaffffafba..",
        "..abffffffffba..",
        "...abgffffgba...",
        "...aaggggggaa...",
        "..addcggccddda..",
        "..afcddgcddcfa..",
        "..aadcddcddcaa..",
        "....aaaaaaaa...."
    };
    struct Outfit { Color hair,shade,coat,skin,trim; };
    constexpr Color tan=rgb(0xe99a68), peach=rgb(0xffc28e), brown=rgb(0xca7956);
    static constexpr Outfit looks[]={
        {wine,wine,red,peach,gold}, {ink,blue,sky,brown,rgb(0xff93b9)},
        {ochre,blue,sky,tan,wood}, {earth,wine,red,brown,gold},
        {rgb(0x783657),wine,rgb(0xf8699d),peach,sky},
        {wine,earth,ochre,tan,sky}, {earth,wine,rgb(0xb267db),peach,gold},
        {wine,steel,blue,brown,coral}, {ink,blue,sky,tan,gold}
    };
    static_assert(sizeof(hats)/sizeof(hats[0])==firstCache &&
                  sizeof(looks)/sizeof(looks[0])==firstCache, "Missing trainer art");
    const auto& look=looks[id];
    const Color palette[]={ink,look.hair,look.shade,look.coat,cream,look.skin,look.trim};
    ms+=317*id;
    if (id==8) {
        // Dawn stands on a little moored raft just west of the mast.
        for (int r : {6,10}) {
            p.box(x,y+r,16,5,wine);p.box(x+1,y+r,14,3,ochre);
            p.bar(x+1,y+r,14,wood);
        }
        for (int s : {1,13}) p.box(x+s,y+6,2,8,earth);
    } else p.box(x+1,y+10,14,5,pal.shade);
    for (int foot : {4,9}) {
        p.box(x+foot,y+9,3,5,ink);
        p.bar(x+foot,y+12,2,steel);
    }
    const int head=y-4-int(ms/450%2);
    p.sprite(x,head+6,jacket,palette);
    p.sprite(x,head,hats[id],palette);
    if (ms%2900<130) {
        p.pixel(x+5,head+7,look.skin);p.pixel(x+10,head+7,look.skin);
    }
    if (active && ms%1800<900) {
        const int hand=head+8+int(ms/150%2);
        p.box(x+12,head+10,3,4,ink);p.box(x+13,hand+2,2,4,look.coat);
        p.box(x+12,hand,4,4,ink);p.box(x+13,hand+1,2,2,look.skin);
    } else if (cleared) {
        p.box(x+9,head+12,3,3,ink);p.bar(x+9,head+12,3,gold);
        p.pixel(x+10,head+13,gold);
    }
}

void guide(Paint& p,int x,int y,int goal,int left,int top,uint32_t ms) {
    if (unsigned(goal)>firstGrass) return;
    if (goal==firstGrass && wild(x,y)) return; // Any patch permits Search.
    const int a=left+16*(siteX(goal)-x),b=top+16*(siteY(goal)-y);
    const int d=nextStep(x,y,goal);
    const int sx=d<0?0:dx[d],sy=d<0?0:dy[d];
    const int arrowX=120+16*sx,arrowY=66+16*sy;
    const int pulse=ms/320%2;
    if (goal==firstGrass) {
        // Frame the actual destination even before the first step.
        if (d>=0 && (std::abs(a-112)>=16 || std::abs(b-59)>=16)) {
            for (int i : {0,1}) for (int j : {0,1}) {
                const Color glow=pulse?cream:gold;
                p.box(a+11*i-1,b+14*j-1,7,4,ink);
                p.box(a+14*i-1,b+11*j-1,4,7,ink);
                p.box(a+11*i,b+14*j,5,2,glow);
                p.box(a+14*i,b+11*j,2,5,glow);
            }
        }
    } else if (a>=0 && a<=224 && b>=27 && b<105) {
        // Reserve both pulse positions so the marker never jumps between
        // sides. The arrow extends 5 px plus its 1 px pulse in each axis.
        int u=a+8,v=b-14;
        const auto nearArrow=[&] {
            return d>=0 && std::abs(u-arrowX)<=11 && v+8>=arrowY-6 && v-6<=arrowY+6;
        };
        if (v<22 || (std::abs(u-120)<15 && v>=49 && v<=82) || nearArrow()) {
            u+=((u<120 && u>=18) || u>221)?-13:13;
            v=std::min(b-4,96);
            if (nearArrow()) v=arrowY+12; // Camera still scrolling past the site.
        } else v-=pulse;
        p.box(u-5,v-4,11,10,ink);p.box(u-4,v-5,9,12,ink);
        p.box(u-4,v-3,9,8,gold);p.box(u-3,v-4,7,10,gold);
        p.bar(u-3,v-4,7,cream);
        p.box(u-1,v-2,3,4,ink);p.bar(u-1,v+3,3,ink);
        p.bar(u-2,v+7,5,ink);p.bar(u-1,v+8,3,ink);
    }
    if (d<0) return;
    // Keep the step arrow next to the ranger as the camera scrolls. Rotate
    // one right-facing pixel stencil into the four movement directions.
    static constexpr char arrow[][12]={
        "....aa.....",
        "....aba....",
        "....abba...",
        "aaaaabbba..",
        "abbbbbbbba.",
        "abbbbbbbbba",
        "abbbbbbbba.",
        "aaaaabbba..",
        "....abba...",
        "....aba....",
        "....aa....."
    };
    const int cx=arrowX+pulse*sx,cy=arrowY+pulse*sy;
    for (int i=-5;i<=5;++i) for (int j=-5;j<=5;++j) {
        const char t=arrow[j+5][i+5];
        if (t!='.') p.pixel(cx+i*sx-j*sy,cy+i*sy+j*sx,
                            t=='a'?ink:j==-1?cream:gold);
    }
}

void ranger(Paint& p,uint8_t facing,uint32_t now,uint32_t moved,int foot) {
    // A pair of padded earphones and a short antenna above a yellow hood.
    static constexpr char front[][17]={
        "............a...",
        ".....aaaaaa.a...",
        "....abbbbbbaa...",
        "...abccccccbaa..",
        "..abccddddccbba.",
        "..abddccccccbaa.",
        ".aabbbbbbbbbbaa.",
        ".aeahffffffhaea.",
        ".aeafaffffafaea.",
        ".aeafaffffafaea.",
        "..aahfffffhaaa..",
        "...aabbbbbbaa...",
        "...aaccdddca....",
        "...aecbccbcea...",
        "...aegbccbgea...",
        "...aabbbbbbaa...",
        "....aaaaaaa.....",
    };
    static constexpr char side[][17]={
        "....a...........",
        "....a.aaaaaa....",
        "....aabbbbbca...",
        "...abcccccccba..",
        "...bccddddcccba.",
        "...bcccccccccca.",
        "..aaacccaabbbaaa",
        "..aeeeeeaffffa..",
        "..aeddeeaafafa..",
        "..aeedeeaffafa..",
        "..aaeeeeahffha..",
        "...aabbbbbbba...",
        "..aeeacccca.....",
        "..adeabccba.....",
        "..aeebbgcba.....",
        "..aaaabbbba.....",
        ".....aaaaaa.....",
    };
    static constexpr char back[][17]={
        "...a............",
        "...a.aaaaaa.....",
        "...aabbbbbba....",
        "..aabccccccba...",
        ".abbccddddccba..",
        ".aabccccccccba..",
        ".aabbbcccccbbaa.",
        ".aeabbbbbbbbaea.",
        ".aeahhhbbhhhaea.",
        ".aeahhhhhhhaaea.",
        "..aaahhhhhhhaa..",
        "...aabbbbbbaa...",
        "...acaaaaaaca...",
        "...abeddddeba...",
        "...ageeeeeega...",
        "...aaeebbeea....",
        "....aaaaaaa.....",
    };
    constexpr Color palette[]={ink,rgb(0xeb6741),gold,cream,rgb(0x299baa),rgb(0xffce96),earth,wine};
    const bool walk=moved<110;
    const int t=walk && moved<88?1:0, x=112, y=55-t;
    p.box(x+3,71,10,3,rgb(0x34624f)); p.bar(x+1,72,14,ink);
    for(int i=0;i<2;i++) {
        int a=x+4+i*5, b=y+16+(t && i==foot?1:0);
        if (facing==1 || facing==2) a+= (i? -1:1)*(t?-1:1);
        p.box(a,b,4,3,ink);p.bar(a+1,b+1,2,steel);
    }
    if (facing==0) {
        p.sprite(x,y,front,palette);
        if (now%3400>3270) {
            p.pixel(x+5,y+9,palette[5]);p.pixel(x+10,y+9,palette[5]);
        }
    } else if (facing==3) p.sprite(x,y,back,palette);
    else p.sprite(x,y,side,palette,facing==1);
}
} // namespace

void draw(CardGFX::Canvas& c,int x,int y,uint8_t facing,uint32_t now,uint32_t sinceMove,
          uint8_t victories,uint8_t opened,int goal) {
    if (!c.valid() || c.height()<=14) return;
    if (!walkable(x,y)) { x=SpawnX; y=SpawnY; sinceMove=110; }
    Paint p(c);
    const bool restored=victories>=firstCache;
    facing &= 3;
    const int offset=sinceMove>=110 ? 0 : 16-int(sinceMove*16/110);
    constexpr int rangerRowTop=59;
    const int left=112+offset*dx[facing], top=rangerRowTop+offset*dy[facing];
    // The camera follows the trail, while the ranger stays centered. Render
    // ground first, then scenery in depth order so trees overhang the path.
    for (int j=-4;j<=4;++j) {
        const int b=top+j*16,ty=y+j;
        if (b+16<=14 || b>=120) continue;
        for (int i=-8;i<=8;++i) {
            const int a=left+i*16,tx=x+i;
            if (a+16<=0 || a>=240) continue;
            const auto& pal=colors[int(region(tx,ty))];
            unsigned v=variant(tx,ty);
            const char t=terrainAt(tx,ty);
            if(t=='~') water(p,a,b,tx,ty,v,now);
            else if(t=='B'||t=='Z') bridge(p,a,b,t=='Z');
            else if(t=='*') grass(p,a,b,grassColors(region(tx,ty)),v,now);
            else {
                terrain(p,a,b,pal,v);
                if(t=='=') road(p,a,b,tx,ty,v);
            }
        }
    }
    for (int j=-5;j<=7;++j) {
        const int b=top+j*16,ty=y+j;
        if (b+24<=14 || b>=168) continue;
        for (int i=-10;i<=10;++i) {
            const int a=left+i*16,tx=x+i;
            const char t=terrainAt(tx,ty);
            const auto& pal=colors[int(region(tx,ty))];
            // Paint airborne effects on the rows they float over. They
            // belong behind the ranger even when their buildings are in front.
            if (terrainAt(tx,ty+2)=='R') relayWaves(p,a,b+32,now,restored);
            if (terrainAt(tx,ty+3)=='h') smoke(p,a,b+48,now);
            const int site=siteAt(tx,ty);
            if (site>=0) {
                if (site<firstCache) localTrainer(p,a,b,pal,site,now,goal==site,site<victories);
                else signalBox(p,a,b,pal,now,opened&(1<<(site-firstCache)));
                continue;
            }
            switch(t) {
                case 'T':
                    if (a+17>0 && a<241 && b<130) {
                        if (siteAt(tx,ty-1)>=0) shrub(p,a,b,pal);
                        else tree(p,a,b,pal,variant(tx,ty));
                    }
                    break;
                case 'S': sign(p,a,b,pal);break;
                case 'r': boulder(p,a,b,pal);break;
                case 'F': fence(p,a,b);break;
                case 'h': cabin(p,a,b);break;
                case 'L':case 'W':case 'R': tower(p,a,b,t,now,restored);break;
            }
        }
        // Draw at the ranger's ground depth, including mid-step. Later rows
        // can then cover the ranger with a roof, tower or tree in front.
        if (b<=rangerRowTop && b+16>rangerRowTop) {
            ranger(p,facing,now,sinceMove,(x+y)%2);
            if (wild(x,y) && offset<5) {
                const auto& pal=grassColors(region(x,y));
                for(int i:{113,116,121,124}) {
                    p.box(i,72,2,3,pal.leaf);p.pixel(i,71,pal.tip);
                }
            }
        }
    }
    guide(p,x,y,goal,left,top,now);
    c.markDirty({0,14,uint16_t(p.right),uint16_t(p.bottom-14)});
}
} // namespace wb::world
