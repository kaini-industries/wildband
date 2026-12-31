// Exercise the same menu, input gates, battle controller and protocol as the
// firmware. Only the radio and frame clock are simulated. No display needed.
#include "game.h"
#include "world.h"
#include <cardgfx_input.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <vector>

namespace {
using namespace wb;
namespace K = CardGFX::Key;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "%s:%d failed: %s\n", __FILE__, __LINE__, #expr); \
    std::abort(); \
} } while (0)

struct Board final : Device {
    Board* peer = nullptr;
    const uint8_t mac[6];
    bool online = false, paired = false, unavailable = false, outage = false;
    bool dropRevealAck = false, deferCheckAck = false, deferPulse = false;
    bool pending = false, stuck = false, rejectOnce = false;
    int waits = 0, rejected = 0, discoveries = 0;
    uint8_t lastKind = 0, lastBody = 0;
    int opened = 0, closed = 0, deferred = 0;
    std::deque<std::vector<uint8_t>> inbox;
    bool nextFrame = false;
    size_t available = 0;

    explicit Board(uint8_t id) : mac{2, 0, 0, 0, 0, id} {}
    bool open() override {
        CHECK(!online);
        if (unavailable) return false;
        ++opened;
        online = true;
        return true;
    }
    void close() override {
        CHECK(online);
        waitForSend();
        ++closed;
        online = paired = pending = false;
        inbox.clear();
    }
    bool waitForSend() override {
        if (pending) ++waits;
        if (!stuck) pending = false;
        return !pending;
    }
    bool resumeDiscovery() override {
        CHECK(online && paired);
        ++discoveries;
        paired = false;
        return true;
    }
    bool addPeer(const uint8_t* address) override {
        CHECK(online && !std::memcmp(address, peer->mac, 6));
        paired = true;
        return true;
    }
    bool broadcast(const uint8_t* bytes, uint8_t n) override {
        CHECK(online && n <= 64 && n >= 12);
        if (peer->online && !outage) peer->inbox.emplace_back(bytes, bytes + n);
        return true;
    }
    bool send(const uint8_t* bytes, uint8_t n) override {
        CHECK(paired && n > 12);
        if (pending || rejectOnce) {
            rejectOnce = false;
            ++rejected;
            return false;
        }
        pending = true;
        lastKind = bytes[3];
        lastBody = bytes[12];
        constexpr uint8_t Pulse = 3, Ack = 7, Reveal = 5, Check = 6;
        if (deferPulse && lastKind == Pulse) return true;
        if (bytes[3] == Ack) {
            if (dropRevealAck && bytes[12] == Reveal) {
                dropRevealAck = false;
                return true;
            }
            if (deferCheckAck && bytes[12] == Check) {
                ++deferred;
                return true;
            }
        }
        return broadcast(bytes, n);
    }
    uint8_t receive(uint8_t* data, uint8_t capacity, uint8_t* address) override {
        CHECK(online);
        if (inbox.empty() || (nextFrame && !available)) return 0;
        if (nextFrame) --available;
        const size_t n = inbox.front().size();
        CHECK(n <= capacity);
        std::memcpy(data, inbox.front().data(), n);
        std::memcpy(address, peer->mac, 6);
        inbox.pop_front();
        return uint8_t(n);
    }
};

struct Rig {
    Board a{1}, b{2};
    Game host, guest{b, 456};
    uint32_t now = UINT32_MAX - 1500;

    explicit Rig(uint32_t seed = 123) : host(a,seed) {
        a.peer = &b;
        b.peer = &a;
    }
    void step(uint32_t elapsed = 33) {
        // A send stays pending through input on this frame. The callback
        // normally frees the slot before the next frame.
        if (!a.stuck) a.pending = false;
        if (!b.stuck) b.pending = false;
        // In next-frame mode neither console sees this tick's outgoing packets.
        a.available = a.inbox.size();
        b.available = b.inbox.size();
        now += elapsed;
        host.tick(now);
        guest.tick(now);
    }
    template<class Condition>
    void until(Condition done) {
        for (int i = 0; !done() && i < 900; ++i) step();
        if (!done()) {
            std::fprintf(stderr, "Stalled on pages %u/%u, turns %u/%u, phases %u/%u\n",
                         unsigned(host.page()), unsigned(guest.page()),
                         host.state().turn, guest.state().turn,
                         unsigned(host.link().phase()), unsigned(guest.link().phase()));
            std::abort();
        }
    }
    void press(Game& g, uint8_t key) {
        step();
        g.key(key);
    }
    void keys(Game& g, const char* keys) {
        while (*keys) press(g, uint8_t(*keys++));
    }
    void lobby() {
        keys(host, "3\n1\n3\n");
        keys(guest, "4\n2\n6\n");
        CHECK(host.page() == Page::Lobby && guest.page() == Page::Lobby);
    }
    void code() {
        until([&] { return host.link().phase() == Phase::Confirm &&
                           guest.link().phase() == Phase::Confirm; });
        CHECK(std::strlen(host.link().code()) == 6);
        CHECK(!std::strcmp(host.link().code(), guest.link().code()));
    }
    void same(const State& s) {
        for (Game* g : {&host, &guest}) {
            CHECK(stateHash(s) == stateHash(g->state()));
            CHECK(stateHash(s) == stateHash(g->link().state()));
        }
    }
    void confirm() {
        code();
        press(guest, 'L');
        for (int i = 0; i < 25; ++i) step();
        CHECK(guest.link().phase() == Phase::Waiting && host.link().phase() == Phase::Confirm);
        press(host, K::ENTER);
        until([&] { return host.page() == Page::Battle && guest.page() == Page::Battle &&
                           !host.link().starting() && !guest.link().starting(); });
        CHECK(host.link().side() == 0 && guest.link().side() == 1);
        same(startBattle({0, 2}, {1, 5}, host.state().start));
    }
};

// Read the actual 5x7 glyphs on a solid background, independent of color
// or horizontal alignment. This catches warnings hidden under overlays.
bool hasText(const CardGFX::Canvas& frame, int y, const char* text, int scale=1) {
    CardGFX::Canvas label;
    CHECK(label.create(frame.textWidth(text,scale),7*scale));
    label.fill(0);
    label.drawText(0,0,text,1,scale);
    for (int x = 1; x + label.width() <= frame.width(); ++x) {
        const auto background = frame.getPixel(x-1,y);
        bool match = true;
        for (int row = 0; row < label.height() && match; ++row)
            for (int col = 0; col < label.width(); ++col)
                if ((frame.getPixel(x+col,y+row) != background) != bool(label.getPixel(col,row))) {
                    match = false;
                    break;
                }
        if (match) return true;
    }
    return false;
}

void wildPrompts() {
    CardGFX::Canvas frame;
    CHECK(frame.create(240,135));
    for (bool bramble : {true,false}) {
        save_test::storage = {};
        Rig r(bramble ? 1 : 4);
        auto& g = r.host;
        r.keys(g,bramble ? "\n\ndd" : "\n1\ndssddddddddddds");
        r.step(300);
        const auto moves = [&](const char* line) {
            while (*line) {
                r.press(g,*line++);
                r.press(g,K::ENTER);
                CHECK(g.animating());
                r.step(1100);
            }
        };
        moves(bramble ? "44411" : "12112");
        CHECK(g.page() == Page::Wild && g.wild().turn == 6);
        CHECK(g.wild().playerHP == (bramble ? 5 : 8));
        g.draw(frame);
        CHECK(!hasText(frame,125,"sure catch next"));
        if (bramble) {
            CHECK(hasText(frame,125,"Guard blocks a lethal hit"));
            moves("2");
            g.draw(frame);
            CHECK(hasText(frame,125,"Strike for a sure catch next!"));
            moves("14");
            CHECK(g.wild().result == WildResult::Caught);
        } else {
            CHECK(!available(g.journey(),g.wild(),WildMove::Guard));
            CHECK(hasText(frame,125,"Catch 87%. Miss = KO. K Run"));
        }
    }
    for (int level : {9,10}) for (bool owned : {true,false}) {
        save_test::storage = {};
        Journey j;
        j.x = world::SpawnX + 2;
        j.y = world::SpawnY;
        j.lead = 3;
        j.level[3] = level;
        if (owned) j.level[1] = 1;
        CHECK(writeSave(0,j));
        Rig r;
        r.keys(r.host,"\n\n4");
        CHECK(r.host.page() == Page::Wild && r.host.selected() == 3);
        r.host.draw(frame);
        CHECK(hasText(frame,3,!owned ? "1-4 Choose" : level == 10 ? "Max level" : "Train for XP"));
        CHECK(hasText(frame,125,!owned ? "Try now." : level == 10 ? "switch leads" : "Strike for XP"));
        CHECK(bool(std::strstr(r.host.wild().log,"XP")) == (owned && level < 10));
    }
    save_test::storage = {};
}

void interruptedOverlays() {
    Rig r;
    r.lobby();
    r.confirm();
    r.press(r.host,'i');
    r.press(r.guest,'k');
    const State before = r.host.state();
    CardGFX::Canvas frame;
    CHECK(frame.create(240,135));
    const auto check = [&](bool interrupted) {
        for (Game* g : {&r.host,&r.guest}) {
            CHECK(g->page() == Page::Battle && g->covered());
            CHECK(g->link().interrupted() == interrupted && !g->link().locked());
            g->draw(frame);
            CHECK(hasText(frame,125,"Link interrupted") == interrupted);
        }
        r.same(before);
    };
    check(false);
    r.a.outage = r.b.outage = true;
    r.step(3400);
    check(false);
    r.step(700);
    check(true);
    r.a.outage = r.b.outage = false;
    r.until([&] { return !r.host.link().interrupted() && !r.guest.link().interrupted(); });
    check(false);
    r.a.outage = r.b.outage = true;
    r.step(5000);
    check(true);
    r.until([&] { return r.host.page() == Page::Error && r.guest.page() == Page::Error; });
    CHECK(!r.host.covered() && !r.guest.covered());
}

void knockoutLabels() {
    CardGFX::Canvas frame;
    CHECK(frame.create(240,135));
    for (bool relay : {false,true}) {
        Rig r;
        r.lobby();
        r.confirm();
        // Take four hits. Either stay in for the KO, or Relay out and
        // back so the incoming creature takes the knockout blow.
        const int last = relay ? 6 : 5;
        for (int turn = 1; turn <= last; ++turn) {
            if (relay && turn >= 5) r.press(r.host,'4');
            r.press(r.host,K::ENTER);
            r.press(r.guest,K::ENTER);
            r.until([&] { return r.host.animating(); });
            if (turn < last)
                r.until([&] { return !r.host.animating() && !r.guest.animating(); });
        }
        CHECK(!r.host.state().team[0].hp[0] && r.host.state().team[0].active == 1);
        r.step(800);
        r.host.draw(frame);
        CHECK(hasText(frame,68,"Mistfin") && hasText(frame,26,"-4"));
        r.step(400);
        r.host.draw(frame);
        CHECK(hasText(frame,68,"Kitecap") && !hasText(frame,26,"-4"));
    }
}

void solo(uint8_t skill) {
    Rig r;
    Game& g = r.host;
    r.press(g, 'h');
    CHECK(g.page() == Page::Guide);
    r.keys(g, "\n\n\n\n\n");
    CHECK(g.page() == Page::Home);
    r.keys(g, "2\n");
    g.key(K::ENTER); // queued confirm belongs to the preceding page
    CHECK(g.page() == Page::Rival);
    r.press(g, '1' + skill);
    r.keys(g, "\n4\n");
    r.press(g, K::BACKSPACE);
    CHECK(g.page() == Page::Team && g.selected() == 3);
    r.keys(g, "\n4\n"); // duplicate species
    CHECK(g.page() == Page::Team);
    r.keys(g, "5\n");
    const State start = g.state();
    CHECK(g.page() == Page::Battle && start.turn == 1);
    CHECK(start.team[0].id[0] == 3 && start.team[0].id[1] == 4);
    CHECK(valid({start.team[1].id[0], start.team[1].id[1]}));
    r.keys(g, "3\n"); // Burst without charge
    CHECK(!g.animating() && stateHash(g.state()) == stateHash(start));
    r.press(g, 'i');
    CHECK(g.covered());
    r.press(g, K::ENTER);
    CHECK(!g.covered() && !g.animating());
    r.press(g, K::ESCAPE);
    g.key('y');
    CHECK(g.covered());
    r.press(g, 'n');
    CHECK(!g.covered() && g.page() == Page::Battle);

    while (g.page() == Page::Battle) {
        const uint8_t turn = g.state().turn;
        CHECK(turn <= Limit);
        r.press(g, legal(g.state(), 0, Action::Burst) ? '3' : '1');
        CHECK(!g.animating() && g.state().turn == turn);
        r.press(g, K::ENTER);
        CHECK(g.animating() && g.state().turn == turn + 1);
        r.keys(g, "1\n");
        r.until([&] { return !g.animating(); });
        g.key(K::ENTER); // end-of-animation frame must not start another move
        CHECK(g.state().turn == turn + 1 && !g.animating());
    }
    CHECK(g.page() == Page::Result && g.state().result != Result::Playing);
    if (skill == 0) {
        r.press(g, 't');
        CHECK(g.page() == Page::Team && g.selected() == 3);
        r.keys(g, "kk");
    } else {
        r.press(g, K::ENTER);
        CHECK(g.page() == Page::Battle);
        CHECK(stateHash(g.state()) == stateHash(startBattle(
            {3, 4}, {start.team[1].id[0], start.team[1].id[1]}, g.state().start)));
        r.keys(g, "ky");
    }
    CHECK(g.page() == Page::Home && !r.a.opened && !r.b.opened);
}

void cancellationAndRetry() {
    Rig r;
    r.a.unavailable = true;
    r.keys(r.host, "3\n1\n3\n");
    CHECK(r.host.page() == Page::Error && !r.a.online);
    r.a.unavailable = false;
    r.press(r.host, K::ENTER);
    r.keys(r.guest, "4\n2\n6\n");
    r.code();
    r.press(r.guest, K::ENTER);
    r.press(r.host, 'k'); // decline a proposed pairing
    r.until([&] { return r.guest.page() == Page::Error; });
    CHECK(r.host.page() == Page::Home && !r.a.online && !r.b.online);
    r.press(r.guest, K::ENTER); // keep the guest's chosen team
    r.keys(r.host, "3\n1\n3\n");
    r.confirm();
    r.a.outage = r.b.outage = true;
    r.until([&] { return r.host.link().interrupted() && r.guest.link().interrupted(); });
    r.press(r.host, K::ENTER);
    CHECK(!r.host.link().locked());
    r.a.outage = r.b.outage = false;
    r.until([&] { return !r.host.link().interrupted() && !r.guest.link().interrupted(); });
    r.a.outage = r.b.outage = true;
    r.until([&] { return r.host.page() == Page::Error && r.guest.page() == Page::Error; });
    r.press(r.host, K::BACKSPACE);
    r.press(r.guest, K::BACKSPACE);
    CHECK(r.host.page() == Page::Home && r.guest.page() == Page::Home);
    CHECK(r.a.opened == r.a.closed && r.b.opened == r.b.closed);
}

void discovery() {
    Rig r;
    r.keys(r.guest, "4\n2\n6\n");
    r.keys(r.host, "3\n1\n3\n");
    r.press(r.host, 'k'); // Announce and leave before receiving any Join.
    CHECK(r.host.page() == Page::Home && r.guest.link().phase() == Phase::Searching);
    CHECK(r.b.paired);
    r.keys(r.host, "3\n1\n3\n");
    const auto rehosted = r.now;
    r.code();
    CHECK(r.b.discoveries == 1 && r.b.opened == 1 && r.now - rehosted < 3000);
    r.confirm();

    Rig late;
    late.a.deferPulse = true; // Host selected us but its reply is delayed.
    late.lobby();
    late.until([&] { return late.b.discoveries == 1; });
    CHECK(late.host.link().phase() == Phase::Confirm && !late.b.paired);
    late.a.deferPulse = false;
    late.confirm();
    CHECK(late.b.paired);
}

void lobbyExpiry() {
    for (bool earlyHost : {false, true}) for (bool latePress : {false, true}) {
        Rig r;
        Game& early = earlyHost ? r.host : r.guest;
        Game& late = earlyHost ? r.guest : r.host;
        r.keys(early, earlyHost ? "3\n1\n3\n" : "4\n2\n6\n");
        const uint32_t began = r.now;
        for (int i = 0; i < 1620; ++i) r.step(); // 53.46 seconds apart
        r.keys(late, earlyHost ? "4\n2\n6\n" : "3\n1\n3\n");
        r.code();
        r.press(early, K::ENTER);
        while (r.now - began < 59950) r.step();
        if (!latePress) {
            r.press(late, K::ENTER); // 59.994s, too late for both to prepare
            CHECK(late.link().phase() == Phase::Waiting);
        }
        for (int i = 0; i < 3; ++i) {
            r.step();
            CHECK(early.page() != Page::Battle && late.page() != Page::Battle);
        }
        CHECK(early.page() == Page::Error && late.page() == Page::Error);
        while (r.now - began < 61750) r.step();
        r.press(late, K::ENTER); // Now retries, never locks an orphaned move.
        CHECK(late.page() == Page::Lobby && !late.link().locked());
        r.press(early, K::ENTER);
        r.confirm();
    }
}

void nearDeadline() {
    // Reproduce the one- or two-frame Battle flash at 59.954 and 59.971 s.
    // Cross the millisecond counter wrap during the final exchange.
    for (bool delayed : {false, true})
    for (bool earlyHost : {false, true})
    for (bool earlyConfirmsFirst : {false, true})
    for (uint32_t press = 59835; press <= 59988; press += 17) {
        Rig r;
        r.a.nextFrame = r.b.nextFrame = delayed;
        r.now = UINT32_MAX - 59980 - 6 * 33;
        Game& early = earlyHost ? r.host : r.guest;
        Game& late = earlyHost ? r.guest : r.host;
        r.keys(early, earlyHost ? "3\n1\n3\n" : "4\n2\n6\n");
        const uint32_t began = r.now;
        r.step(53460 - 6 * 33);
        r.keys(late, earlyHost ? "4\n2\n6\n" : "3\n1\n3\n");
        r.code();
        r.press(earlyConfirmsFirst ? early : late, K::ENTER);
        while (r.now - began + 17 < press) r.step(17);
        r.step(press - (r.now - began));
        (earlyConfirmsFirst ? late : early).key(K::ENTER);
        CHECK(early.link().phase() == Phase::Waiting && late.link().phase() == Phase::Waiting);

        // The last confirmer sends on the next tick. Only a host sending
        // to a guest with immediate delivery gets there on that same tick.
        const uint32_t transit = delayed || earlyHost ? 34 : 17;
        const bool starts = !earlyConfirmsFirst || press + transit < 60000;
        while (r.now - began < 62000) {
            r.step(17);
            for (Game* g : {&early, &late}) {
                CHECK(g->page() == Page::Lobby || g->page() == (starts ? Page::Battle : Page::Error));
                CHECK(!g->link().locked());
            }
        }
        const Page expected = starts ? Page::Battle : Page::Error;
        CHECK(early.page() == expected && late.page() == expected);
        if (starts) r.same(startBattle({0, 2}, {1, 5}, r.host.state().start));
        else CHECK(!r.a.online && !r.b.online);
    }
}

void lateReadyPulse() {
    // Lose readiness in one direction, then restore delivery in the last
    // heartbeat interval. The sender expires before it can see the reply.
    for (uint32_t frame : {16u, 51u}) {
        Rig r;
        r.a.nextFrame = r.b.nextFrame = true;
        r.lobby();
        r.code();
        r.press(r.guest, K::ENTER);
        // A pulse already in flight keeps the guest alive one frame longer.
        r.step(frame);
        for (int i = 0; i < 20 && !r.a.pending; ++i) r.step(frame);
        CHECK(r.a.pending);
        r.host.key(K::ENTER);
        CHECK(r.host.link().preparing());
        const uint32_t confirmed = r.now;
        r.a.deferPulse = true;
        while (r.now - confirmed < 19500) r.step(frame);
        CHECK(r.host.link().interrupted() && r.guest.link().interrupted());
        r.a.deferPulse = false;
        while (r.now - confirmed < 21000) {
            r.step(frame);
            CHECK(r.host.page() != Page::Battle && r.guest.page() != Page::Battle);
        }
        CHECK(r.host.page() == Page::Error && r.guest.page() == Page::Error);
    }
}

void startupBlackouts() {
    CardGFX::Canvas frame;
    CHECK(frame.create(240,135));
    int paused = 0;
    for (bool delayed : {false,true}) for (int direction : {0,1,2})
    for (int cut = 1; cut <= 20; ++cut) {
        Rig r;
        r.a.nextFrame = r.b.nextFrame = delayed;
        r.lobby();
        r.code();
        r.press(r.guest,K::ENTER);
        for (int i = 0; i < 25; ++i) r.step();
        r.press(r.host,K::ENTER);
        for (int i = 0; i < cut; ++i) r.step();
        r.a.outage = direction != 1;
        r.b.outage = direction != 0;
        for (int i = 0; i < 25; ++i) r.step();
        // Seeing the peer enter play allows a selection. Locking also
        // requires knowing that their move grid has opened.
        for (Game* player : {&r.host,&r.guest}) {
            Game& rival = player == &r.host ? r.guest : r.host;
            if (player->page() != Page::Battle) continue;
            if (!player->link().starting()) {
                CHECK(rival.page() == Page::Battle);
                continue;
            }
            ++paused;
            player->draw(frame);
            CHECK(hasText(frame,125,"Lock waits for rival"));
            player->key('4');
            player->key(K::ENTER);
            CHECK(player->selected() == 3 && !player->link().locked());
        }
        r.a.outage = r.b.outage = false;
        r.until([&] { return r.host.page() == Page::Battle && r.guest.page() == Page::Battle &&
                             !r.host.link().starting() && !r.guest.link().starting(); });
        CHECK(!r.host.link().locked() && !r.guest.link().locked());
        r.press(r.host,K::ENTER);
        r.press(r.guest,K::ENTER);
        r.until([&] { return r.host.state().turn == 2 && r.guest.state().turn == 2; });
        r.same(r.host.state());
    }
    CHECK(paused > 0);
}

void reconnectInput() {
    Rig r;
    r.lobby();
    r.confirm();
    r.press(r.host, '4');
    r.a.outage = r.b.outage = true;
    r.until([&] { return r.host.link().interrupted(); });
    r.host.key('k'); // First interrupted frame.
    CHECK(!r.host.covered());
    r.press(r.host, K::ENTER);
    CHECK(!r.host.link().locked());
    r.a.outage = r.b.outage = false;
    r.until([&] { return !r.host.link().interrupted(); });
    r.host.key(K::ENTER); // Restored this tick, before the menu was drawn.
    CHECK(!r.host.link().locked() && r.host.selected() == uint8_t(Action::Relay));
    r.press(r.host, K::ENTER);
    CHECK(r.host.link().locked());
    r.press(r.guest, K::ENTER);
    r.until([&] { return r.guest.state().turn == 2; });
    CHECK(r.guest.link().last(0) == Action::Relay);
}

void oneWayTimeout() {
    CardGFX::Canvas frame;
    CHECK(frame.create(240,135));
    for (bool delayed : {false,true}) for (bool guestLost : {false,true})
    for (int locked : {-1,0,1}) {
        Rig r;
        r.a.nextFrame = r.b.nextFrame = delayed;
        r.lobby();
        r.confirm();
        if (locked >= 0) r.press(locked ? r.guest : r.host,K::ENTER);
        for (int i = 0; i < 30; ++i) r.step();
        CHECK(r.host.link().locked() == (locked == 0));
        CHECK(r.guest.link().locked() == (locked == 1));
        Game& lost = guestLost ? r.guest : r.host;
        Game& peer = guestLost ? r.host : r.guest;
        (guestLost ? r.a : r.b).outage = true;
        r.until([&] { return lost.link().interrupted(); });
        CHECK(!peer.link().interrupted());
        r.until([&] { return lost.page() == Page::Error; });
        lost.draw(frame);
        CHECK(hasText(frame,66,"Link lost"));
        // The surviving direction delivers our Bye by the next frame.
        r.step();
        CHECK(peer.page() == Page::Error && !r.a.online && !r.b.online);
        peer.draw(frame);
        CHECK(hasText(frame,66,"Rival left"));
        CHECK(!peer.link().locked() && !lost.link().locked());
        r.a.outage = r.b.outage = false;
        r.press(lost,K::ENTER);
        for (int i = 0; i < 40; ++i) r.step();
        r.press(peer,K::ENTER);
        CHECK(peer.page() == Page::Lobby && !peer.link().locked());
        r.confirm();
        r.press(r.host,K::ENTER);
        r.press(r.guest,K::ENTER);
        r.until([&] { return r.host.state().turn == 2 && r.guest.state().turn == 2; });
        r.same(r.host.state());
    }
}

void busyLeave() {
    for (bool stuck : {false, true}) {
        Rig r;
        r.lobby();
        r.confirm();
        r.press(r.host, 'k');
        r.until([&] { return r.a.pending; });
        CHECK(r.a.lastKind == 3); // Heartbeat on the confirmation frame.
        r.a.stuck = stuck;
        r.host.key(K::ENTER);
        CHECK(r.host.page() == Page::Home && !r.a.online);
        CHECK(r.a.waits == 2);
        if (stuck) {
            CHECK(r.a.rejected == 0 && r.a.lastKind == 3);
            r.until([&] { return r.guest.link().interrupted(); });
            r.until([&] { return r.guest.page() == Page::Error; });
        } else {
            CHECK(r.a.rejected == 0 && r.a.lastKind == 8); // Bye
            r.step();
            CHECK(r.guest.page() == Page::Error);
        }
    }
}

void promptRematch(bool hostFirst) {
    Rig r;
    r.lobby();
    r.confirm();
    Game& first = hostFirst ? r.host : r.guest;
    Game& second = hostFirst ? r.guest : r.host;
    Board& radio = hostFirst ? r.a : r.b;
    for (int turn = 1; turn <= 10; ++turn) {
        if (turn == 10) {
            radio.deferCheckAck = true;
            // Neither a Check receipt nor a finish pulse reaches the rival.
            radio.deferPulse = true;
        }
        r.press(r.host, K::ENTER);
        r.press(r.guest, K::ENTER);
        if (turn < 10) r.until([&] {
            return r.host.state().turn > turn && r.guest.state().turn > turn &&
                   !r.host.animating() && !r.guest.animating();
        });
    }
    r.until([&] { return first.page() == Page::Result; });
    CHECK(radio.deferred > 1 && second.link().locked() && second.state().turn == 10);
    CHECK(first.resultPending() && !first.link().resultConfirmed());
    r.keys(first,"\nt");
    CHECK(first.resultPending());
    radio.deferCheckAck = radio.deferPulse = false;
    r.until([&] { return first.link().resultConfirmed(); });
    first.key(K::ENTER); // The pending screen hadn't advertised a rematch.
    CHECK(first.page() == Page::Result && !first.resultPending());
    r.step();
    radio.pending = true; // Previous radio callback still outstanding.
    radio.rejectOnce = !hostFirst; // Also exercise a transient queue failure.
    first.key(K::ENTER);
    CHECK(first.page() == Page::Lobby && radio.waits == 2);
    CHECK(radio.rejected == (hostFirst ? 0 : 1));
    CHECK(radio.lastKind == 3); // Drain a last matching result pulse on close.
    r.until([&] { return second.page() == Page::Result; });
    CHECK(second.state().result == Result::Draw && second.link().resultConfirmed());
    r.press(second, K::ENTER);
    r.confirm();
}

void lastTurnBlackouts() {
    CardGFX::Canvas frame;
    CHECK(frame.create(240,135));
    for (int cut : {5,6}) for (bool recover : {false,true}) {
        Rig r;
        r.keys(r.host,"3\n4\n2\n");
        r.keys(r.guest,"4\n1\n3\n");
        r.code();
        r.press(r.guest,K::ENTER);
        r.press(r.host,K::ENTER);
        r.until([&] { return r.host.page() == Page::Battle && r.guest.page() == Page::Battle; });
        for (int turn = 1; turn <= 9; ++turn) {
            r.press(r.host,K::ENTER);
            r.press(r.guest,K::ENTER);
            if (turn < 9) r.until([&] {
                return r.host.state().turn > turn && r.guest.state().turn > turn &&
                       !r.host.animating() && !r.guest.animating();
            });
        }
        // At 165 ms only the host has a score. One frame later both have
        // a score but only the host has received the rival's confirmation.
        for (int i = 0; i < cut; ++i) r.step();
        r.a.outage = r.b.outage = true;
        for (int i = 0; i < 182; ++i) r.step();
        Game& pending = cut == 5 ? r.host : r.guest;
        CHECK(pending.resultPending() && pending.link().interrupted());
        CHECK(r.host.state().result == Result::HostWin && r.guest.link().locked() == (cut == 5));
        CHECK(r.host.link().resultConfirmed() == (cut == 6));
        pending.draw(frame);
        CHECK(hasText(frame,5,"CHECKING RESULT",2) && hasText(frame,96,"Link interrupted"));
        r.keys(pending,"\nt");
        CHECK(pending.resultPending());
        if (recover) {
            r.a.outage = r.b.outage = false;
            r.until([&] { return r.host.link().resultConfirmed() && r.guest.link().resultConfirmed()
                                 && r.guest.page() == Page::Result; });
            r.same(r.host.state());
        } else {
            r.until([&] { return !r.b.online && !pending.resultPending(); });
            CHECK(r.host.link().resultConfirmed() == (cut == 6));
            CHECK(!r.guest.link().resultConfirmed());
            r.a.outage = r.b.outage = false;
        }
        for (Game* g : {&r.host,&r.guest}) {
            g->draw(frame);
            if (!recover && cut == 5 && g == &r.guest) {
                CHECK(g->page() == Page::Error && hasText(frame,66,"Link lost"));
                CHECK(hasText(frame,105,"No final score. Replay this duel."));
                continue;
            }
            CHECK(g->page() == Page::Result && !g->resultPending());
            CHECK(hasText(frame,5,"FINAL SCORE",2));
            CHECK(hasText(frame,82,g == &r.host ? "Host 4 HP (you)" : "Host 4 HP"));
            CHECK(hasText(frame,82,g == &r.guest ? "Guest 0 HP (you)" : "Guest 0 HP"));
            CHECK(hasText(frame,95,"Turn 9   Knockout   Compare scores"));
            CHECK(hasText(frame,110,"Replay if scores differ or are missing"));
            CHECK(hasText(frame,125,"ENTER Pair again"));
        }
        r.press(r.host,K::ENTER);
        r.press(r.guest,K::ENTER);
        r.code();
    }
}

void wireless() {
    Rig r;
    r.lobby();
    r.confirm();
    State expected = r.host.state();
    r.a.dropRevealAck = true;
    while (expected.result == Result::Playing) {
        const bool first = expected.turn == 1;
        const Action a = first ? Action::Relay : Action::Strike;
        r.keys(r.host, first ? "4\n" : "1\n");
        CHECK(r.host.link().locked());
        r.keys(r.host, "2\n"); // cannot change a locked action
        CHECK(r.host.selected() == uint8_t(a) && r.host.link().locked());
        if (first) {
            r.press(r.host, 'i');
            CHECK(r.host.covered());
            for (int i = 0; i < 160; ++i) r.step(); // peer still deciding
            CHECK(!r.host.link().interrupted() && !r.guest.link().interrupted());
            r.same(expected);
        }
        CHECK(resolve(expected, a, Action::Strike));
        const bool final = expected.result != Result::Playing;
        r.a.deferCheckAck = final;
        r.keys(r.guest, "1\n");
        CHECK(r.guest.link().locked());
        if (final) {
            r.until([&] { return r.host.page() == Page::Result; });
            // Finish via the matching heartbeat while all final receipts
            // are still being dropped, including on a prompt rematch.
            CHECK(r.a.deferred > 0 && r.guest.link().phase() == Phase::Finished);
        }
        r.until([&] { return r.host.state().turn == expected.turn &&
                             r.guest.state().turn == expected.turn &&
                             !r.host.animating() && !r.guest.animating(); });
        r.same(expected);
        CHECK(!r.host.covered() && !r.a.dropRevealAck);
        CHECK(r.guest.link().last(0) == a && r.host.link().last(1) == Action::Strike);
    }
    CHECK(expected.result == Result::GuestWin);
    CHECK(r.host.page() == Page::Result && r.guest.page() == Page::Result);
    r.press(r.host, K::ENTER);
    r.a.deferCheckAck = false;
    r.press(r.guest, K::ENTER);
    r.confirm();
    CHECK(r.a.opened == 2 && r.b.opened == 2);
    r.keys(r.guest, "1\nky"); // quit while locked, before the rival picks
    r.until([&] { return r.host.page() == Page::Error; });
    CHECK(r.guest.page() == Page::Home && r.host.state().result == Result::Playing);
    CHECK(r.a.closed == 2 && r.b.closed == 2);
}
} // namespace

int main() {
    wildPrompts();
    interruptedOverlays();
    knockoutLabels();
    for (uint8_t skill = 0; skill < 3; ++skill) solo(skill);
    cancellationAndRetry();
    discovery();
    lobbyExpiry();
    nearDeadline();
    lateReadyPulse();
    startupBlackouts();
    reconnectInput();
    oneWayTimeout();
    busyLeave();
    promptRematch(true);
    promptRematch(false);
    lastTurnBlackouts();
    wireless();
    std::puts("Game passed: three CPU levels, menus, pairing, recovery, wireless result and rematch.");
}
