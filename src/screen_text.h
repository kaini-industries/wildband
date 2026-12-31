#pragma once
#include "battle.h"
#include <cstdio>

// The framebuffer and the browser's live region describe the same choices.
namespace wb::screen {
inline constexpr const char* forecasts[] = {"SUN","RAIN","GALE"};
inline constexpr const char* actions[] = {"Strike","Guard","Burst","Relay"};
inline constexpr auto leading = "Already leading. Pick another.";
inline constexpr auto flagLocked = "Win your first duel to unlock";
inline constexpr auto guardRecover = "Strike while Guard recovers.";
inline constexpr auto burstCharge = "Burst needs 2 charges. Strike adds 1.";

inline const char* blockedMove(Action a) {
    return a==Action::Guard ? "Guard on cooldown" :
           a==Action::Burst ? "Need 2 charges" : "No reserve";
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
} // namespace wb::screen
