#include <Arduino.h>
#include <cardgfx.h>
#include "esp_now_transport.h"
#include "game.h"
#include "version.h"

namespace {
class Board final : public wb::Device {
    EspNowTransport& air = EspNowTransport::instance();
public:
    bool open() override {
        if (!air.init()) {
            Serial.printf("ESP-NOW init failed: %s (%ld)\n", air.lastErrorName(), long(air.lastEspError()));
            return false;
        }
        return true;
    }
    bool waitForSend() override {
        const uint32_t started = millis();
        while (air.sending() && millis() - started < 50) delay(1);
        return !air.sending();
    }
    void close() override {
        waitForSend(); // Drain the final receipt or leave before shutdown.
        Serial.printf("Radio closed, receive drops %lu, delivery failures %lu\n",
                      (unsigned long)air.receiveDrops(), (unsigned long)air.sendDeliveryFailures());
        air.shutdown();
    }
    bool addPeer(const uint8_t* mac) override { return air.addPeer(mac); }
    bool resumeDiscovery() override {
        return waitForSend() && air.removePeer();
    }
    bool broadcast(const uint8_t* data, uint8_t n) override {
        return !air.sending() && air.broadcast(data, n);
    }
    bool send(const uint8_t* data, uint8_t n) override {
        return !air.sending() && air.send(data, n);
    }
    uint8_t receive(uint8_t* data, uint8_t n, uint8_t* mac) override { return air.receive(data, n, mac); }
};

class Wildband final : public CardGFX::Scene {
    Board board;
    wb::Game game;
public:
    Wildband() : Scene("Wildband"), game(board, esp_random()) {}
    void onTick(uint32_t) override { game.tick(millis()); }
    bool onInput(const CardGFX::InputEvent& e) override {
        if (e.isDown()) game.key(e.key);
        else if (e.isRepeat()) game.repeat(e.key);
        return true;
    }
    void onDrawOverlay(CardGFX::Canvas& c, const CardGFX::Theme&) override { game.draw(c); }
};
}

void setup() {
    if (!CardGFX::init(1, 150)) {
        Serial.println("Wildband display initialization failed");
        while (true) delay(1000);
    }
    static Wildband scene;
    CardGFX::scenes().push(&scene);
    Serial.println("Wildband " WILDBAND_VERSION " ready");
}
void loop() { CardGFX::tick(); }
