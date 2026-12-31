#pragma once
#include "battle.h"
#include <cardgfx_canvas.h>

namespace wb::world {
constexpr uint8_t SpawnX = 21, SpawnY = 14;
constexpr int Width = 43, Height = 27;

char terrainAt(int x, int y);
bool walkable(int x, int y);
bool wild(int x, int y);
Weather region(int x, int y);
const char* area(int x, int y);
// Returns a local interaction within reach, or nullptr.
const char* hint(int x, int y);

// Stand beside a site on clear ground. Grass and signs retain their actions.
// Return a trainer (0..8) or cache (0..2) index, or -1 when out of reach.
int trainer(int x, int y);
int cache(int x, int y);
// Goals 0..8 are trainers, 9..11 caches, and 12 the first patch of grass.
// Invalid goals have coordinates -1. nextStep uses the facing codes below,
// or -1 for an invalid position/goal or an interaction already in reach.
int siteX(int goal);
int siteY(int goal);
int nextStep(int x, int y, int goal);

// Draw the area between the two HUD strips. Facing = down, left, right, up.
// Set sinceMove >= 110 on initial entry, turning in place and loading saves.
// victories counts cleared trainers in order, opened is a bit per cache.
void draw(CardGFX::Canvas& c, int x, int y, uint8_t facing,
          uint32_t now, uint32_t sinceMove, uint8_t victories=0,
          uint8_t opened=0, int goal=-1);
}
