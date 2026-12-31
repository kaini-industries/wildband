#pragma once
#include "battle.h"
#include "story.h"
#include "training.h"
#include <algorithm>
#include <cstdio>

// The framebuffer and the browser's live region describe the same choices.
namespace wb::screen {
inline constexpr const char* forecasts[] = {"SUN","RAIN","GALE"};
inline constexpr const char* actions[] = {"Strike","Guard","Burst","Relay"};
inline constexpr const char* ranks[] = {"Rookie","Ranger","Ace"};
inline constexpr const char* rivalTips[] = {
    "Likes to strike. Watch for Burst.",
    "Adapts to your available moves.",
    "Plans ahead for the next forecast."
};
inline constexpr const char* starterTraits[Count] = {
    "A shy flier. Rain boosts its Burst.",
    "A tiny bell. Sun boosts its Burst.",
    "A leaf kite. Gales boost its Burst.",
    "Sharp quills give the hardest Strike!",
    "A patient frog. Guard charges Burst.",
    "An owl with the best Burst in gales."
};
inline constexpr auto leading = "Already leading. Pick another.";
inline constexpr auto flagLocked = "Win your first duel to unlock";
inline constexpr auto guardRecover = "Strike while Guard recovers.";
inline constexpr auto burstCharge = "Burst needs 2 charges. Strike adds 1.";

inline const char* habitat(int id) {
    constexpr const char* areas[]={"Ember Meadow","Mirror Lake","Kite Ridge"};
    return areas[int(species(id).affinity)];
}

struct MapEntry {
    int site;
    const char* action;
    char detail[44];
    bool tuned=false;
};

inline MapEntry mapEntry(const Journey& j, int selected) {
    MapEntry entry{story::target(j,selected),"Track",{}};
    if (selected==0) {
        const auto match=circuit::next(j);
        if (entry.site==story::Grass)
            std::snprintf(entry.detail,sizeof entry.detail,"First catch: grass east of camp");
        else std::snprintf(entry.detail,sizeof entry.detail,"%s / %s",match.name,match.place);
    } else if (selected<=3) {
        entry.tuned=j.caches & (1<<(selected-1));
        if (entry.tuned) entry.action="Track story";
        std::snprintf(entry.detail,sizeof entry.detail,"%s",story::boxes[selected-1].perk);
    } else {
        const bool locked=selected==5 && !j.circuit;
        entry.site=selected==4 ? -1 : j.circuit-1;
        entry.action=locked ? nullptr : "Fly";
        std::snprintf(entry.detail,sizeof entry.detail,"%s",selected==4 ? "Return to camp now" :
                      locked ? flagLocked : "Return to last beaten trainer");
    }
    return entry;
}

struct WildPrompt {
    const char *key, *text;
    uint16_t color;
};
// The text may reference the caller's scratch buffer.
WildPrompt wildPrompt(const Journey&, const Encounter&, WildMove, int hit, char (&line)[48]);

inline const char* blockedMove(Action a) {
    return a==Action::Guard ? "Guard on cooldown" :
           a==Action::Burst ? "Need 2 charges" : "No reserve";
}

inline bool guardCharges(const Team& team) {
    return team.id[team.active]==4 && team.charge<2;
}

inline void rosterMoves(State preview, int side, int slot, char (&label)[26]) {
    preview.team[side].active = slot;
    if (!preview.team[side].hp[slot]) std::snprintf(label,sizeof label,"Knocked out");
    else std::snprintf(label,sizeof label,"Strike %d  Burst %d",
                       power(preview,side,Action::Strike),power(preview,side,Action::Burst));
}

inline constexpr const char* guide[][7] = {
    {"THE DAWN CHORUS  1/5","Win 8 signals. Revive the tower!",
     "WASD or arrows walk. ENTER talks,",
     "reads signs or searches tall grass.",
     "M opens the map. J opens your log.",
     "I shows your team. K opens the menu.",
     "P saves. Continue resumes the story."},
    {"WILD CREATURES  2/5","Find all six in the tall grass!",
     "Strike to weaken. At 1/3 HP or less,",
     "Catch always works. Avoid a KO!",
     "Guard blocks heavy hits. K flees.",
     "Your lead earns XP up to level 10.",
     "Health resets after every battle."},
    {"DUELS           3/5","Pick a lead and a reserve.",
     "Both players lock a move in secret.","Hits land together. A reserve steps",
     "in automatically after a knockout.","Win by KO or most team HP after","12 turns. Equal HP means a draw."},
    {"DUEL MOVES      4/5","Strike adds one team charge.",
     "Guard blocks 6. Skip a turn before","using Guard again. Relay swaps out",
     "before hits. Your reserve takes it.","Burst uses two charges. Matching","weather boosts it for two turns."},
    {"RADIO DUELS     5/5","One player hosts. The other joins.",
     "Pick your teams on both devices.","Compare both six-digit codes.",
     "Confirm only if they match.","I shows both teams in battle.","K opens the leave menu."}
};

struct JournalEntry {
    const char *title, *text, *tip;
    int score, goal;
    bool complete() const { return score >= goal; }
};

inline JournalEntry journalEntry(const Journey& j, int index) {
    int peak=0;
    for (auto lv:j.level) peak=std::max<int>(peak,lv);
    const int boxes=(j.caches&1)+((j.caches>>1)&1)+((j.caches>>2)&1);
    const JournalEntry pages[]={
        {"First friends","The tower lost its morning chorus.","Catch a friend in the tall grass.",caught(j),2},
        {"Signal hunt","Eight trainers hold the lost calls.","Follow the gold arrow. ENTER duels.",j.circuit,8},
        {"Field guide","Each habitat hides two species.","Look in meadow, reeds and ridge.",caught(j),6},
        {"Tinker","Three boxes power up your team.","Track one with M and choose 2-4.",boxes,3},
        {"Trail master","Train any creature to level 10.","At Lv4 start story duels charged.",peak,10},
        {"Dawn Chorus","Bring the calls to Dawn's tower.","Beat Dawn and play the encore.",j.circuit,9}
    };
    return pages[index];
}
} // namespace wb::screen
