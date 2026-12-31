#pragma once
#include <cstdint>
namespace CardGFX { class Canvas; }
namespace wb {
// Top left origin. right=true faces right, pose=0 idle/1 alternate/2 attack/3 hurt.
// size is 24 or 48. No background fill.
void creature(CardGFX::Canvas& canvas, uint8_t id, int x, int y, bool right, uint8_t pose, int size=48);
}
