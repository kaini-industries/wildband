#include "game.h"
#include "screen_text.h"
#include "art.h"
#include "circuit.h"
#include "world.h"
#include "version.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <initializer_list>

namespace wb {
using CardGFX::Canvas;
namespace {
using Color = uint16_t;
constexpr Color rgb(unsigned c) {
    return ((c >> 8) & 0xf800) | ((c >> 5) & 0x07e0) | ((c >> 3) & 31);
}
constexpr Color ink=rgb(0x10172d), navy=rgb(0x20304a), slate=rgb(0x344967),
    ice=rgb(0xb0cfdd), paper=rgb(0xfff7dd), gold=rgb(0xffda67), mint=rgb(0x66efbe),
    orange=rgb(0xff8568), blue=rgb(0x70dafa), dim=rgb(0x8ba4bb);
using screen::forecasts;
constexpr Color light[] = {gold,blue,mint};
using screen::ranks;
using screen::actions;

void center(Canvas& c, int x, int y, const char* s, Color color=paper, int scale=1) {
    c.drawText(x - c.textWidth(s,scale)/2, y, s, color, scale);
}
void right(Canvas& c, int x, int y, const char* s, Color color=paper) {
    c.drawText(x - c.textWidth(s), y, s, color);
}
void foot(Canvas& c, const char* s, Color color=ice) {
    c.fillRect(0,121,240,14,ink);
    center(c,120,125,s,color);
}
void header(Canvas& c, const char* left, const char* detail) {
    c.drawText(6,4,left,gold);
    right(c,235,4,detail,ice);
    c.drawHLine(5,14,230,slate);
}
void badge(Canvas& c, int x, int y, int n, bool selected) {
    const char label[] = {char('1'+n), 0};
    c.fillRect(x,y,10,11,selected?ink:slate);
    c.drawText(x+3,y+2,label,selected?gold:paper);
}
// Match the numbered shortcuts. A bright key is the suggested next step.
void shortcut(Canvas& c, int x, const char* key, const char* label, Color color=ice) {
    const int w=c.textWidth(key)+6;
    c.fillRect(x,123,w,11,color);
    c.drawText(x+3,125,key,ink);
    c.drawText(x+w+4,125,label,paper);
}
void sparkle(Canvas& c,int x,int y,int radius,Color color) {
    c.drawHLine(x-radius,y,2*radius+1,color);
    c.drawVLine(x,y-radius,2*radius+1,color);
    c.setPixel(x,y,paper);
}
void objective(Canvas& c, const char* task) {
    c.fillRect(0,105,240,15,navy);
    // A little pennant keeps the active goal distinct from notices.
    c.drawVLine(6,108,9,paper);
    c.fillRect(7,108,6,5,gold);
    c.drawHLine(13,109,2,gold);
    c.drawHLine(13,110,1,gold);
    c.drawText(19,109,task,gold);
}
void shadow(Canvas& c,int x,int y) {
    c.fillRect(x-20,y,40,3,ink);
    c.fillRect(x-15,y-1,30,5,ink);
}

// A 52px view of the valley. Weather changes both the sky and the moves.
void valley(Canvas& c, int y, Weather weather, uint32_t time, bool title=false) {
    static constexpr unsigned shades[][7] = {
        {0xd56364,0xfb9062,0xffc677,0xffdf9c,0xc86c6e,0x804e68,0x453655},
        {0x42558a,0x5975a0,0x80a3b6,0xa8c9ce,0x4f7291,0x345470,0x203653},
        {0x268e9c,0x56c4bc,0x8bd5ba,0xd7ebc5,0x52a7a0,0x327478,0x215363}
    };
    auto pal = [&](int i) { return rgb(shades[int(weather)][i]); };
    for (int band=0;band<4;band++) c.fillRect(0,y+band*11,240,11,pal(band));
    if (weather==Weather::Sun) {
        c.fillCircle(157,y+23,13,gold);
        c.fillCircle(157,y+23,10,paper);
    }
    for (int i=0;i<5;++i) {
        const int x=int((time/(weather==Weather::Gale?50:210)+i*57)%285)-36;
        const int top=y+6+i*7%17;
        Color cloud = weather==Weather::Rain ? pal(3) : paper;
        c.drawHLine(x,top+3,36,cloud);
        c.fillRect(x+7,top+1,20,2,cloud);
        c.fillRect(x+12,top-1,8,3,cloud);
    }
    for (int x=0;x<240;x+=2) {
        const int far=17+std::abs((x+15)%72-36)/2+std::abs(x%18-9)/3;
        const int mid=28+std::abs((x+5)%54-27)/3;
        c.fillRect(x,y+far,2,44-far,pal(4));
        c.fillRect(x,y+mid,2,44-mid,pal(5));
        if ((x%34==0 || x%26==4) && (x<24 || x>215 || (x>85 && x<154))) {
            int h=5+(x*7%10);
            for(int row=0;row<h;++row) c.drawHLine(x-row/3,y+43-h+row,1+2*(row/3),pal(6));
        }
    }
    // Lattice relay tower and twin signal arcs.
    const int mast=y+(title?9:0);
    c.drawVLine(120,mast+9,y+33-mast,ink);
    for(int dir : {-1,1}) {
        for(int i=0;i<(title?2:3);++i) {
            int top=mast+15+i*9, r=2+i*2;
            c.drawLine(120+dir*r,top,120+dir*(r+2),top+9,ink);
            c.drawLine(120-dir*r,top,120+dir*(r+2),top+9,ink);
            c.drawHLine(120-r,top,2*r+1,ink);
        }
        for(int j=0;j<2;++j) {
            int h=3+2*j, x=120+dir*(6+4*j);
            Color col=((time/390)%3==unsigned(j)) ? paper : ink;
            c.drawVLine(x,mast+9-h,2*h+1,col);
            for(int d : {-1,1}) c.setPixel(x-dir,mast+9+d*(h+1),col);
        }
    }
    c.fillRect(118,mast+7,5,5,ink);
    c.fillRect(119,mast+8,3,3,time/400%2?gold:orange);
    c.fillRect(0,y+42,240,10,pal(6));
    c.drawHLine(0,y+42,240,pal(3));
    for (int i=0;i<31;++i) {
        int x=int((i*49+time/120)%248)-8;
        c.drawHLine(x,y+44+i%7,2+i%7,pal(5));
        if(weather==Weather::Rain) {
            int v=y+(i*13+time/30)%39;
            c.drawLine(x+1,v,x,v+3,pal(3));
        } else if (weather==Weather::Gale) {
            c.drawHLine(int((x+time/16)%250)-9,y+8+i%29,4+i%6,pal(3));
        }
    }
}
void menu(Canvas& c, uint8_t cursor, uint32_t now, bool resume, WriteSave status) {
    valley(c,18,Weather::Sun,now,true);
    c.fillRect(0,0,240,18,rgb(0xd56364));
    for(int x : {14,36,202,226}) {
        int y=x%8+6;
        c.drawHLine(x-2,y,5,paper);
        c.drawVLine(x,y-2,5,paper);
    }
    for(int x=-2;x<=2;++x) for(int y=-2;y<=3;++y)
        if(x*x+y*y<=10) center(c,120+x,4+y,"WILDBAND",ink,3);
    center(c,120,5,"WILDBAND",rgb(0xee702c),3);
    center(c,120,3,"WILDBAND",gold,3);
    for(int y=3;y<12;++y) for(int x=47;x<194;++x)
        if (c.getPixel(x,y)==gold) c.setPixel(x,y,paper);
    for (int i=0;i<2;++i) {
        const int x=i?211:29;
        shadow(c,x,64);
        creature(c,i,x-24,20+int((now/320+i)%2),!i,(now/440+i)%2);
    }
    c.fillRect(69,55,102,14,ink);
    center(c,120,58,"THE DAWN CHORUS",paper);
    for(int x : {58,174}) {
        c.drawHLine(x,60,9,gold);
        c.drawHLine(x+2,63,5,gold);
    }
    const char* items[] = {resume?"Continue":"New story","CPU duel","Host battle","Join battle"};
    for (int i=0;i<4;++i) {
        const int x=4+i%2*117,y=73+i/2*24;
        bool hot=i==cursor;
        c.fillRect(x,y,115,22,hot?gold:navy);
        badge(c,x+5,y+5,i,hot);
        c.drawText(x+21,y+7,items[i],hot?ink:paper);
        if (hot) c.drawText(x+103,y+7,">",ink);
    }
    if(status==WriteSave::Partial) foot(c,"One copy saved. Continue, then P.",orange);
    else if(status!=WriteSave::Saved) foot(c,"Unsaved game in memory   I Help",orange);
    else foot(c,"1-4 Select   ENTER Play   I Help",ice);
}
void rivals(Canvas& c, uint8_t cursor, uint32_t now) {
    header(c,"CHOOSE A RIVAL","CPU DUEL");
    constexpr int icons[]={4,3,5};
    for (int i=0; i<3; ++i) {
        const bool hot=cursor==i;
        int x=5+i*78;
        c.fillRect(x,20,74,75,hot?gold:navy);
        c.fillRect(x+2,22,70,55,hot?slate:navy);
        badge(c,x+3,23,i,hot);
        creature(c,icons[i],x+13,26,i<2,hot?(now/400)%2:0);
        center(c,x+37,81,ranks[i],hot?ink:paper);
    }
    center(c,120,104,screen::rivalTips[cursor],mint);
    foot(c,"1-3 Select   ENTER Next   K Back");
}
void guide(Canvas& c, int page) {
    const auto& pages=screen::guide;
    header(c,pages[page][0],"v" WILDBAND_VERSION);
    for(int i=0;i<6;i++) c.drawText(9,24+16*i,pages[page][i+1], i==0?mint:paper);
    foot(c,page==4?"ENTER Done   A Previous   K Back":"ENTER Next   A Previous   K Back");
}
int hp(const Team& t) { return t.hp[0]+t.hp[1]; }
} // namespace

void Game::team(Canvas& c) const {
    char text[42];
    bool pick=page_==Page::Starter, pack=page_==Page::Pack;
    if(pack) std::snprintf(text,sizeof(text),"%d/6 CAUGHT",caught(trip_));
    else if(pick) std::snprintf(text,sizeof(text),"Any starter can win!");
    else if(pickingReserve_) std::snprintf(text,sizeof(text),"Lead  %s",species(ours_.lead).name);
#if defined(__EMSCRIPTEN__)
    else if(mode_==Online) std::snprintf(text,sizeof(text),"ONLINE  %s",side_?"Guest":"Host");
#endif
    else std::snprintf(text,sizeof(text),"%s",mode_==Cpu?ranks[int(skill_)]:mode_==Host?"Host":"Join");
    const auto& who=species(cursor_);
    const int tone=int(who.affinity);
    if(pick) {
        // Frame a slice of the battle landscape in the partner's home weather.
        valley(c,40,who.affinity,now_);
        c.fillRect(0,40,134,52,ink);
        c.fillRect(235,40,5,52,ink);
        shadow(c,185,86);
        creature(c,cursor_,161,41,false,now_/390%2);
        for(int i=0;i<4;i++)
            sparkle(c,i%2?219:149,49+i*10,(now_/240+i)%3,light[tone]);
        c.drawHLine(134,92,101,light[tone]);
    }
    header(c,pick?"PICK A PARTNER":pack?"MY CREATURES":pickingReserve_?"PICK A RESERVE":"PICK A LEAD",text);
    for(int i=0;i<Count;i++) {
        const int x=5+(i%3)*42,y=20+(i/3)*39;
        const bool taken=pack ? i==trip_.lead : !pick && pickingReserve_ && i==ours_.lead, hot=i==cursor_;
        c.fillRect(x,y,39,36,hot?gold:taken?mint:navy);
        if (hot || taken) c.fillRect(x+2,y+2,35,32,hot?slate:ink);
        badge(c,x+2,y+2,i,hot);
        if(pack && !trip_.level[i]) center(c,x+22,y+13,"?",dim,2);
        else creature(c,i,x+11,y+7,true,hot?(now_/420)%2:0,24);
        if(taken) c.drawText(x+3,y+24,"L",mint);
    }
    center(c,185,pick?21:19,who.name,pick?light[tone]:paper,2);
    c.fillRect(5,100,230,18,navy);
    if(pick) {
        center(c,120,105,screen::starterTraits[cursor_]);
        shortcut(c,6,"1-6","Browse");
        shortcut(c,90,"ENTER","Choose",gold);
        shortcut(c,196,"K","Back");
        return;
    }
    if(pack && !trip_.level[cursor_]) center(c,185,48,"?",dim,3);
    else creature(c,cursor_,161,34,true,(now_/390)%2);
    if(pack && trip_.level[cursor_]) {
        int lv=trip_.level[cursor_];
        std::snprintf(text,sizeof(text),"Lv%d  %d HP  %s",lv,maxHP(lv),forecasts[tone]);
        center(c,185,87,text,light[tone]);
    } else center(c,185,87,forecasts[tone],light[tone]);
    if(pack) { drawPack(c); return; }
    bool taken=pickingReserve_ && cursor_==ours_.lead;
    center(c,120,105,taken?screen::leading:who.trait,taken?orange:mint);
    foot(c,"1-6 Select   ENTER Pick   K Back");
}

void Game::lobby(Canvas& c) const {
    auto p=link_.phase();
    bool confirm=p==Phase::Confirm, waiting=p==Phase::Waiting || link_.starting();
    valley(c,17,Weather::Gale,now_);
    creature(c,ours_.lead,23,18,true,(now_/410)%2);
    creature(c,ours_.reserve,170,18,false,(now_/410+1)%2);
#if defined(__EMSCRIPTEN__)
    if(mode_==Online) {
        header(c,"ONLINE BATTLE",side_?"Guest":"Host");
        center(c,120,76,"Team ready",mint,2);
        center(c,120,101,"Waiting for your rival...");
        foot(c,"K Leave room");
        return;
    }
#endif
    header(c,mode_==Host?"HOST BATTLE":"JOIN BATTLE","ESP-NOW");
    if(confirm || waiting) {
        center(c,120,75,link_.code(),gold,2);
        center(c,120,100,confirm?"Do both screens show this code?":
               link_.interrupted()?"Link interrupted":
               link_.preparing() || link_.starting()?"Syncing battle...":"Waiting for confirmation",paper);
        foot(c,confirm?"ENTER Codes match    K Cancel":"K Cancel");
    } else {
        center(c,120,76,mode_==Host?"On air":"Listening",mint,2);
        center(c,120,101,mode_==Host?"Friend picks Join battle":"Friend picks Host battle");
        foot(c,"K Cancel");
    }
}

void Game::battle(Canvas& c) const {
    const int elapsed=animation_?int(now_-animatedAt_):0;
    const bool settled=elapsed>=1050;
    const State& initial=animation_?before_:state_;
    const int sky=int(weather(initial));
    char line[48];
    std::snprintf(line,sizeof(line),"T%02u/%u",initial.turn,Limit);
    c.drawText(4,3,line,ice);
    std::snprintf(line,sizeof(line),"%s %dT > %s",forecasts[sky],initial.turn%2?2:1,forecasts[(sky+1)%3]);
    center(c,118,3,line,light[sky]);
    const char* rival=mode_==Story?match_.name:mode_==Cpu?ranks[int(skill_)]:"LINK";
#if defined(__EMSCRIPTEN__)
    if(mode_==Online) rival="ONLINE";
#endif
    right(c,236,3,rival,mode_==Cpu?paper:mint);
    valley(c,13,Weather(sky),now_);
    for(int col=0;col<2;++col) {
        const int i=side_^col, x=col?124:4, dir=col?-1:1;
        const auto& t=initial.team[i];
        const auto& after=state_.team[i];
        const auto move=moves_[i];
        const int hitSlot=animation_ && move==Action::Relay?1-t.active:t.active;
        const int damage=hp(t)-hp(after);
        const bool knocked=animation_ && !after.hp[hitSlot];
        const int slot=elapsed<220?t.active:settled?after.active:hitSlot;
        const auto& who=species(t.id[slot]);
        int cx=x+56, cy=14, pose=(now_/420+col)%2;
        shadow(c,cx,59);
        if(animation_) {
            if(move==Action::Relay && elapsed<430)
                cx-=dir*std::min(elapsed,430-elapsed)/6;
            if((move==Action::Strike || move==Action::Burst) && elapsed<620) {
                pose=2;
                cx+=dir*std::max(0,240-std::abs(elapsed-320))/14;
            }
            if(move==Action::Guard && elapsed<820) {
                c.drawCircle(cx,38,24,mint);
                c.drawCircle(cx,38,25,paper);
            }
            if(elapsed>300 && elapsed<540 && power(initial,i,move)) {
                int shot=cx+dir*(16+(elapsed-300)/3);
                int size=move==Action::Burst?5:2;
                c.fillCircle(shot,36,size+1,ink);
                c.fillCircle(shot,36,size,light[int(who.affinity)]);
                c.fillCircle(shot,36,1,paper);
            }
            if(elapsed>=530 && elapsed<1000 && damage) {
                pose=3;
                cx+=elapsed/64%2?2:-2;
            }
        } else cy+=(now_/310+col)%2;
        if(!settled || after.hp[slot])
            creature(c,t.id[slot],cx-24,cy,!col,pose);
        if(animation_ && elapsed>530 && damage && !(settled && knocked)) {
            std::snprintf(line,sizeof(line),"-%d",damage);
            int px=col?208:6;
            c.fillRect(px,23,26,13,ink);
            center(c,px+13,26,line,orange);
        }

        c.drawText(x,68,who.name,col?paper:gold);
        const int health=elapsed>=530?after.hp[slot]:t.hp[slot];
        std::snprintf(line,sizeof(line),"%d/20",health);
        right(c,x+112,68,line,paper);
        const auto& shown=elapsed>=530?after:t;
        for(int q=0;q<2;++q) c.fillRect(x+58+q*9,68,6,6,q<shown.charge?gold:slate);
        c.fillRect(x,78,100,4,slate);
        if(health) c.fillRect(x,78,5*health,4,health<=6?orange:mint);
        const bool reserve=shown.hp[1-slot]>0;
        c.fillRect(x+104,77,8,6,reserve?mint:slate);
        if(reserve) {
            c.drawHLine(x+105,79,5,ink);
            c.drawVLine(x+107,78,4,ink);
        }
        if(animation_) {
            c.fillRect(x,87,112,32,navy);
            center(c,x+56,91,actions[int(move)],gold);
            if(knocked && elapsed>=530) {
                std::snprintf(line,sizeof(line),"%s out",species(t.id[hitSlot]).name);
                center(c,x+56,105,line,orange);
            } else {
                std::snprintf(line,sizeof(line),"%d HP lost",damage);
                center(c,x+56,105,elapsed<530?"...":line,ice);
            }
        }
    }
    if(animation_) {
        foot(c,"YOU                   RIVAL");
        return;
    }
    if(overlay_!=Overlay::None) return;
    if(moveLocked()) {
        center(c,120,91,link_.interrupted()?"Link interrupted":
               link_.sendingChoice()?"Sending move...":"Move locked",gold,2);
        center(c,120,110,link_.interrupted()?"Trying to reconnect...":
               link_.sendingChoice()?"Choice fixed on this board":"Waiting for rival...",paper);
        foot(c,"I Teams    K Leave");
        return;
    }
    for(int i=0;i<4;++i) {
        const auto a=Action(i);
        bool hot=i==cursor_, enabled=legal(state_,side_,a);
        int x=3+(i%2)*118, y=86+(i/2)*18;
        Color fg=hot?ink:enabled?paper:dim;
        c.fillRect(x,y,116,16,hot?(enabled?gold:ice):navy);
        badge(c,x+3,y+2,i,hot);
        c.drawText(x+18,y+4,actions[i],fg);
        if(!enabled && mode_==Story && a==Action::Burst) {
            std::snprintf(line,sizeof(line),"%d/2",state_.team[side_].charge);
            right(c,x+110,y+4,line,fg);
        } else if(!enabled) right(c,x+110,y+4,"--",fg);
        else {
            const int hit=power(state_,side_,a);
            std::snprintf(line,sizeof(line),"%d",hit);
            right(c,x+110,y+4,hit?line:i==1?"-6":"<>",hot?ink:mint);
        }
    }
    if(link_.starting()) {
        foot(c,"1-4 Choose   Lock waits for rival",gold);
        return;
    }
    const Team& us=state_.team[side_];
    const auto a=Action(cursor_);
    const bool allowed=legal(state_,side_,a);
    const char* hint="";
    if (!allowed) hint=screen::blockedMove(a);
    else if (a==Action::Strike) {
        if(mode_==Story) hint=us.charge==2?"3 Burst ready":"Charge Burst +1";
        else hint=us.charge==2?"Full charge":"+1 charge";
    }
    else if (a==Action::Guard)
        hint=screen::guardCharges(us)?"Block 6, +1":"Block 6";
    else if (a==Action::Burst) hint="Use 2 charges";
    else if (a==Action::Relay) hint=species(us.id[1-us.active]).name;
    c.drawText(4,125,hint,allowed?mint:orange);
    if(showForecast()) {
        std::snprintf(line,sizeof(line),"Foe: %s  ENTER",actions[int(bot_)]);
        right(c,236,125,line,bot_==Action::Burst?orange:gold);
    } else right(c,236,125,"I Teams   ENTER Lock",ice);
}

void Game::roster(Canvas& c) const {
    c.fill(ink);
    header(c,"YOUR TEAM","RIVAL TEAM");
    for(int col=0;col<2;++col) {
        const Team& t=state_.team[side_^col];
        for(int j=0;j<2;++j) {
            int slot=j^t.active, id=t.id[slot], x=4+118*col, y=19+51*j;
            const auto& sp=species(id);
            c.fillRect(x,y,114,48,navy);
            creature(c,id,x+2,y+3,!col,t.hp[slot]?0:3,24);
            c.drawText(x+30,y+5,sp.name,j?ice:paper);
            char label[26];
            std::snprintf(label,sizeof(label),"%d HP  %s",t.hp[slot],forecasts[int(sp.affinity)]);
            c.drawText(x+30,y+17,label,t.hp[slot]?light[int(sp.affinity)]:orange);
            screen::rosterMoves(state_,side_^col,slot,label);
            center(c,x+57,y+33,label,t.hp[slot]?ice:orange);
        }
    }
    foot(c,"Current damage      I Return");
}

void Game::result(Canvas& c) const {
    const bool draw=state_.result==Result::Draw;
    const bool won=(state_.result==Result::HostWin)==(side_==0);
    const int scores[]={hp(state_.team[0]),hp(state_.team[1])};
    const bool pending=resultPending(), wireless=mode_==Host || mode_==Join;
    const char* label=pending?"CHECKING RESULT":wireless?"FINAL SCORE":
                      draw?"DRAW":won?"VICTORY":"DEFEAT";
    center(c,120,5,label,wireless?gold:draw?paper:won?gold:orange,2);
    valley(c,24,weather(before_),now_);
    char info[44];
    if(wireless) {
        // The last confirmation can be lost in just one direction.
        // Keep both scores in the same order regardless of who heard it.
        for(int i=0;i<2;++i) {
            const auto& team=state_.team[i];
            creature(c,team.id[team.active],i?154:38,25,!i,scores[i]?(now_/390+i)%2:3);
            std::snprintf(info,sizeof(info),"%s %d HP%s",i?"Guest":"Host",scores[i],i==side_?" (you)":"");
            center(c,i?180:60,82,info,!pending && scores[i]>scores[1-i]?gold:paper);
        }
    } else {
        for(int i=0;i<2;++i) creature(c,state_.team[side_].id[i],i?154:38,25,!i,(now_/390+i)%2);
        std::snprintf(info,sizeof(info),"You %d HP   /   Rival %d HP",scores[side_],scores[1-side_]);
        center(c,120,82,info,paper);
    }
    if(pending) {
        center(c,120,96,link_.interrupted()?"Link interrupted":"Waiting for rival...",gold);
        center(c,120,110,"Keep both boards in range",ice);
        foot(c,"K Leave without confirmation");
        return;
    }
    std::snprintf(info,sizeof(info),"Turn %d   %s%s",state_.turn-1,
                  scores[0]&&scores[1]?"HP decision":"Knockout",wireless?"   Compare scores":"");
    center(c,120,95,info,ice);
    c.fillRect(4,106,232,15,gold);
#if defined(__EMSCRIPTEN__)
    if(mode_==Online) {
        center(c,120,110,onlineLocked_?"Waiting for a rematch...":"ENTER Rematch",ink);
        foot(c,"Same teams    K Leave room");
        return;
    }
#endif
    center(c,120,110,wireless?"Replay if scores differ or are missing":"ENTER Rematch",ink);
    foot(c,wireless?"ENTER Pair again   T Team   K Menu":"T Change team    K Menu");
}

void Game::drawPack(Canvas& c) const {
    char line[40];
    const int level=trip_.level[cursor_];
    if(level) {
        const int goal=xpGoal(level);
        if(goal) std::snprintf(line,sizeof(line),"XP %d/%d",trip_.xp[cursor_],goal);
        else std::snprintf(line,sizeof(line),"MAX LEVEL");
        c.drawText(12,105,line,gold);
        c.fillRect(79,106,149,6,slate);
        int fill=goal?149*trip_.xp[cursor_]/goal:149;
        if(fill) c.fillRect(79,106,fill,6,mint);
    } else {
        std::snprintf(line,sizeof(line),"Look in %s",screen::habitat(cursor_));
        center(c,120,105,line,mint);
    }
    foot(c,level?"1-6 Select   ENTER Lead   K Back":"1-6 Select   Not caught   K Back");
}

Game::SavePrompt Game::savePrompt() const {
    // Before a journey starts the warning comes from reading storage. No
    // write has taken place, and write_ can still be set to Saved.
    if (saved_ == ReadSave::Newer)
        return {"Newer save","Open this adventure in a newer","version of Wildband.",
                "Your save is unchanged.","Back to title",nullptr,true};
    if (!caught(trip_)) {
        if (saved_ == ReadSave::Unavailable)
            return {"Storage offline","Cannot access your saved game.","Progress will last this session.",
                    "Retry by restarting Wildband.","Play unsaved","Back",true};
        return {"Damaged save","Both save records are unreadable.","Picking a starter replaces the save.",
                "Start a new adventure?","Choose starter","Back",true};
    }
    if (exitUnsaved_) {
        if (write_ == WriteSave::Partial)
            return {"One copy saved","Your progress is saved.","The backup could not be verified.",
                    "Return to the title with one copy?","Return to title","Retry menu"};
        const bool repair = write_ == WriteSave::Missing || write_ == WriteSave::Damaged ||
                            write_ == WriteSave::BackupOnly;
        return {"Exit unsaved?",saveMessage(),
                repair ? "Use 3 Save to restore the records." : "Your latest changes may be lost.",
                "Return to the title without saving?","Leave unsaved","Retry menu"};
    }
    if (write_ == WriteSave::BackupOnly)
        return {"Restore save?",saveMessage(),"Keep the backup and restore",
                "your current adventure from memory?","Restore","Cancel"};
    return {"Restore save?",saveMessage(),"Use the adventure in memory",
            "to replace the missing or bad data?","Restore","Cancel"};
}

const char* Game::worldAction() const {
    if (world::wild(trip_.x,trip_.y)) return "Search";
    if (const auto verb=interact()) return verb;
    return world::hint(trip_.x,trip_.y) ? "Read" : nullptr;
}

void Game::adventureScreen(Canvas& c) const {
    char line[48];
    const auto& j=trip_;
    const bool failed=saveFailed();
    const bool older=revision_.legacy;
    const bool oneCopy=write_==WriteSave::Partial || (!failed && !older && saved_==ReadSave::Recovered);
    int id=j.lead, lv=j.level[id];
    switch(page_) {
    case Page::Starter: case Page::Pack: team(c); return;
    case Page::World: {
        world::draw(c,j.x,j.y,j.facing,now_,now_-moved_,j.circuit,j.caches,destination());
        c.fillRect(0,0,240,14,ink);
        c.drawText(4,3,world::area(j.x,j.y),light[int(world::region(j.x,j.y))]);
        std::snprintf(line,sizeof(line),"%s L%d",species(id).name,lv);
        center(c,129,3,line,paper);
        if(!failed && !oneCopy && !older) for(int i=0;i<Count;i++) {
            int x=178+i*6;
            c.fillRect(x,4,4,6,j.level[i]?light[int(species(i).affinity)]:slate);
            if(j.level[i]) c.drawHLine(x,4,4,paper);
        }
        std::snprintf(line,sizeof(line),"%d/6",caught(j));
        right(c,235,3,oneCopy?"1 COPY":failed?"NO SAVE":older?"OLDER":line,
              failed || oneCopy || older?orange:gold);
        // Show the objective above the controls so reading a sign or a
        // temporary save warning can't erase the next step.
        objective(c,goal());
        c.fillRect(0,120,240,15,ink);
        if(approaching_) foot(c,"Something stirs in the grass!",gold);
        else if(notice_) foot(c,notice_,older || (failed && !std::strcmp(notice_,saveMessage()))?orange:mint);
        else if(write_==WriteSave::Conflict || write_==WriteSave::Busy) foot(c,saveMessage(),orange);
        else {
            if(const auto verb=worldAction()) shortcut(c,4,"ENTER",verb,mint);
            else shortcut(c,4,"WASD","Move");
            shortcut(c,106,"M","Map");
            shortcut(c,150,"I","Team");
            shortcut(c,197,"K","Menu");
        }
        return;
    }
    case Page::TrailMenu: {
        header(c,"TRAIL MENU",world::area(j.x,j.y));
        creature(c,id,8,17,true,now_/410%2);
        std::snprintf(line,sizeof(line),"%s  Lv%d",species(id).name,lv);
        c.drawText(62,23,line,gold);
        std::snprintf(line,sizeof(line),"%d/6 caught   %lu steps",caught(j),(unsigned long)j.steps);
        c.drawText(62,38,line,paper);
        const char* status=failed && !oneCopy?saveMessage():older?"Older save. 2 Team  3 Import":
                           dirty_?"Position changed":
                           oneCopy?"One copy. 3 Save to repair.":"Progress saved";
        c.drawText(62,53,status,failed || oneCopy || older?orange:mint);
        const char* items[]={"Resume","Team",older?"Import":"Save",older?"Import & exit":"Save & exit"};
        for(int i=0;i<4;++i) {
            const int x=4+i%2*117, y=71+i/2*24;
            bool hot=i==cursor_;
            c.fillRect(x,y,115,22,hot?gold:navy);
            badge(c,x+5,y+5,i,hot);
            c.drawText(x+21,y+7,items[i],hot?ink:paper);
        }
        foot(c,"1-4 Select  ENTER OK  M Map  K Resume");
        return;
    }
    case Page::SaveWarning: {
        const auto prompt = savePrompt();
        header(c,"ADVENTURE","SAVE DATA");
        center(c,120,27,prompt.title,orange,2);
        center(c,120,prompt.startup?62:58,prompt.detail);
        center(c,120,prompt.startup?78:76,prompt.reason);
        center(c,120,prompt.startup||exitUnsaved_?96:92,prompt.question,gold);
        if (prompt.back)
            std::snprintf(line,sizeof line,"ENTER %s    K %s",prompt.enter,prompt.back);
        else
            std::snprintf(line,sizeof line,"ENTER or K   %s",prompt.enter);
        foot(c,line);
        return;
    }
    case Page::Wild: drawWild(c); return;
    case Page::Reward: {
        const bool lost=foe_.result==WildResult::Lost, found=foe_.result==WildResult::Caught;
        const bool complete=found && caught(j)==Count;
        std::snprintf(line,sizeof(line),"%s joined!",species(foe_.id).name);
        center(c,120,4,lost?"Back to camp":complete?"All six caught!":found?line:"Victory!",lost?orange:gold,2);
        valley(c,23,foe_.sky,now_);
        if(complete) {
            // Bring the whole collection together for the last capture.
            for(int i=0;i<Count;i++) {
                const int x=8+40*i, y=43-int((now_/170+i)%3)*2;
                c.fillRect(x+1,66,22,3,ink);
                creature(c,i,x,y,i<3,(now_/380+i)%2,24);
                sparkle(c,x+12,y-6,(now_/240+i)%3,gold);
            }
        } else {
            shadow(c,55,69);
            creature(c,id,31,24,true,now_/420%2);
            if(found) {
                shadow(c,185,69);
                creature(c,foe_.id,161,24,false,now_/420%2);
                for(int i=0;i<4;i++) {
                    int x=i%2?219:150, y=31+i*8;
                    sparkle(c,x,y,1+(now_/180+i)%3,gold);
                }
            }
        }
        if(!lost) {
            std::snprintf(line,sizeof(line),"%s Lv%d",species(id).name,lv);
            c.drawText(5,79,line,paper);
            if(!foe_.earned) std::snprintf(line,sizeof(line),"MAX LEVEL");
            else if(foe_.leveled) std::snprintf(line,sizeof(line),"+%d XP   Level up!",foe_.earned);
            else std::snprintf(line,sizeof(line),"+%d XP   %d/%d",foe_.earned,j.xp[id],xpGoal(lv));
            right(c,235,79,line,foe_.leveled?gold:mint);
            if(found) std::snprintf(line,sizeof(line),"%d/6 caught",caught(j));
            else std::snprintf(line,sizeof(line),"%s defeated",species(foe_.id).name);
            c.drawText(5,93,line,mint);
        } else {
            center(c,120,79,"Try Guard before a heavy hit.",paper);
            c.drawText(5,93,"Team healed",mint);
        }
        if(failed) {
            c.fillRect(0,90,240,13,ink);
            center(c,120,93,saveMessage(),orange);
        } else right(c,235,93,"Progress saved",ice);
        objective(c,goal());
        shortcut(c,25,"ENTER","Explore",gold);
        shortcut(c,136,"T",caught(j)>1?"Switch lead":"Team");
        return;
    }
    default: return;
    }
}

void Game::drawWild(Canvas& c) const {
    const int ms=animation_?int(now_-animatedAt_):0;
    const Encounter& start=animation_?prior_:foe_;
    const int id=trip_.lead, wild=foe_.id;
    const bool pulse=animation_ && choice_==WildMove::Catch;
    const bool guard=animation_ && choice_==WildMove::Guard;
    const bool attack=animation_ && !pulse && !guard;
    const bool heavy=start.turn%3==0;
    const bool reply=animation_ && foe_.hp && foe_.result!=WildResult::Caught;
    const int leadLv=trip_.level[id]-(animation_ && foe_.leveled);
    const int sky=int(foe_.sky);
    const int odds=chance(trip_,foe_);
    const int target=maxHP(foe_.level)/3;
    const auto selection=WildMove(cursor_);
    const int hit=!animation_ && available(trip_,foe_,selection) ? damage(trip_,foe_,selection) : 0;
    char line[48];
    c.drawText(4,3,"WILD",paper);
    c.drawText(36,3,forecasts[sky],light[sky]);
    if(!animation_ && overlay_==Overlay::None) {
        if(odds==100) center(c,128,3,"Sure catch!",gold);
        else if(heavy) center(c,128,3,"Heavy hit!",orange);
        else center(c,128,3,odds?"1-4 Choose":xpGoal(leadLv)?"Train for XP":"Max level",mint);
        right(c,236,3,"K Run",ice);
    }
    valley(c,13,foe_.sky,now_);
    for(int side=0;side<2;side++) {
        const int who=side?wild:id, lv=side?foe_.level:leadLv;
        const int x=side?124:4, mid=x+56;
        const int health=side?(ms>=350?foe_.hp:start.hp):(ms>=670?foe_.playerHP:start.playerHP);
        const int full=maxHP(lv);
        const bool hurt=side?(attack&&ms>=320&&ms<570):(reply&&!guard&&ms>=650&&ms<935);
        int cx=mid, pose=hurt?3:int((now_/440+side)%2);
        if(!side && attack && ms<320) {cx+=(160-std::abs(ms-160))/8; pose=2;}
        if(side && reply && ms>=480 && ms<780) {cx-=(150-std::abs(ms-630))/8; pose=2;}
        if(hurt) cx+=ms/43%2?2:-2;
        shadow(c,mid,59);
        if(health || (side&&ms<580) || (!side&&ms<900)) {
            if(side && pulse && foe_.result==WildResult::Caught && ms>600)
                creature(c,who,cx-12,27,false,pose,24);
            else creature(c,who,cx-24,14,!side,pose);
        }
        if(!side && guard) c.drawCircle(mid,38,24,mint);
        if(side && pulse && ms>160 && (ms<620 || foe_.result==WildResult::Caught)) {
            const int r=std::max(14,28-(ms-160)/38);
            c.drawCircle(mid,38,r,gold);
            c.drawCircle(mid,38,r-2,paper);
            for(int n : {-1,1}) {
                c.drawHLine(mid+n*(r+6)-3,36,7,gold);
                c.drawVLine(mid+n*(r+6),33,7,paper);
            }
        }
        std::snprintf(line,sizeof(line),"%s L%d",species(who).name,lv);
        c.drawText(x,68,line,side?paper:gold);
        std::snprintf(line,sizeof(line),"%d/%d",health,full);
        right(c,x+112,68,line,ice);
        const int width=side?112:92;
        c.fillRect(x,78,width,4,slate);
        const int filled=width*health/full;
        if(health) c.fillRect(x,78,filled,4,side && odds==100?gold:health*3<=full?orange:mint);
        if(side) {
            // The orange segment previews this move. The gold notch marks
            // the last whole HP value that guarantees a catch.
            if(hit) {
                const int left=width*std::max(0,health-hit)/full;
                c.fillRect(x+left,78,filled-left,4,orange);
                c.drawVLine(x+left,78,4,paper);
            }
            if(odds) {
                const int mark=x+width*target/full;
                c.drawVLine(mark-1,77,6,ink);
                c.fillRect(mark,77,2,6,gold);
                c.drawVLine(mark+2,77,6,ink);
            }
        } else for(int q=0;q<2;q++) c.fillRect(x+96+q*9,77,7,6,q<foe_.charge?gold:slate);
    }
    if(animation_) {
        if((attack||pulse) && ms<360) {
            int x=74+ms/4;
            c.fillCircle(x,36,4,ink);
            c.fillCircle(x,36,3,pulse?gold:light[sky]);
        }
        c.fillRect(4,88,232,29,navy);
        center(c,120,92,pulse?"Casting a signal...":actions[int(choice_)],gold);
        center(c,120,105,ms>340?foe_.log:"...",paper);
        foot(c,"");
        return;
    }
    if(overlay_!=Overlay::None) return;
    for(int i=0;i<4;i++) {
        const auto move=WildMove(i);
        const bool hot=i==cursor_, enabled=available(trip_,foe_,move);
        int x=3+i%2*118,y=86+i/2*18;
        const Color fg=hot?ink:enabled?paper:dim;
        c.fillRect(x,y,116,16,hot?(enabled?gold:ice):navy);
        badge(c,x+3,y+2,i,hot);
        c.drawText(x+18,y+4,i==3?"Catch":actions[i],fg);
        if(!enabled && i==2) std::snprintf(line,sizeof(line),"%d/2",foe_.charge);
        else if(!enabled) std::snprintf(line,sizeof(line),"%s",i==3?"Owned":"Rest");
        else if(i==3) std::snprintf(line,sizeof(line),"%d%%",odds);
        else if(i==1) std::snprintf(line,sizeof(line),"Block");
        else std::snprintf(line,sizeof(line),"-%d HP",damage(trip_,foe_,move));
        right(c,x+110,y+4,line,hot?ink:enabled?mint:dim);
    }
    const auto prompt=screen::wildPrompt(trip_,foe_,selection,hit,line);
    if(prompt.key) shortcut(c,4,prompt.key,prompt.text,prompt.color);
    else foot(c,prompt.text,prompt.color);
}

// Keep the visible shortcut and the spoken advice in sync, including
// suggestions to use a different move when the selection is unavailable.
screen::WildPrompt screen::wildPrompt(const Journey& j, const Encounter& foe, WildMove selection,
                                      int hit, char (&line)[48]) {
    const int odds=chance(j,foe);
    const auto hint=catchHint(j,foe,selection);
    if(hint==CatchHint::FinishStrike || hint==CatchHint::FinishBurst) {
        const bool burst=hint==CatchHint::FinishBurst;
        const auto move=burst?WildMove::Burst:WildMove::Strike;
        return {selection==move?"ENTER":burst?"3":"1",
                burst?"Burst wins this turn!":"Strike wins this turn!",gold};
    } else if(hint==CatchHint::Run) {
        return {"K","Run. A counter will KO you.",orange};
    } else if(hint==CatchHint::Guard) {
        return {selection==WildMove::Guard?"ENTER":"2",
                hit>=foe.hp?"Guard. This hit will KO the foe!":"Guard blocks a lethal hit.",orange};
    } else if(hint==CatchHint::Risk) {
        std::snprintf(line,sizeof(line),"Catch %d%%. Miss = KO. K Run",odds);
        return {selection==WildMove::Catch?"ENTER":"4",line,orange};
    } else if(selection==WildMove::Catch && odds==100) {
        std::snprintf(line,sizeof(line),"Catch %s now!",species(foe.id).name);
        return {"ENTER",line,gold};
    } else if(odds && hit>=foe.hp) {
        if(odds<100 && damage(j,foe,WildMove::Strike)<foe.hp)
            return {"1","Strike instead. Burst will KO!",orange};
        return {"4","Catch instead. This hit will KO!",orange};
    } else if(odds==100) {
        return {"4","Select Catch, then press ENTER",gold};
    } else if(selection==WildMove::Catch) {
        if(odds) return {"ENTER","Try now. Strike raises the odds.",gold};
        if(xpGoal(j.level[j.lead])) return {"1","Strike for XP. Already caught.",ice};
        bool canTrain=false;
        for(auto lv:j.level) if(xpGoal(lv)) canTrain=true;
        return {"K",canTrain?"Run, then I to switch leads.":"Run. Already caught, max level.",ice};
    } else if(selection==WildMove::Guard) {
        if(foe.guarded) return {"1",guardRecover,ice};
        return {"ENTER",j.lead==4 && foe.charge<2?"Block all hits and gain charge":"Block all damage this turn",mint};
    } else if(selection==WildMove::Burst && !hit) {
        return {nullptr,burstCharge,ice};
    } else if(odds) {
        if(hint==CatchHint::SureNext)
            std::snprintf(line,sizeof(line),"%s for a sure catch next!",actions[int(selection)]);
        else
            std::snprintf(line,sizeof(line),"%s   Catch at %d HP or less",actions[int(selection)],maxHP(foe.level)/3);
        return {"ENTER",line,gold};
    }
    return {"ENTER",selection==WildMove::Burst?"Burst uses both charges":
            foe.charge==2?"Strike   3 Burst is ready":"Strike adds a Burst charge",gold};
}

void Game::draw(Canvas& c) const {
    c.fill(ink);
    switch(page_) {
        case Page::Home: menu(c,cursor_,now_,caught(trip_)!=0,write_); break;
        case Page::Starter: case Page::World: case Page::Pack: case Page::TrailMenu:
        case Page::Wild: case Page::Reward: case Page::SaveWarning: adventureScreen(c); break;
        case Page::Map: case Page::Challenge: case Page::Prize: case Page::Tune:
        case Page::Journal: case Page::Chorus: drawStory(c); break;
        case Page::Rival: rivals(c,cursor_,now_); break;
        case Page::Team: team(c); break;
        case Page::Guide: guide(c,guide_); break;
        case Page::Lobby: lobby(c); break;
        case Page::Battle: battle(c); break;
        case Page::Result: result(c); break;
        case Page::Error:
            header(c,"WIRELESS","ESP-NOW");
            center(c,120,35,"Link closed",orange,2);
            center(c,120,66,problem_);
            center(c,120,86,"Check both games use v" WILDBAND_VERSION,ice);
            if(missingScore_) center(c,120,105,"No final score. Replay this duel.",gold);
            foot(c,"ENTER Retry   K Menu");
            break;
    }
    if (overlay_==Overlay::Roster) roster(c);
    if (overlay_==Overlay::Quit || overlay_==Overlay::Flee) {
        // Replace the move picker. Keep the creatures and HP visible, and
        // leave the last line free for a connection warning.
        const bool flee=overlay_==Overlay::Flee;
        c.fillRect(4,86,232,35,navy);
        c.drawRect(4,86,232,35,gold);
        center(c,120,89,flee?"Run away?":"Leave battle?",paper,2);
        center(c,120,108,flee?"ENTER Flee    K Stay":"ENTER Leave    K Stay",gold);
        if (!flee && mode_==Story && match_.stage==circuit::Stages)
            foot(c,"Leaving ends your streak.",orange);
    }
    if (overlay_!=Overlay::None && radioUp_ && link_.interrupted()) {
        foot(c,overlay_==Overlay::Roster?"Link interrupted    I Return":
               "Link interrupted    Reconnecting...",orange);
    }
}
} // namespace wb
