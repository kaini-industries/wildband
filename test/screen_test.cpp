#include "game.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>

extern "C" {
void wb_init(uint32_t);
int wb_page(int);
int wb_overlay(int);
uint16_t* wb_frame(int, uint32_t, int);
}
namespace {
using wb::Page;
uint32_t now=0;
uint16_t* pixels[2];
void step(int key=0, int other=0, uint32_t ms=33) {
    now+=ms;
    pixels[0]=wb_frame(0, now, key);
    pixels[1]=wb_frame(1, now, other);
}
void shot(const char* name, Page expected) {
    assert(wb_page(0)==int(expected));
    auto file=std::fopen(name,"wb");
    assert(file);
    assert(std::fwrite(pixels[0],sizeof(uint16_t),240*135,file)==240*135);
    std::fclose(file);
}
}
int main() {
    // The second console is one Sun creature short of a complete team.
    wb::Journey almost;
    almost.lead=3;
    almost.x=23;
    almost.y=14;
    for (int i=0;i<wb::Count;++i) almost.level[i]=i==1?0:1;
    assert(wb::writeSave(1,almost));
    wb_init(192);
    step();
    shot("home",Page::Home);
    step('i');
    for(int i=0;i<5;++i) {
        const char* pages[]={"guide1","guide2","guide3","guide4","guide5"};
        shot(pages[i],Page::Guide);
        step(10);
    }
    step('2');
    step(10);
    shot("rivals",Page::Rival);
    step('2');
    step(10);
    for(int i=0;i<6;++i) step('1'+i);
    shot("lead",Page::Team);
    step('4');
    step(10);
    shot("reserve",Page::Team);
    step(10);
    shot("battle",Page::Battle);
    step('i');
    shot("roster",Page::Battle);
    step('k');
    step('k');
    shot("leave",Page::Battle);
    assert(wb_overlay(0)==int(wb::Overlay::Quit));
    step('k');
    assert(!wb_overlay(0));
    for (int t=0;t<12 && wb_page(0)==int(Page::Battle);++t) {
        step(t%3==2?'3':'1');
        step(10);
        step(0,0,410);
        if(t==2) shot("attack",Page::Battle);
        step(0,0,331);
        if(t==2) shot("hit",Page::Battle);
        step(0,0,990);
    }
    shot("result",Page::Result);
    step('k');
    step('3','4');
    step(10,10);
    step('2','3');
    step(10,10);
    step('6','5');
    step(10,10);
    shot("lobby",Page::Lobby);
    for(int i=0;i<28;++i) step();
    shot("code",Page::Lobby);
    step(10,10);
    for(int i=0;i<32;++i) step();
    shot("linked",Page::Battle);
    step(10);
    shot("locked",Page::Battle);
    step(0,10);
    for(int i=0;i<88;++i) step();
    shot("next",Page::Battle);
    step('k');
    step('y');
    for(int i=0;i<10;++i) step();
    assert(wb_page(1)==int(Page::Error));
    step('1');
    step(10);
    step('4');
    shot("starter",Page::Starter);
    step(10);
    shot("world",Page::World);
    step('d');
    step('d');
    step(0,0,300);
    shot("wild",Page::Wild);
    for(int i=0;i<3;++i) {
        step('1');
        step(10);
        step(0,0,1100);
    }
    shot("ready",Page::Wild);
    step('k');
    shot("flee",Page::Wild);
    assert(wb_overlay(0)==int(wb::Overlay::Flee));
    step('k');
    assert(!wb_overlay(0));
    step('4');
    step(10);
    step(0,0,710);
    shot("catch",Page::Wild);
    step(0,0,400);
    shot("reward",Page::Reward);
    step('i');
    shot("pack",Page::Pack);
    step('6');
    shot("habitat",Page::Pack);
    step('k');
    step('k');
    shot("pause",Page::TrailMenu);
    step('4');
    step(10);
    shot("resume",Page::Home);
    step(10);
    shot("continued",Page::World);
    step(0,'k');
    step(0,'1');
    step(0,10);
    assert(wb_page(1)==int(Page::World));
    step(0,10);
    assert(wb_page(1)==int(Page::Wild));
    for(int i=0;i<4;++i) {
        step(0,i==3?'4':'1');
        step(0,10);
        step(0,0,1200);
    }
    assert(wb_page(1)==int(Page::Reward));
    wb::Journey complete;
    assert(wb::readSave(1,complete)==wb::ReadSave::Loaded && wb::caught(complete)==6);
    std::FILE* all=std::fopen("all-six","wb");
    assert(all && std::fwrite(pixels[1],sizeof(uint16_t),240*135,all)==240*135);
    std::fclose(all);
    std::puts("Screen flow passed, including the browser's local link.");
}
