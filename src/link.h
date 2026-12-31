#pragma once
#include "battle.h"
#include "net_crypto.h"

namespace wb {

// The owner opens/closes the radio. All methods run on the game thread.
// A false send means the radio couldn't enqueue this frame, so retry later.
struct Radio {
    virtual ~Radio() = default;
    virtual bool addPeer(const uint8_t mac[6]) = 0;
    // Synchronous transports without peer filtering need neither hook.
    virtual bool resumeDiscovery() { return true; }
    virtual bool waitForSend() { return true; } // False if the callback timed out.
    virtual bool broadcast(const uint8_t* data, uint8_t len) = 0;
    virtual bool send(const uint8_t* data, uint8_t len) = 0;
    virtual uint8_t receive(uint8_t* data, uint8_t maxLen, uint8_t* mac) = 0;
};

enum class Phase : uint8_t { Idle, Hosting, Searching, Confirm, Waiting, Playing, Finished, Failed };

class Link {
public:
    explicit Link(Radio& radio) : radio_(&radio) {}
    void begin(bool hosting, Pair local, uint32_t now);
    void tick(uint32_t now); // Also call on the result screen to recover a lost last ACK.
    void confirm();
    bool pick(Action action);
    void leave();

    Phase phase() const { return phase_; }
    const char* code() const { return code_; }
    const char* error() const { return error_; }
    uint8_t side() const { return side_; }
    const State& state() const { return state_; }
    Action last(uint8_t side) const { return last_[side & 1]; }
    bool locked() const { return locked_; }
    bool sendingChoice() const { return locked_ && step_ == Commit && !acked_; }
    bool preparing() const { return phase_ == Phase::Waiting && peerStatus_ >= Confirmed; }
    bool choosing() const { return phase_ == Phase::Playing && peerStatus_ >= InBattle; }
    bool starting() const { return phase_ == Phase::Playing && peerStatus_ < Choosing; }
    // Finished verifies our own result. Confirmation also needs evidence that
    // the rival advanced to the same final state.
    bool resultConfirmed() const { return phase_ == Phase::Finished && peerFinished_; }
    bool interrupted() const;

private:
    enum Kind : uint8_t { Hello = 1, Join, Pulse, Commit, Reveal, Check, Ack, Bye };
    enum Status : uint8_t { Comparing, Confirmed, Prepared, ReadyAck, InBattle, Choosing };
    Radio* radio_;
    Phase phase_ = Phase::Idle;
    const char* error_ = "";
    Pair local_, remote_;
    uint8_t side_ = 0;
    uint32_t now_ = 0, began_ = 0, contact_ = 0, progress_ = 0, beacon_ = 0, retry_ = 0;
    uint32_t session_ = 0;
    uint8_t mac_[6] = {};
    NetCrypto::KeyPair keys_{};
    uint8_t key_[32] = {};
    char code_[7] = {};
    bool paired_ = false, seen_ = false, peerFinished_ = false;
    Status peerStatus_ = Comparing;

    State state_, candidate_;
    Action moves_[2]{}, last_[2]{};
    Kind step_ = Commit;
    bool locked_ = false, accepted_ = false, acked_ = false;
    uint8_t salt_[16] = {}, commitment_[32] = {}, otherCommitment_[32] = {};
    uint8_t lastFrame_[64] = {}, lastLength_ = 0;
    bool oweAck_ = false, sentAck_ = false, sentMove_ = false;

    void sendClosingFrame();
    void fail(const char* message);
    bool stalled(uint32_t limit) const;
    bool send(Kind kind, uint8_t turn, const uint8_t* body, uint8_t length);
    bool sendPulse();
    void receive(const uint8_t* data, uint8_t len, const uint8_t* mac);
    void handshake(const uint8_t* data, const uint8_t* mac);
    void selectPeer(const uint8_t* mac);
    void startIfReady();
    void advance();
    void transmit();
    void commit(uint8_t side, Action move, const uint8_t salt[16], uint8_t out[32]) const;
};
} // namespace wb
