#pragma once
#include "circuit.h"

namespace wb::story {
constexpr int FirstBox = circuit::Stages, Grass = FirstBox + 3;
constexpr int LastTrainer = circuit::Stages - 1;
struct Box {
    const char *name, *perk;
    uint8_t switches;
};
constexpr Box boxes[] = {
    {"Sun coil",   "Start wild fights with 1 charge.", 0b0101},
    {"Lake lens",  "Find missing species first.",       0b1101},
    {"Gale cell",  "Start trainer duels with +1 charge.",0b10110},
};
constexpr uint8_t full(int box) { return (1u << (box + 4)) - 1; }
uint8_t flip(int box, int index);
uint8_t startPuzzle(int box);
int hint(int box, uint8_t lamps);
int target(const Journey& j, int tracking);
}
