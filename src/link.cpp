#include "link.h"
#include <cstring>

namespace wb {
namespace {
// All integers are little-endian. A step occurs once per turn, so (turn, kind)
// serves as a sequence number, including for receipts. Bump Rules when changing
// any combat behavior, including the table of creature stats.
constexpr uint8_t Protocol = 2, Rules = 1;
constexpr uint8_t Header = 12, Tag = 16;
constexpr uint8_t KindOffset = 3, SessionOffset = 4, TurnOffset = 8, SideOffset = 9;
constexpr uint32_t Retry = 200, Heartbeat = 500, JoinWindow = 1500;
static_assert(Header + 32 + Tag <= 64, "Frame must fit Chess transport");

// Avoid repeated collisions if simultaneous senders both miss a receipt.
uint32_t retryDelay(uint8_t side) { return Retry + side * 37u; }

void put32(uint8_t* p, uint32_t n) {
    for (int i = 0; i < 4; ++i) p[i] = uint8_t(n >> (i * 8));
}
uint32_t get32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
           (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
void wipe(uint8_t* p, size_t n) {
    volatile uint8_t* out = p;
    while (n--) *out++ = 0;
}
} // namespace

void Link::begin(bool hosting, Pair local, uint32_t now) {
    *this = Link(*radio_);
    if (!valid(local)) return fail("Invalid team");
    local_ = local;
    side_ = hosting ? 0 : 1;
    phase_ = hosting ? Phase::Hosting : Phase::Searching;
    now_ = began_ = contact_ = now;
    beacon_ = now - Heartbeat;
    keys_ = NetCrypto::generateKeyPair();
    if (hosting) {
        uint8_t bytes[4];
        NetCrypto::randomBytes(bytes, sizeof(bytes));
        session_ = get32(bytes);
        if (!session_) session_ = 1;
    }
}

void Link::sendClosingFrame() {
    if (paired_ && phase_ != Phase::Failed) {
        // A heartbeat may still own the only send slot. Wait for it, then
        // allow one queue retry. The owner drains the last frame on close.
        for (int attempt = 0; attempt < 2 && radio_->waitForSend(); ++attempt) {
            // A final pulse can replace a lost Check receipt and also tells
            // a rival with a local result that we reached the same outcome.
            const bool sent = phase_ == Phase::Finished ? sendPulse()
                : send(Bye, state_.turn, nullptr, 0);
            if (sent) break;
        }
    }
}

void Link::leave() {
    sendClosingFrame();
    wipe(keys_.secret, sizeof(keys_.secret));
    wipe(key_, sizeof(key_));
    wipe(salt_, sizeof(salt_));
    *this = Link(*radio_);
}

void Link::fail(const char* message) {
    error_ = message;
    phase_ = Phase::Failed;
    locked_ = false;
    wipe(keys_.secret, sizeof(keys_.secret));
    wipe(key_, sizeof(key_));
    wipe(salt_, sizeof(salt_));
}

bool Link::stalled(uint32_t limit) const {
    // Once the rival acknowledges our Commit they may take as long as
    // they need to choose. Heartbeats alone never prove delivery.
    const bool thinking = step_ == Commit && acked_ && !accepted_;
    const bool pending = preparing() || starting() || phase_ == Phase::Finished ||
                         (locked_ && !thinking);
    return now_ - contact_ >= limit || (pending && now_ - progress_ >= limit);
}

bool Link::interrupted() const {
    return (phase_ == Phase::Playing || phase_ == Phase::Waiting ||
            (phase_ == Phase::Finished && !peerFinished_)) && stalled(4000);
}

void Link::confirm() {
    if (phase_ != Phase::Confirm) return;
    phase_ = Phase::Waiting;
    beacon_ = now_ - Heartbeat;
    startIfReady();
}

void Link::startIfReady() {
    if (!preparing()) return;
    progress_ = now_;
    state_ = startBattle(side_ ? remote_ : local_, side_ ? local_ : remote_,
                         Weather(session_ % 3));
    // A lone Prepared can arrive just as its sender gives up. Reply to it
    // immediately, but wait for proof the rival received our readiness.
    if (peerStatus_ >= ReadyAck) phase_ = Phase::Playing;
    beacon_ = now_ - Heartbeat;
}

void Link::commit(uint8_t side, Action move, const uint8_t salt[16], uint8_t out[32]) const {
    uint8_t data[31] = {'W', 'B', Protocol, Rules, state_.turn, side, uint8_t(move)};
    put32(data + 7, session_);
    put32(data + 11, stateHash(state_));
    std::memcpy(data + 15, salt, 16);
    NetCrypto::hash(data, sizeof(data), out);
}

bool Link::pick(Action action) {
    if (phase_ != Phase::Playing || starting() || locked_ || interrupted() ||
        !legal(state_, side_, action))
        return false;
    moves_[side_] = action;
    NetCrypto::randomBytes(salt_, sizeof(salt_));
    commit(side_, action, salt_, commitment_);
    locked_ = true;
    progress_ = now_;
    retry_ = now_ - retryDelay(side_);
    return true;
}

bool Link::send(Kind kind, uint8_t turn, const uint8_t* body, uint8_t length) {
    if (length > 32) return false;
    uint8_t frame[64] = {'W', 'B', Protocol, uint8_t(kind), 0, 0, 0, 0, turn,
                         side_, Rules, length};
    put32(frame + SessionOffset, session_);
    if (length) std::memcpy(frame + Header, body, length);
    uint8_t size = Header + length;
    if (kind != Hello && kind != Join) {
        NetCrypto::packetTag(key_, frame, size, frame + size);
        size += Tag;
    }
    return kind == Hello ? radio_->broadcast(frame, size) : radio_->send(frame, size);
}

bool Link::sendPulse() {
    const bool battle = phase_ == Phase::Playing || phase_ == Phase::Finished;
    const Status status = battle ? ReadyAck : preparing() ? Prepared :
                          phase_ == Phase::Waiting ? Confirmed : Comparing;
    uint8_t pulse[7] = {local_.lead, local_.reserve, status};
    if (status >= Prepared) put32(pulse + 3, stateHash(state_));
    // Use the existing pulse and turn fields. Prepared on turn zero means
    // ready, then turn one acknowledges the rival's preparation. ReadyAck
    // on zero means playing, then turn one means the move grid is open.
    const bool showTurn = battle ? peerStatus_ >= InBattle : preparing() && peerStatus_ >= Prepared;
    return send(Pulse, showTurn ? state_.turn : 0, pulse, sizeof(pulse));
}

void Link::handshake(const uint8_t* frame, const uint8_t* mac) {
    if (paired_ || frame[TurnOffset] != 0) return;
    const uint32_t session = get32(frame + SessionOffset);
    if (phase_ == Phase::Hosting) {
        if (frame[KindOffset] != Join || session != session_) return;
    } else if (phase_ != Phase::Searching || frame[KindOffset] != Hello || !session) {
        return;
    }

    if (phase_ == Phase::Searching && session_) {
        // A delayed duplicate Hello might arrive just before the answer
        // to our previous Join. Keep that exchange for the same session.
        if (session_ == session && !std::memcmp(mac_, mac, 6)) return selectPeer(mac);
        // For a new host or session the previous private key was wiped.
        keys_ = NetCrypto::generateKeyPair();
    }
    const uint8_t* peer = frame + Header;
    uint8_t shared[32];
    if (!NetCrypto::sharedSecret(keys_.secret, peer, shared)) return;
    NetCrypto::deriveMacKey(shared, key_);
    NetCrypto::deriveSas(shared, side_ ? peer : keys_.publicKey, side_ ? keys_.publicKey : peer,
                         Rules, session, code_);
    wipe(shared, sizeof(shared));
    wipe(keys_.secret, sizeof(keys_.secret));
    session_ = session;
    selectPeer(mac);
}

void Link::selectPeer(const uint8_t* mac) {
    if (!radio_->addPeer(mac)) return fail("Peer setup failed");
    std::memcpy(mac_, mac, sizeof(mac_));
    paired_ = true;
    contact_ = now_;
    beacon_ = now_ - Heartbeat;
    // A guest retries Join until an authenticated pulse proves the host picked it.
    if (side_ == 0) phase_ = Phase::Confirm;
}

void Link::receive(const uint8_t* f, uint8_t len, const uint8_t* mac) {
    if (len < Header || len > 64 || f[0] != 'W' || f[1] != 'B' ||
        f[2] != Protocol || f[SideOffset] != 1 - side_ || f[10] != Rules) return;
    const uint8_t kind = f[KindOffset], turn = f[TurnOffset];
    // Body sizes for Hello, Join, Pulse, Commit, Reveal, Check, Ack, Bye.
    constexpr uint8_t lengths[] = {0, 32, 32, 7, 32, 17, 4, 1, 0};
    if (kind < Hello || kind > Bye || f[11] != lengths[kind]) return;
    if (kind == Hello || kind == Join) {
        if (len == Header + 32) handshake(f, mac);
        return;
    }
    // A host may already have accepted our Join when we resume discovery.
    // Honor its delayed authenticated reply until another host is selected.
    const bool latePulse = phase_ == Phase::Searching && session_ && kind == Pulse;
    if ((!paired_ && !latePulse) ||
        std::memcmp(mac_, mac, 6) || session_ != get32(f + SessionOffset) ||
        len != Header + lengths[kind] + Tag) return;
    uint8_t tag[Tag];
    NetCrypto::packetTag(key_, f, len - Tag, tag);
    if (!NetCrypto::tagsEqual(tag, f + len - Tag)) return;
    const uint8_t* body = f + Header;

    if (kind == Bye) {
        if (phase_ != Phase::Finished) fail("Rival left");
        return;
    }
    if (kind == Pulse) {
        Pair team{body[0], body[1]};
        if (!valid(team) || body[2] > ReadyAck || (seen_ && (remote_.lead != team.lead ||
            remote_.reserve != team.reserve))) return fail("Team mismatch");
        remote_ = team;
        seen_ = true;
        contact_ = now_;
        if (phase_ == Phase::Searching) {
            if (!paired_ && !radio_->addPeer(mac)) return fail("Peer setup failed");
            paired_ = true;
            phase_ = Phase::Confirm;
            beacon_ = now_ - Heartbeat;
        }
        // Repeated confirmations are contact, but cannot extend the ready exchange.
        Status status = Status(body[2]);
        if (status == ReadyAck) status = turn ? Choosing : InBattle;
        else if (status == Prepared && turn) status = ReadyAck;
        if (status > peerStatus_) {
            peerStatus_ = status;
            if (phase_ == Phase::Playing) {
                progress_ = now_;
                beacon_ = now_ - Heartbeat;
            }
            startIfReady();
        }
        if ((preparing() || phase_ == Phase::Playing || phase_ == Phase::Finished) &&
            body[2] >= Prepared) {
            const uint32_t hash = get32(body + 3);
            const bool lobbyAck = !turn && state_.turn == 1;
            if ((turn == state_.turn || lobbyAck) && hash != stateHash(state_))
                return fail("Out of sync");
            if (phase_ == Phase::Finished && turn == state_.turn && status == Choosing)
                peerFinished_ = true;
            // A matching next turn proves they received our Check. Never
            // skip validating their Check, even on the last knockout.
            if (step_ == Check && accepted_ && turn == candidate_.turn) {
                if (hash != stateHash(candidate_)) return fail("Out of sync");
                acked_ = true;
                if (candidate_.result != Result::Playing) peerFinished_ = true;
            }
        }
        return;
    }
    // Keep the exact previous message, including after the last knockout.
    // Its sender may still need a receipt, even after we've advanced locally.
    if (len == lastLength_ && !std::memcmp(f, lastFrame_, len)) {
        oweAck_ = true;
        contact_ = now_;
        return;
    }
    if (phase_ != Phase::Playing || turn != state_.turn) return;
    if (kind == Ack) {
        if (locked_ && body[0] == step_) {
            acked_ = true;
            contact_ = now_;
        }
        return;
    }
    if (kind != step_) return; // Early packets are retried, never acknowledged.
    if (accepted_) return fail("Conflicting choice");

    if (step_ == Commit) {
        std::memcpy(otherCommitment_, body, 32);
        peerStatus_ = Choosing; // A first move can overtake the matching pulse.
    } else if (step_ == Reveal) {
        uint8_t check[32];
        const Action action = Action(body[0]);
        commit(1 - side_, action, body + 1, check);
        if (std::memcmp(check, otherCommitment_, 32) || !legal(state_, 1 - side_, action))
            return fail("Invalid reveal");
        moves_[1 - side_] = action;
    } else if (get32(body) != stateHash(candidate_)) {
        return fail("Out of sync");
    }
    std::memcpy(lastFrame_, f, len);
    lastLength_ = len;
    accepted_ = oweAck_ = true;
    contact_ = progress_ = now_;
}

void Link::advance() {
    if (!locked_ || !accepted_ || !acked_) return;
    accepted_ = acked_ = false;
    progress_ = now_;
    retry_ = now_ - retryDelay(side_);
    if (step_ == Commit) {
        step_ = Reveal;
    } else if (step_ == Reveal) {
        candidate_ = state_;
        if (!resolve(candidate_, moves_[0], moves_[1])) return fail("Illegal move");
        step_ = Check;
    } else {
        state_ = candidate_;
        last_[0] = moves_[0];
        last_[1] = moves_[1];
        step_ = Commit;
        locked_ = false;
        if (state_.result != Result::Playing) {
            phase_ = Phase::Finished;
            beacon_ = now_ - Heartbeat;
        }
    }
}

void Link::transmit() {
    if (!paired_) {
        if (phase_ == Phase::Hosting && now_ - beacon_ >= Heartbeat &&
            send(Hello, 0, keys_.publicKey, 32)) beacon_ = now_;
        return;
    }
    if (phase_ == Phase::Searching) {
        if (now_ - beacon_ >= Retry && send(Join, 0, keys_.publicKey, 32)) beacon_ = now_;
        return;
    }

    const bool playing = phase_ == Phase::Playing || phase_ == Phase::Finished || preparing();
    const bool pulseDue = now_ - beacon_ >= (playing ? Heartbeat : Retry);
    const bool moveDue = locked_ && !acked_ && now_ - retry_ >= retryDelay(side_);
    // One frame per tick. When several kinds stay due, give ACKs every
    // other slot and alternate moves with heartbeats in the remaining slots.
    if (oweAck_ && (!sentAck_ || (!pulseDue && !moveDue))) {
        if (send(Ack, lastFrame_[TurnOffset], lastFrame_ + KindOffset, 1)) {
            oweAck_ = false;
            sentAck_ = true;
        }
        return;
    }
    if (pulseDue && (!moveDue || sentMove_)) {
        if (sendPulse()) {
            beacon_ = now_;
            sentAck_ = sentMove_ = false;
        }
        return;
    }
    if (!moveDue) return;
    bool sent;
    if (step_ == Commit) {
        sent = send(Commit, state_.turn, commitment_, 32);
    } else if (step_ == Reveal) {
        uint8_t reveal[17] = {uint8_t(moves_[side_])};
        std::memcpy(reveal + 1, salt_, sizeof(salt_));
        sent = send(Reveal, state_.turn, reveal, sizeof(reveal));
    } else {
        uint8_t check[4];
        put32(check, stateHash(candidate_));
        sent = send(Check, state_.turn, check, sizeof(check));
    }
    if (sent) {
        retry_ = now_;
        sentAck_ = false;
        sentMove_ = true;
    }
}

void Link::tick(uint32_t now) {
    if (phase_ == Phase::Idle || phase_ == Phase::Failed) return;
    now_ = now;
    // After observing both confirmations, this board honors its readiness
    // past its own lobby deadline. The link timer bounds the final exchange.
    if (!preparing() && phase_ != Phase::Playing && phase_ != Phase::Finished &&
        now - began_ >= 60000) {
        sendClosingFrame(); // Lobby clocks can differ. Cancel before clearing the session.
        return fail("Lobby timed out");
    }
    if (paired_ && phase_ != Phase::Searching && !resultConfirmed() && stalled(20000)) {
        // Our outgoing direction may still work. End an unfinished duel
        // before clearing the session so the rival can retry immediately.
        if (preparing() || phase_ == Phase::Playing) sendClosingFrame();
        return fail(phase_ == Phase::Finished ? "Result unconfirmed" : "Link lost");
    }
    for (int i = 0; i < 8; ++i) {
        uint8_t mac[6], data[64];
        const uint8_t len = radio_->receive(data, sizeof(data), mac);
        if (!len) break;
        receive(data, len, mac);
        if (phase_ == Phase::Failed) return;
    }
    if (phase_ == Phase::Searching && paired_ && now - contact_ >= JoinWindow) {
        if (!radio_->resumeDiscovery()) return fail("Peer setup failed");
        paired_ = false;
    }
    if (phase_ == Phase::Playing) advance();
    if (phase_ != Phase::Failed) transmit();
}
} // namespace wb
