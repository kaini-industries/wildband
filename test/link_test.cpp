// Two real Link instances. Only radio delivery and the clock are simulated.
#include "link.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <deque>
#include <random>
#include <vector>

using namespace wb;
namespace {
constexpr int Beacon = 1, Pulse = 3, Commit = 4, Reveal = 5, Check = 6, Ack = 7, Bye = 8;
using Frame = std::vector<uint8_t>;
struct Delivery { uint32_t due; Frame bytes; };
struct Channel {
    uint32_t ms = 0;
    std::mt19937 rng{10};
    std::deque<Delivery> queue[2];
    bool noisy = false, outage = false, loseReveal = false;
    int loseEndFrom = -1, mute = -1;
    bool suppressFinishPulse = false, suppressCheckAcks = false, suppressCommits = false;
    bool suppressReady = false;
    bool corrupt = false, wrongRules = false;
    unsigned losses = 0, copies = 0, busy = 0;
    unsigned count[2][9] = {};
    Frame previous;
};
struct FakeRadio : Radio {
    Channel& air;
    int side;
    FakeRadio(Channel& channel, int id) : air(channel), side(id) {}

    bool addPeer(const uint8_t* mac) override { return mac[5] == 1 - side; }
    bool broadcast(const uint8_t* data, uint8_t len) override {
        assert(!side && data[3] == Beacon);
        return send(data, len);
    }
    bool send(const uint8_t* data, uint8_t len) override {
        assert(len <= 64 && len >= 12 && data[9] == side);
        const int kind = data[3];
        assert(kind >= Beacon && kind <= 8);
        if (air.noisy && air.rng() % 13 == 0) {
            ++air.busy;
            return false;
        }
        ++air.count[side][kind];
        if (side == air.mute || (air.suppressCommits && kind == Commit) ||
            (air.suppressReady && kind == Pulse && data[14] >= 2) ||
            (air.suppressFinishPulse && kind == Pulse && data[8] == 11))
            return true;
        if (kind == Ack && data[12] == Check) {
            if (air.suppressCheckAcks) return true;
            if (data[8] == 10 && air.loseEndFrom == side) {
                air.loseEndFrom = -1;
                return true;
            }
        }
        if (kind == Ack && data[12] == Reveal && air.loseReveal) {
            air.loseReveal = false;
            return true;
        }
        if (air.outage || (air.noisy && air.rng() % 5 == 0)) {
            ++air.losses;
            return true;
        }
        Frame bytes(data, data + len);
        if (air.wrongRules) bytes[10]++;
        if (kind == Commit && !side) air.previous = bytes;
        if (air.corrupt && kind == Reveal) {
            bytes[12] ^= 1;
            air.corrupt = false;
        }
        auto& target = air.queue[1 - side];
        const uint32_t delay = air.noisy ? 1 + air.rng() % 80 : 1;
        target.push_back({air.ms + delay, bytes});
        if (air.noisy && air.rng() % 7 == 0) {
            target.push_back({uint32_t(air.ms + 1 + air.rng() % 350), bytes});
            ++air.copies;
        }
        return true;
    }

    uint8_t receive(uint8_t* data, uint8_t maxLen, uint8_t* mac) override {
        auto& entries = air.queue[side];
        for (auto it = entries.begin(); it != entries.end(); ++it) {
            if (int32_t(air.ms - it->due) < 0) continue;
            const size_t n = it->bytes.size();
            assert(n <= maxLen);
            std::fill(mac, mac + 6, 2);
            mac[5] = 1 - side;
            std::memcpy(data, it->bytes.data(), n);
            entries.erase(it);
            return uint8_t(n);
        }
        return 0;
    }
};
struct Match {
    Channel air;
    FakeRadio a{air, 0}, b{air, 1};
    Link host{a}, guest{b};
    void tick(uint32_t elapsed = 17) {
        air.ms += elapsed;
        host.tick(air.ms);
        guest.tick(air.ms);
    }
    void run(int n) { while (n-- > 0) tick(); }
    template<class Test> void until(Test finished) {
        for (int i = 0; !finished() && i < 1800; ++i) tick();
        if (!finished()) {
            std::fprintf(stderr, "stalled host %u %s guest %u %s\n",
                         unsigned(host.phase()), host.error(), unsigned(guest.phase()), guest.error());
            assert(false);
        }
    }
    void begin() {
        host.begin(true, {0, 2}, air.ms);
        guest.begin(false, {1, 5}, air.ms);
    }
    void connect(bool hostFirst = true) {
        begin();
        until([&] { return host.phase() == Phase::Confirm && guest.phase() == Phase::Confirm; });
        assert(!std::strcmp(host.code(), guest.code()) && std::strlen(guest.code()) == 6);
        Link& first = hostFirst ? host : guest;
        Link& second = hostFirst ? guest : host;
        first.confirm();
        run(70);
        assert(first.phase() == Phase::Waiting && second.phase() == Phase::Confirm);
        assert(!first.pick(Action::Strike));
        second.confirm();
        until([&] { return host.choosing() && guest.choosing() &&
                           !host.starting() && !guest.starting(); });
        assert(host.side() == 0 && guest.side() == 1);
        assert(stateHash(host.state()) == stateHash(guest.state()));
        assert(host.state().team[0].id[0] == 0 && guest.state().team[1].id[1] == 5);
    }
    void play(Action x, Action y) {
        State expected = host.state();
        const int turn = expected.turn;
        assert(resolve(expected, x, y));
        assert(host.pick(x) && guest.pick(y));
        assert(!host.pick(x) && !guest.pick(y));
        until([&] { return host.state().turn > turn && guest.state().turn > turn; });
        for (Link* link : {&host, &guest}) {
            assert(!link->locked() && stateHash(link->state()) == stateHash(expected));
            assert(link->last(0) == x && link->last(1) == y);
        }
    }
};

void fullMatch() {
    Match m;
    m.air.ms = UINT32_MAX - 780; // Pair across millis() rollover.
    m.connect(false);
    m.run(4000); // Long thinking time must keep the link alive.
    assert(!m.host.interrupted() && !m.guest.interrupted());
    assert(!m.guest.pick(Action::Burst));
    assert(m.host.pick(Action::Strike));
    m.run(4000); // No progress deadline while only one player has locked.
    assert(!m.host.interrupted() && !m.guest.interrupted());
    assert(m.air.count[0][Commit] && !m.air.count[0][Reveal] && !m.air.count[1][Reveal]);
    m.air.loseReveal = true;
    m.air.corrupt = true;
    assert(m.guest.pick(Action::Strike));
    m.until([&] { return m.host.state().turn == 2 && m.guest.state().turn == 2; });
    assert(!m.air.loseReveal && !m.air.corrupt);
    assert(m.guest.state().team[1].hp[0] == 16);
    m.air.loseEndFrom = 0;
    m.air.suppressFinishPulse = true; // Force recovery by duplicate Check.
    for (int t = 2; t <= 10; ++t) m.play(Action::Strike, Action::Strike);
    assert(m.host.phase() == Phase::Finished && m.guest.phase() == Phase::Finished);
    assert(m.host.state().result == Result::Draw && m.air.loseEndFrom == -1);
    assert(m.air.count[1][Check] >= 11);
    assert(!m.host.pick(Action::Strike));
    assert(!m.host.resultConfirmed() && !m.guest.resultConfirmed());
    m.air.suppressFinishPulse = false;
    m.until([&] { return m.host.resultConfirmed() && m.guest.resultConfirmed(); });
    const auto old = m.air.previous;
    m.host.leave();
    m.guest.leave();
    m.connect();
    m.air.queue[1].push_back({m.air.ms, old});
    m.air.queue[1].push_back({m.air.ms, Frame(old.begin(), old.end() - 1)});
    m.play(Action::Relay, Action::Guard);
}

void finishRecovery() {
    for (int side : {0, 1}) {
        Match m;
        m.connect();
        for (int t = 1; t < 10; ++t) m.play(Action::Strike, Action::Strike);
        m.air.loseEndFrom = side;
        assert(m.host.pick(Action::Strike) && m.guest.pick(Action::Strike));
        m.until([&] { return m.air.loseEndFrom == -1; });
        // The outstanding receipt cannot be requested again. Only the
        // matching final-state heartbeat can finish the lagging console.
        m.air.mute = 1 - side;
        m.run(120);
        assert(m.host.phase() == Phase::Finished && m.guest.phase() == Phase::Finished);
        assert(m.host.state().result == Result::Draw);
        assert(stateHash(m.host.state()) == stateHash(m.guest.state()));
        Link& sender = side ? m.guest : m.host;
        Link& receiver = side ? m.host : m.guest;
        assert(!sender.resultConfirmed() && receiver.resultConfirmed());
        m.run(1200);
        assert(sender.phase() == Phase::Failed && !std::strcmp(sender.error(),"Result unconfirmed"));
        assert(receiver.resultConfirmed()); // Both did reach the terminal turn.
    }

    for (bool dropCommits : {false, true}) for (bool restore : {false, true}) {
        Match m;
        m.connect();
        // Same-turn pulses still arrive even if all Commits or all
        // Check receipts go missing. Neither confirms delivery.
        m.air.suppressCommits = dropCommits;
        m.air.suppressCheckAcks = !dropCommits;
        assert(m.host.pick(Action::Strike) && m.guest.pick(Action::Strike));
        m.run(300);
        assert(m.host.interrupted() && m.guest.interrupted());
        assert(m.host.state().turn == 1 && m.guest.state().turn == 1);
        if (restore) {
            m.air.suppressCommits = m.air.suppressCheckAcks = false;
            m.run(60);
            assert(m.host.state().turn == 2 && m.guest.state().turn == 2);
            assert(!m.host.interrupted() && !m.guest.interrupted());
        } else {
            m.run(950);
            assert(m.host.phase() == Phase::Failed && m.guest.phase() == Phase::Failed);
            assert(m.host.state().result == Result::Playing && m.guest.state().result == Result::Playing);
        }
    }
}

void slowFrames() {
    for (int interval : {33, 499, 500, 700, 1000}) {
        Match m;
        m.connect();
        assert(m.host.pick(Action::Strike) && m.guest.pick(Action::Strike));
        for (int elapsed = 0; elapsed < 60000; elapsed += interval) {
            m.tick(interval);
            assert(!m.host.interrupted() && !m.guest.interrupted());
        }
        assert(m.host.state().turn == 2 && m.guest.state().turn == 2);
        assert(!m.host.locked() && !m.guest.locked());
        m.play(Action::Guard, Action::Strike); // Resume at normal speed.
    }
}

void interruptions() {
    Match m;
    m.connect();
    m.air.outage = true;
    m.run(300);
    assert(m.host.interrupted() && m.guest.interrupted());
    assert(!m.host.pick(Action::Guard));
    m.air.outage = false;
    m.run(60);
    m.play(Action::Strike, Action::Guard);
    m.air.outage = true;
    m.run(1280);
    assert(m.host.phase() == Phase::Failed && m.guest.phase() == Phase::Failed);

    Match cancel;
    cancel.connect();
    cancel.host.leave();
    cancel.run(10);
    assert(cancel.host.phase() == Phase::Idle && cancel.guest.phase() == Phase::Failed);
    assert(!std::strcmp(cancel.guest.error(), "Rival left"));

    Match desync;
    desync.connect();
    // Simulate a divergent local engine without modifying packets.
    const_cast<State&>(desync.guest.state()).team[0].hp[0]--;
    desync.run(45);
    assert(desync.host.phase() == Phase::Failed || desync.guest.phase() == Phase::Failed);

    Match wrong;
    wrong.air.wrongRules = true;
    wrong.begin();
    wrong.run(100);
    assert(wrong.host.phase() == Phase::Hosting && wrong.guest.phase() == Phase::Searching);
    wrong.run(3600);
    assert(wrong.host.phase() == Phase::Failed && wrong.guest.phase() == Phase::Failed);
    wrong.host.begin(true, {0, 0}, wrong.air.ms);
    assert(wrong.host.phase() == Phase::Failed);

    Match delayed;
    delayed.begin();
    delayed.tick();
    const Frame hello = delayed.air.queue[1].front().bytes;
    delayed.air.mute = 0;
    delayed.run(120); // The host selected us before replies stopped arriving.
    assert(delayed.host.phase() == Phase::Confirm && delayed.guest.phase() == Phase::Searching);
    // A late duplicate announcement must preserve the existing Join.
    delayed.air.queue[1].push_back({delayed.air.ms, hello});
    delayed.air.mute = -1;
    delayed.run(60);
    assert(delayed.guest.phase() == Phase::Confirm);
    assert(!std::strcmp(delayed.host.code(), delayed.guest.code()));
}

void readyTimeout() {
    for (bool recover : {false, true}) {
        Match m;
        m.begin();
        m.until([&] { return m.host.phase() == Phase::Confirm && m.guest.phase() == Phase::Confirm; });
        m.host.confirm();
        m.run(20);
        m.air.suppressReady = true; // The host continues sending confirmations.
        m.guest.confirm();
        assert(m.guest.preparing());
        m.run(235); // 3995 ms
        assert(!m.guest.interrupted());
        m.tick(5);
        assert(m.guest.interrupted() && !m.guest.pick(Action::Strike));
        if (recover) {
            m.air.suppressReady = false;
            m.until([&] { return m.host.choosing() && m.guest.choosing() &&
                                 !m.host.starting() && !m.guest.starting(); });
            assert(!m.guest.interrupted());
            m.play(Action::Strike, Action::Strike);
        } else {
            m.run(941); // 19997 ms since both confirmations
            assert(m.guest.preparing());
            m.tick(3);
            assert(m.guest.phase() == Phase::Failed && !std::strcmp(m.guest.error(), "Link lost"));
            assert(m.air.count[1][Bye] == 1);
            m.run(40);
            assert(m.host.phase() == Phase::Failed);
        }
    }
}

void lostClosingFrame() {
    // A best-effort Bye can itself go missing. The other timeout must
    // still work, and shutdown shouldn't send another frame after failure.
    Match m;
    m.connect();
    m.air.mute = 0;
    m.until([&] { return m.guest.phase() == Phase::Failed; });
    assert(m.air.count[1][Bye] == 1 && !std::strcmp(m.guest.error(), "Link lost"));
    m.air.queue[0].clear();
    m.guest.leave();
    assert(m.air.count[1][Bye] == 1);
    m.until([&] { return m.host.interrupted(); });
    assert(!m.host.pick(Action::Strike));
    m.until([&] { return m.host.phase() == Phase::Failed; });
    assert(!std::strcmp(m.host.error(), "Link lost"));
}

void noisyMatches() {
    unsigned losses = 0, copies = 0, busy = 0, turns = 0;
    for (int game = 0; game < 40; ++game) {
        Match m;
        m.air.rng.seed(game + 1);
        m.air.noisy = true;
        m.connect(game % 2 == 1);
        while (m.host.phase() != Phase::Finished) {
            const auto& s = m.host.state();
            m.play(choose(s, 0, Skill::Ranger, m.air.rng()), choose(s, 1, Skill::Ace, m.air.rng()));
            ++turns;
        }
        assert(m.guest.phase() == Phase::Finished);
        m.until([&] { return m.host.resultConfirmed() && m.guest.resultConfirmed(); });
        losses += m.air.losses;
        copies += m.air.copies;
        busy += m.air.busy;
    }
    assert(losses && copies && busy);
    std::printf("Link passed: 40 noisy matches, %u turns, %u dropped, %u duplicates, %u busy sends.\n",
                turns, losses, copies, busy);
}
} // namespace

int main() {
    fullMatch();
    finishRecovery();
    slowFrames();
    interruptions();
    readyTimeout();
    lostClosingFrame();
    noisyMatches();
}

