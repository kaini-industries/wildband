// The M5Cardputer library reports printable keys and HID control codes in
// different lists. Exercise the CardGFX poller against both in the same frame.
#include <M5Cardputer.h>
#include <cardgfx_input.h>
#include <cassert>
#include <cstdio>

MockCardputer M5Cardputer;
uint32_t auditNow = 1;

int main() {
    using namespace CardGFX;
    InputManager input;
    assert(input.init());
    auto& keys = M5Cardputer.Keyboard.state;
    auto poll = [&](uint8_t expected, uint32_t elapsed = 33) {
        auditNow += elapsed;
        input.poll();
        uint8_t down = Key::NONE;
        while (input.hasEvents()) {
            auto event = input.nextEvent();
            if (event.isDown()) {
                assert(down == Key::NONE);
                down = event.key;
            }
        }
        assert(down == expected);
    };
    keys.word = {'2'};
    keys.hid_keys = {0x1f};
    poll('2');
    keys.word = {'3'};
    keys.hid_keys = {0x20};
    poll('3'); // equal number of held keys, different identities
    keys.word.clear();
    keys.hid_keys = {0x28};
    poll(Key::ENTER);
    poll(Key::NONE, 1000); // held confirm cannot advance a second menu
    keys.hid_keys = {0x2a};
    poll(Key::BACKSPACE);
    keys.hid_keys.clear();
    keys.fn = true;
    keys.word = {';'};
    poll(Key::UP);
    keys.word = {','};
    poll(Key::LEFT);
    keys.word = {'.'};
    poll(Key::DOWN);
    keys.word = {'/'};
    poll(Key::RIGHT);
    keys = {};
    M5Cardputer.BtnA.pressed = true;
    poll(Key::ESCAPE);
    poll(Key::NONE, 1000);
    M5Cardputer.BtnA.pressed = false;
    poll(Key::NONE);
    std::puts("CardGFX input passed, including held Enter, rapid key changes and navigation.");
}
