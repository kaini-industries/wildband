// Exercise the same keydown and repeat path as the handheld scene.
#include "game.h"
#include "world.h"
#include <M5Cardputer.h>
#include <cardgfx_input.h>
#include <cassert>
#include <cstdio>

MockCardputer M5Cardputer;
uint32_t auditNow = 0;

namespace CardGFX::HAL {
void pushRegion(int16_t, int16_t, uint16_t, uint16_t, const uint16_t*) {}
}

namespace {
using namespace wb;
struct Board : Device {
    bool open() override { assert(false); return false; }
    void close() override { assert(false); }
    bool addPeer(const uint8_t*) override { return false; }
    bool broadcast(const uint8_t*, uint8_t) override { return false; }
    bool send(const uint8_t*, uint8_t) override { return false; }
    uint8_t receive(uint8_t*, uint8_t, uint8_t*) override { return 0; }
};

void hold(int direction, char key, bool fn=false) {
    save_test::storage = {};
    Board board;
    Game game(board,1);
    for (int i=0; i<2; ++i) {
        game.tick(auditNow+=20);
        game.key('\n');
    }
    assert(game.page()==Page::World);
    const auto& j = game.journey();
    CardGFX::InputManager input;
    assert(input.init());
    auto& keys = M5Cardputer.Keyboard.state;
    keys.word = {key};
    keys.fn = fn;
    int presses=0, repeats=0;
    for (int ms=0; ms<=1600; ms+=20) {
        game.tick(auditNow+=20);
        input.poll();
        while (input.hasEvents()) {
            auto event = input.nextEvent();
            if (event.isDown()) { ++presses; game.key(event.key); }
            if (event.isRepeat()) { ++repeats; game.repeat(event.key); }
        }
        assert(j.facing==direction);
        if (ms<400) assert(j.steps==1);
        if (ms==1200) {
            constexpr int steps[]={7,7,2,5};
            constexpr int dx[]={0,-1,1,0}, dy[]={1,0,0,-1};
            assert(j.steps==steps[direction]);
            assert(j.x==world::SpawnX+dx[direction]*steps[direction]);
            assert(j.y==world::SpawnY+dy[direction]*steps[direction]);
        }
    }
    assert(presses==1 && repeats>7);
    if (direction>=2) {
        // The first patch halts walking. Repeats cannot select or play a move.
        assert(game.page()==Page::Wild && game.wild().turn==1 && !game.selected());
        assert(j.steps==(direction==2 ? 2 : 5));
    } else {
        assert(game.page()==Page::World);
        if (direction==0) assert(j.steps==7 && !world::walkable(j.x,j.y+1));
        else assert(j.steps>7);
        game.tick(auditNow+=200);
        game.repeat('m');
        assert(game.page()==Page::World);
    }
}
} // namespace

int main() {
    for (int d=0; d<4; ++d) {
        hold(d,".,/;"[d]);
        hold(d,".,/;"[d],true);
        hold(d,"sadw"[d]);
        hold(d,"SADW"[d]);
    }
    hold(3,'e');
    hold(3,'E');
    std::puts("Held directions passed through CardGFX, including wall and encounter stops.");
}
