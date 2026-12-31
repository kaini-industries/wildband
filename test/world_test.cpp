#include "world.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <queue>
#include <utility>
#include <cstdint>

namespace CardGFX::HAL {
void pushRegion(int16_t,int16_t,uint16_t,uint16_t,const uint16_t*) {}
}

int main() {
    using namespace wb::world;
    using Cell=std::pair<int,int>;
    constexpr int dx[]={0,-1,1,0}, dy[]={1,0,0,-1};
    std::queue<Cell> open;
    bool visited[Height][Width]{};
    bool clear[Height][Width]{};
    unsigned patches[3]{};
    unsigned reachable=0, clues=0;
    assert(walkable(SpawnX,SpawnY) && !wild(SpawnX,SpawnY));
    assert(walkable(SpawnX+1,SpawnY) && !wild(SpawnX+1,SpawnY));
    assert(wild(SpawnX+2,SpawnY) && hint(SpawnX,SpawnY));
    open.emplace(SpawnX,SpawnY);
    while(!open.empty()) {
        auto [x,y]=open.front();open.pop();
        if (visited[y][x]) continue;
        visited[y][x]=true;
        ++reachable;
        if(wild(x,y)) ++patches[int(region(x,y))];
        if(const auto* h=hint(x,y)) { assert(std::strlen(h)<=35); ++clues; }
        assert(std::strlen(area(x,y))<=14);
        for(int i=0;i<4;++i) {
            int nx=x+dx[i],ny=y+dy[i];
            if (walkable(nx,ny)) open.emplace(nx,ny);
        }
    }
    assert(patches[0]==78 && patches[1]==35 && patches[2]==52);
    assert(reachable==491 && clues>=24);
    // Follow the dry trail from camp independently of the guide. None of
    // these positions should require entering grass to reach a station.
    open.emplace(SpawnX,SpawnY);
    while (!open.empty()) {
        auto [x,y]=open.front();open.pop();
        if (clear[y][x]) continue;
        clear[y][x]=true;
        for (int i=0;i<4;++i) {
            const int a=x+dx[i],b=y+dy[i];
            if (walkable(a,b) && !wild(a,b)) open.emplace(a,b);
        }
    }
    assert(nextStep(SpawnX,SpawnY,12)==2 && nextStep(SpawnX+1,SpawnY,12)==2);
    assert(nextStep(SpawnX,SpawnY,0)==0 && trainer(SpawnX,SpawnY+1)==0);
    assert(trainer(SpawnX,SpawnY)==-1 && cache(SpawnX,SpawnY)==-1);
    for (int invalid : {-1,13,255}) {
        assert(siteX(invalid)==-1 && siteY(invalid)==-1);
        assert(nextStep(SpawnX,SpawnY,invalid)==-1);
    }
    for (int goal=0;goal<=12;++goal) {
        assert(walkable(siteX(goal),siteY(goal))==(goal==12));
        for (int y=0;y<Height;++y) for (int x=0;x<Width;++x) {
            if (!walkable(x,y)) {
                assert(nextStep(x,y,goal)==-1);
                continue;
            }
            int a=x,b=y;
            unsigned moves=0;
            while (true) {
                const int direction=nextStep(a,b,goal);
                if (direction<0) break;
                assert(direction<4 && moves<reachable);
                a+=dx[direction];b+=dy[direction];
                ++moves;
                assert(walkable(a,b));
                if (clear[y][x] && wild(a,b))
                    assert(goal==12 && a==siteX(goal) && b==siteY(goal));
            }
            if (goal==12) assert(a==siteX(goal) && b==siteY(goal) && wild(a,b));
            else if (goal<9) assert(trainer(a,b)==goal);
            else assert(cache(a,b)==goal-9);
        }
    }
    CardGFX::Canvas c;
    assert(c.create(240,135));
    // On the sign tiles above Lake lens and Gale cell, a horizontal step
    // arrow and a complete exclamation mark must both fit beside the ranger.
    for (auto [x,y] : {Cell{3,5},Cell{39,7},Cell{39,6}}) {
        const int goal=x==3?10:11, d=nextStep(x,y,goal);
        assert(hint(x,y) && (d==1 || d==2));
        for (int pulse=0;pulse<2;++pulse) {
            draw(c,x,y,0,320*pulse,110,0,0,goal);
            const int cx=120+(16+pulse)*dx[d];
            const auto gold=c.getPixel(cx,66), ink=c.getPixel(cx+5*dx[d],66);
            const auto cream=c.getPixel(cx,66-dx[d]);
            assert(gold!=ink && gold!=cream && cream!=ink);
            const int u=120+29*dx[d], v=55+16*(siteY(goal)-y);
            for (int i=-3;i<=3;++i) {
                assert(c.getPixel(u+i,v-4)==cream);
                for (int j=-3;j<=5;++j) {
                    const bool mark=std::abs(i)<=1 && ((j>=-2 && j<=1) || j==3);
                    assert(c.getPixel(u+i,v+j)==(mark?ink:gold));
                }
            }
        }
    }
    // Progress is visible on the trainer or receiver itself, even when the
    // camera is following a different objective.
    for (int id=0;id<12;++id) {
        int x=SpawnX,y=SpawnY;
        while (nextStep(x,y,id)>=0) {
            const int d=nextStep(x,y,id);
            x+=dx[d];y+=dy[d];
        }
        auto sample=[&](int victories,int opened) {
            draw(c,x,y,0,500,110,victories,opened);
            std::array<uint16_t,256> tile{};
            const int a=112+16*(siteX(id)-x),b=59+16*(siteY(id)-y);
            for (int j=0;j<16;++j) for (int i=0;i<16;++i)
                tile[16*j+i]=c.getPixel(a+i,b+j);
            return tile;
        };
        if (id<9) assert(sample(id,0)!=sample(id+1,0));
        else {
            const int bit=1<<(id-9);
            assert(sample(0,0)!=sample(0,bit));
            assert(sample(0,0)==sample(0,7^bit));
        }
    }
    draw(c,21,21,0,0,110,8);
    const auto beacon=c.getPixel(128,72);
    draw(c,21,21,0,0,110,9);
    assert(c.getPixel(128,72)!=beacon);
    draw(c,SpawnX,SpawnY,1,500,110);
    const auto face=c.getPixel(117,63), hood=c.getPixel(120,57);
    // An opaque point in the scenery must stay visible over the ranger.
    // Sample its unobstructed color from one tile east.
    const auto checkBehind=[&](int x,int y,int screenX,int screenY) {
        assert(walkable(x+1,y) && walkable(x,y));
        draw(c,x+1,y,1,500,110);
        const auto scenery=c.getPixel(screenX-16,screenY);
        draw(c,x,y,1,500,90); // Three pixels left in the step west.
        assert(c.getPixel(screenX-3,screenY)==scenery);
        draw(c,x,y,1,500,110);
        assert(c.getPixel(screenX,screenY)==scenery);
        assert(c.getPixel(117,63)==face);
    };
    checkBehind(21,21,125,69); // Relay light
    checkBehind(5,4,118,70);   // Lighthouse roof
    checkBehind(37,4,121,72);  // Mill roof over the ranger's feet
    checkBehind(17,8,121,72);  // Tree over grass at the ranger's feet
    assert(!walkable(21,22) && !walkable(21,23)); // Relay pad and mast

    // South of each tower the ranger's hood must cover its base.
    for(auto [x,y] : {Cell{21,24},Cell{5,7},Cell{37,8}}) {
        assert(walkable(x,y));
        draw(c,x,y,1,500,110);
        assert(c.getPixel(120,57)==hood);
    }
    const auto eyes=[&] {
        std::array<uint16_t,8> row{};
        for(int i=0;i<8;++i) row[i]=c.getPixel(116+i,63);
        return row;
    };
    draw(c,SpawnX,SpawnY,0,0,110);
    const auto clearFace=eyes();
    for(int y=-1;y<=Height;y++) for(int x=-1;x<=Width;x++) {
        const bool inside=x>=0 && x<Width && y>=0 && y<Height;
        assert(walkable(x,y)==(inside && visited[y][x]));
        assert(wild(x,y)==(terrainAt(x,y)=='*'));
        if (!inside) assert(terrainAt(x,y)=='T');
        if (!walkable(x,y) || wild(x,y) || hint(x,y))
            assert(trainer(x,y)==-1 && cache(x,y)==-1);
        assert(trainer(x,y)==-1 || cache(x,y)==-1);
        if(!walkable(x,y)) { assert(!wild(x,y)); continue; }
        // Check a full blade rotation cycle, including smoke and signal pulses.
        for (int frame=0;frame<8;++frame) {
            draw(c,x,y,0,frame*110,110);
            assert(eyes()==clearFace);
        }
        // Check the restored signal and all nearby markers over the same face.
        for (int goal=0;goal<=12;++goal) {
            if (std::abs(siteX(goal)-x)>2 || std::abs(siteY(goal)-y)>2) continue;
            draw(c,x,y,0,450,110,9,7,goal);
            assert(eyes()==clearFace);
        }
        uint8_t facing=(x+y)%4;
        c.fill(0);
        draw(c,x,y,facing,UINT32_MAX-uint32_t(x*110),((x+7*y)%4)*40,9,7,12);
        for(int j=0;j<135;++j) for(int i=0;i<240;++i)
            assert((c.getPixel(i,j)!=0)==(j>=14 && j<120));
    }
    for(int facing=0;facing<4;++facing) for(int elapsed : {0,50,110,150}) {
        c.fill(0);
        draw(c,SpawnX,SpawnY,facing,500,elapsed);
        for(int j=14;j<120;++j) for(int i=0;i<240;++i) assert(c.getPixel(i,j));
    }
    std::printf("World passed, %u reachable cells and %u/%u/%u wild tiles.\n",
                reachable,patches[0],patches[1],patches[2]);
}
