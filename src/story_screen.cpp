#include "game.h"
#include "screen_text.h"
#include "story.h"
#include "art.h"
#include "world.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace wb {
namespace {
using CardGFX::Canvas;
using Color=uint16_t;
constexpr Color rgb(unsigned v) {
    return ((v>>8)&0xf800) | ((v>>5)&0x7e0) | ((v>>3)&31);
}
constexpr auto ink=rgb(0x10172d), navy=rgb(0x20304a), slate=rgb(0x344967),
    paper=rgb(0xfff7dd), gold=rgb(0xffda67), mint=rgb(0x66efbe), ice=rgb(0xb0cfdd),
    red=rgb(0xff8568), sky=rgb(0x70dafa), purple=rgb(0xc79bff);
constexpr Color accents[]={gold,sky,purple};
constexpr const char* skies[]={"SUN","RAIN","GALE"};
void center(Canvas& c,int x,int y,const char* text,Color col=paper,int scale=1) {
    c.drawText(x-c.textWidth(text,scale)/2,y,text,col,scale);
}
void heading(Canvas& c,const char* left,const char* right) {
    c.drawText(5,3,left,gold);
    c.drawText(235-c.textWidth(right),3,right,ice);
    c.drawHLine(5,14,230,slate);
}
void footer(Canvas& c,const char* text) {
    c.fillRect(0,121,240,14,ink);
    center(c,120,125,text,ice);
}
void spark(Canvas& c,int x,int y,Color col,int r) {
    c.drawHLine(x-r,y,2*r+1,col); c.drawVLine(x,y-r,2*r+1,col);
    c.setPixel(x,y,paper);
}
void radio(Canvas& c,int x,int y,Color col,uint32_t now) {
    for(int s : {-1,1}) for(int r=5;r<=11;r+=3) {
        const int dx=x+s*r, h=(r-1)/2;
        Color glow=(now/210)%3==unsigned((r-5)/3)?paper:col;
        c.drawVLine(dx,y-h,2*h+1,glow);
        for(int sign : {-1,1}) c.setPixel(dx-s,y+sign*(h+1),glow);
    }
    c.fillRect(x-2,y-2,5,5,col);
    c.drawVLine(x,y,14,col);
    for(int s : {-1,1}) c.drawLine(x,y+3,x+5*s,y+13,col);
    c.drawHLine(x-6,y+13,13,col);
}
void meter(Canvas& c,int x,int y,int w,int n,int total,Color col) {
    for(int i=0;i<total;++i) {
        int left=x+i*w/total, width=(i+1)*w/total-i*w/total-2;
        c.fillRect(left,y,width,6,i<n?col:slate);
        if(i<n) c.drawHLine(left,y,width,paper);
    }
}
void map(Canvas& c,const Journey& j,int selected,uint32_t now) {
    const int id=selected==4?-1:selected==5?j.circuit-1:story::target(j,selected);
    const bool locked=selected==5 && !j.circuit;
    const auto match=circuit::next(j);
    char line[44];
    std::snprintf(line,sizeof line,"%d/8 SIGNALS",std::min<int>(j.circuit,8));
    heading(c,"THE DAWN CHORUS",j.circuit==9?"ON AIR":line);
    constexpr Color forest[]={rgb(0x215c48),rgb(0x14485a),rgb(0x794254)};
    constexpr Color field[]={rgb(0x88c36e),rgb(0x54b59c),rgb(0xd8975b)};
    constexpr Color patch[]={rgb(0x3a904f),rgb(0x35928e),rgb(0x8a659f)};
    for(int y=0;y<world::Height;++y) for(int x=0;x<world::Width;++x) {
        const char t=world::terrainAt(x,y);
        const int region=int(world::region(x,y));
        const auto color=t=='~'?rgb(0x36669b):t=='T'?forest[region]:
            t=='*'?patch[region]:t=='='?rgb(0xffd187):
            t=='B'||t=='Z'?paper:t=='.'?field[region]:slate;
        c.fillRect(5+3*x,19+3*y,3,3,color);
    }
    for(int n=0;n<story::Grass;++n) {
        const int x=6+3*world::siteX(n), y=20+3*world::siteY(n);
        const bool box=n>=story::FirstBox;
        const bool done=box?(j.caches & (1<<(n-story::FirstBox))):n<j.circuit;
        c.fillRect(x-2,y-2,5,5,ink);
        c.fillRect(x-1,y-1,3,3,done?mint:box?red:paper);
    }
    const int tx=6+3*(id<0?world::SpawnX:world::siteX(id));
    const int ty=20+3*(id<0?world::SpawnY:world::siteY(id));
    if(!locked) {
        c.drawRect(tx-4,ty-4,9,9,ink);
        c.drawRect(tx-3,ty-3,7,7,now/350%2?gold:paper);
        c.fillRect(tx-1,ty-1,3,3,gold);
    }
    const int px=6+3*j.x,py=20+3*j.y;
    c.fillCircle(px,py,3,ink);
    c.fillCircle(px,py,2,now/400%2?red:paper);
    const char* rows[]={"Story",story::boxes[0].name,story::boxes[1].name,
                        story::boxes[2].name,"Fly to camp","Fly to flag"};
    for(int i=0;i<6;i++) {
        const int y=18+i*14;
        bool hot=i==selected;
        bool got=i>0 && i<=3 && (j.caches&(1<<(i-1)));
        c.fillRect(139,y,97,13,hot?gold:navy);
        std::snprintf(line,sizeof line,"%d %s",i+1,rows[i]);
        c.drawText(143,y+3,line,hot?ink:got?mint:i==5&&!j.circuit?ice:paper);
        if(got) c.fillRect(228,y+5,4,4,hot?ink:mint);
    }
    if(selected==0) {
        if(id==story::Grass) std::snprintf(line,sizeof line,"First catch: grass east of camp");
        else std::snprintf(line,sizeof line,"%s / %s",match.name,match.place);
    } else if(selected<=3) {
        std::snprintf(line,sizeof line,"%s",story::boxes[selected-1].perk);
    } else std::snprintf(line,sizeof line,"%s",selected==4?"Return to camp now":locked?
                         screen::flagLocked:"Return to last beaten trainer");
    center(c,120,108,line,locked?ice:mint);
    const bool tuned=selected>=1 && selected<=3 && (j.caches & (1<<(selected-1)));
    footer(c,locked?"I Journal     K Back":tuned?"ENTER Story    I Journal    K Back":
           selected<4?"ENTER Track    I Journal    K Back":"ENTER Fly      I Journal    K Back");
}

void journal(Canvas& c,const Journey& j,int index,uint32_t now) {
    int peak=0;
    for (auto lv:j.level) peak=std::max<int>(peak,lv);
    int boxes=(j.caches&1)+((j.caches>>1)&1)+((j.caches>>2)&1);
    struct Entry { const char *title,*text,*tip; int score,goal; Color color; };
    const Entry pages[]={
        {"First friends","The tower lost its morning chorus.","Catch a friend in the tall grass.",caught(j),2,gold},
        {"Signal hunt","Eight trainers hold the lost calls.","Follow the gold arrow. ENTER duels.",j.circuit,8,sky},
        {"Field guide","Each habitat hides two species.","Look in meadow, reeds and ridge.",caught(j),6,mint},
        {"Tinker","Three boxes power up your team.","Track one with M and choose 2-4.",boxes,3,red},
        {"Trail master","Train any creature to level 10.","At Lv4 start story duels charged.",peak,10,purple},
        {"Dawn Chorus","Bring the calls to Dawn's tower.","Beat Dawn and play the encore.",j.circuit,9,gold}
    };
    const auto& e=pages[index];
    char line[42];
    std::snprintf(line,sizeof line,"%d / 6",index+1);
    heading(c,"RANGER JOURNAL",line);
    const bool done=e.score>=e.goal;
    c.fillRect(5,19,230,49,navy);
    if(index==2) {
        for(int n=0;n<Count;++n) {
            if (j.level[n]) creature(c,n,13+n*38,39,n<3,(now/400+n)%2,24);
            else center(c,25+n*38,47,"?",slate,2);
        }
    } else {
        for(int i=0;i<12;++i) {
            const int h=3+(i*7+int(now/170))%13;
            for(int dx : {-1,1}) c.fillRect(119+dx*(18+i*7),53-h/2,3,h,done?e.color:slate);
        }
        radio(c,120,49,e.color,now);
    }
    center(c,120,22,e.title,e.color,2);
    center(c,120,73,e.text);
    center(c,120,86,e.tip,ice);
    meter(c,8,104,152,std::min(e.score,e.goal),e.goal,e.color);
    std::snprintf(line,sizeof line,"%d / %d",e.score,e.goal);
    center(c,198,103,done?"COMPLETE":line,done?mint:paper);
    if(index==5 && done) {
        std::snprintf(line,sizeof line,"Tower wins in a row  %d   Best  %d",j.streak,j.best);
        c.fillRect(0,84,240,12,ink); center(c,120,86,line,ice);
    }
    footer(c,index==5 && done?"ENTER Replay ending    1-6    K Map":"1-6 Pages    ENTER Trail    K Map");
}

void tuning(Canvas& c,int box,int lights,int cursor,uint32_t now,const char* warning) {
    const int count=4+box, step=216/count;
    bool done=lights==story::full(box);
    const Color accent=accents[box];
    heading(c,"SIGNAL BOX",story::boxes[box].name);
    center(c,120,21,done?"TUNED!":"Light every lamp",done?mint:paper,2);
    c.fillRect(6,42,228,46,navy);
    c.drawHLine(16,58,208,slate);
    for(int i=0;i<count;++i) {
        const int x=12+step*i+step/2;
        const bool lit=lights&(1<<i), selected=!done && cursor==i;
        if(selected) c.drawRect(x-15,43,31,44,paper);
        c.fillCircle(x,58,11,ink);
        c.fillCircle(x,58,8,lit?accent:slate);
        if(lit) spark(c,x,58,paper,4);
        else c.drawHLine(x-3,58,7,ice);
        if(done && (i+now/310)%2) spark(c,x+10,49,mint,2);
        char key[]={char('1'+i),0};
        center(c,x,74,key,selected?gold:paper);
    }
    if(done) {
        center(c,120,94,story::boxes[box].perk,mint);
        center(c,120,108,warning?warning:"Upgrade active",warning?red:paper);
        footer(c,"ENTER Back to the trail");
    } else {
        center(c,120,94,"Choose a lamp. ENTER flips it");
        center(c,120,107,"and its neighbors. I picks a hint.",ice);
        footer(c,"Numbers Select    ENTER Flip    K Exit");
    }
}

void chorus(Canvas& c,uint32_t now) {
    constexpr Color dawn[]={rgb(0x51396d),rgb(0xa74b79),rgb(0xe1726a),
        rgb(0xffa062),rgb(0xffce79),rgb(0xffedac)};
    for(int i=0;i<6;++i) c.fillRect(0,24+i*10,240,10,dawn[i]);
    c.fillCircle(120,65,23,paper);
    for(int i=0;i<16;++i) {
        int x=(i*41+now/120)%240;
        spark(c,x,28+(i*37)%25,gold,1+(now/350+i)%2);
    }
    for(int x=0;x<240;x+=2) {
        int h=7+std::abs(x%48-24)/2;
        c.fillRect(x,84-h,2,h,rgb(0xb45766));
        h=6+std::abs(x%34-17)/2;
        c.fillRect(x,87-h,2,h,navy);
    }
    radio(c,120,54,ink,now);
    c.fillRect(0,82,240,8,navy);
    for(int i=0;i<Count;++i) {
        const int x=5+40*i, y=60-2*((now/220+i)%3);
        c.drawHLine(x,86,29,ink);
        creature(c,i,x+3,y,i<3,(now/330+i)%2,24);
    }
    center(c,120,5,"THE DAWN CHORUS",gold,2);
    center(c,120,94,"The whole valley answers your call.",paper);
    center(c,120,108,"Encore duels unlocked at the tower!",mint);
    footer(c,"ENTER Keep exploring");
}
} // namespace

void Game::drawStory(Canvas& c) const {
    using namespace story;
    const auto& j=trip_;
    const auto& m=match_;
    // At 14 HP the lead may fall before a scripted Burst or Relay.
    const char* tip=assist_?"Check 'Foe' before each move.":m.tip;
    const char* warning=saveFailed()?saveMessage():nullptr;
    const bool encore=m.stage==circuit::Stages;
    char line[52];
    switch(page_) {
    case Page::Map: map(c,j,cursor_,now_); break;
    case Page::Journal: journal(c,j,cursor_,now_); break;
    case Page::Tune: tuning(c,box_,lights_,cursor_,now_,warning); break;
    case Page::Chorus: chorus(c,now_); break;
    case Page::Challenge: {
        std::snprintf(line,sizeof line,"DUEL %d / 9",m.stage+1);
        heading(c,practice_?"PRACTICE":encore?"TOWER ENCORE":line,m.place);
        center(c,120,20,m.intro,paper);
        for(int col=0; col<2; ++col) {
            const int x=4+col*128;
            const Pair pair=col?m.foe:Pair{j.lead,reserve_};
            c.fillRect(x,33,104,50,navy);
            c.drawText(x+5,36,col?m.name:"YOU",col?gold:mint);
            creature(c,pair.lead,x+9,45,!col,now_/400%2,24);
            creature(c,pair.reserve,x+65,45,!col,1-now_/400%2,24);
            center(c,x+24,72,species(pair.lead).name,ice);
            center(c,x+79,72,species(pair.reserve).name,paper);
        }
        center(c,120,45,"VS",gold);
        center(c,120,62,skies[int(m.sky)],accents[int(m.sky)]);
        center(c,120,89,tip,mint);
        if(encore) std::snprintf(line,sizeof line,"Streak %d   Best %d   Quit ends run",j.streak,j.best);
        else if(assist_) std::snprintf(line,sizeof line,"Assist ON: full charge, foes 14 HP");
        else std::snprintf(line,sizeof line,"%s",practice_?"Practice duel. No XP at stake.":
            !j.level[reserve_]?"Borrow a partner for this match.":"Win by KO or most HP after 12 turns.");
        center(c,120,104,line,assist_?gold:ice);
        footer(c,encore?(canSwap()?"T Reserve    ENTER Duel    K Back":"ENTER Duel    K Back"):
               canSwap()?"I Assist  T Swap  ENTER Duel  K Back":"I Assist    ENTER Duel    K Back");
        break;
    }
    case Page::Prize: {
        const bool won=state_.result==Result::HostWin;
        const bool final=won && !practice_ && m.stage==LastTrainer;
        heading(c,practice_?"PRACTICE":encore?"TOWER ENCORE":m.place,m.name);
        const char* title=won?(practice_?"WELL PLAYED":encore?"ENCORE WIN":final?"ON AIR!":"SIGNAL FOUND"):
                          state_.result==Result::Draw?"DRAW":"TRY AGAIN";
        center(c,120,20,title,won?gold:red,2);
        center(c,120,40,won?(practice_?"Your team is ready for the trail.":m.victory):tip);
        for(int i=0;i<2;++i) {
            const int x=5+117*i, id=state_.team[0].id[i];
            c.fillRect(x,54,113,33,navy);
            creature(c,id,x+2,58,!i,now_/350%2,24);
            c.drawText(x+30,59,species(id).name,prize_.leveled[i]?gold:paper);
            if(!j.level[id]) std::snprintf(line,sizeof line,"Loaner");
            else if(prize_.xp[i]) std::snprintf(line,sizeof line,"Lv%d%s +%d XP",j.level[id],prize_.leveled[i]?"!":"",prize_.xp[i]);
            else std::snprintf(line,sizeof line,"Lv%d",j.level[id]);
            c.drawText(x+30,74,line,mint);
        }
        const auto hp=[](const Team& t){return t.hp[0]+t.hp[1];};
        const int us=hp(state_.team[0]),them=hp(state_.team[1]);
        const bool decision=us && them;
        const bool extraRow=encore && decision;
        if(decision) {
            std::snprintf(line,sizeof line,"HP decision   You %d    Foe %d",us,them);
            center(c,120,extraRow?89:93,line,extraRow?paper:gold);
        }
        if(encore) {
            std::snprintf(line,sizeof line,"Win streak  %d     Record  %d",j.streak,j.best);
            center(c,120,extraRow?100:93,line,gold);
        } else if(!decision) meter(c,20,94,202,std::min<int>(8,j.circuit),8,gold);
        center(c,120,extraRow?111:107,warning?warning:final?"The tower is singing again!":won?goal():
               encore?"Keep trying to beat your record.":assist_?"Try Guard when you see Foe: Burst.":
               "Try I Assist before the next duel.",warning?red:ice);
        footer(c,final?"ENTER See the finale":won?"ENTER Return to trail":"ENTER Retry    K Return to trail");
        break;
    }
    default: break;
    }
}
} // namespace wb

