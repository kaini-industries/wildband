#pragma once
#include "link.h"
#include "save.h"
#include "training.h"
#include "circuit.h"
#include <cardgfx_canvas.h>

namespace wb {
struct Device : Radio {
    virtual bool open() = 0;
    virtual void close() = 0;
};

enum class Page : uint8_t {
    Home, Rival, Team, Guide, Lobby, Battle, Result, Error,
    Starter, World, Pack, TrailMenu, Wild, Reward, SaveWarning,
    Map, Challenge, Prize, Tune, Journal, Chorus
};
enum class Overlay : uint8_t { None, Roster, Quit, Flee };

// One instance per board, also used unchanged in the browser and host tests.
class Game {
public:
    explicit Game(Device& device, uint32_t seed, uint8_t saveSlot=0);
    void tick(uint32_t now);
    void key(uint8_t key) { handleKey(key, false); }
    void repeat(uint8_t key) { handleKey(key, true); }
    void draw(CardGFX::Canvas& c) const;
    Page page() const { return page_; }
    const State& state() const { return state_; }
    const Link& link() const { return link_; }
    bool resultPending() const {
        return page_ == Page::Result && radioUp_ && !link_.resultConfirmed();
    }
    bool moveLocked() const {
#if defined(__EMSCRIPTEN__)
        if (mode_ == Online) return onlineLocked_;
#endif
        return radioUp_ && (link_.locked() || link_.interrupted());
    }
    bool animating() const { return animation_; }
    // Browser events queued before a transition belong to the old controls.
    bool inputGated() const { return gated_ || animation_ || approaching_; }
    bool covered() const { return overlay_ != Overlay::None; }
    Overlay overlay() const { return overlay_; }
    uint8_t selected() const { return cursor_; }
    // The browser uses zero selectable lamps for completed puzzles, including revisits.
    uint8_t lamps() const {
        return page_ == Page::Tune && !(trip_.caches & (1 << box_)) ? box_+4 : 0;
    }
    bool canAssist() const { return match_.stage != circuit::Stages; }
    bool canSwap() const { return caught(trip_) > 2; }
    const Journey& journey() const { return trip_; }
    const Encounter& wild() const { return foe_; }
    WriteSave saveStatus() const { return write_; }
    // Use the same warning and actions for the framebuffer and accessible text.
    struct SavePrompt {
        const char *title, *detail, *reason, *question, *enter, *back;
        bool startup = false;
    };
    SavePrompt savePrompt() const;
    bool dirty() const { return dirty_; }
    bool checkpoint();
    void saveSkipped();
#if defined(__EMSCRIPTEN__)
    enum class Export { Empty, Ready, Fallback, Unavailable, Newer };
    Export exportJourney(SaveRevision& file);
    WriteSave importJourney(const SaveRevision& file, bool commit, bool restore);
    WriteSave pendingSave() const { return keepTrip() ? write_ : WriteSave::Saved; }
    bool reloadJourney();
    const char* browserStatus() const;
    bool showingNotice() const { return page_ == Page::World && notice_; }
    const char* browserRestriction(int choice) const;
    const char* browserPreview(int choice) const;
    const char* browserTrailAction() const;
    bool assisting() const { return assist_; }

    // JS owns the room and its socket. It consumes at most one command per
    // input frame and feeds authoritative snapshots back between frames.
    enum class OnlineEvent : uint8_t { None, Team, Move, Rematch, Leave };
    bool onlineBegin(int side);
    bool onlineReady(Pair team);
    bool onlineSync(int match, const State& next, int hostMove, int guestMove, bool locked);
    void onlineEnd();
    OnlineEvent takeOnlineEvent();
    uint8_t onlineValue() const { return onlineValue_; }
    bool onlineWaiting() const {
        return mode_ == Online && (page_ == Page::Lobby || (page_ == Page::Result && onlineLocked_));
    }
#endif

private:
#if defined(__EMSCRIPTEN__)
    const char* browserPageStatus() const;
#endif
    void handleKey(uint8_t key, bool held);
    Device& device_;
    Link link_;
    Page page_ = Page::Home;
    Overlay overlay_ = Overlay::None;
    enum Mode : uint8_t { Cpu, Host, Join, Story, Online } mode_ = Cpu;
#if defined(__EMSCRIPTEN__)
    int onlineMatch_ = 0;
    bool onlineLocked_ = false, onlineTransition_ = false;
    OnlineEvent onlineEvent_ = OnlineEvent::None;
    uint8_t onlineValue_ = 0;
#endif
    Skill skill_ = Skill::Rookie;
    uint8_t cursor_ = 0, guide_ = 0, side_ = 0;
    bool pickingReserve_ = false, radioUp_ = false, animation_ = false, gated_ = false;
    Pair ours_{0,1}, opponent_{1,2};
    State state_, before_;
    Action moves_[2]{}, bot_ = Action::Strike;
    uint32_t now_ = 0, animatedAt_ = 0, rng_;
    const char* problem_ = "";
    bool missingScore_ = false;
    uint32_t random();
    Journey trip_{};
    Encounter foe_{}, prior_{};
    WildMove choice_ = WildMove::Strike;
    ReadSave saved_ = ReadSave::Empty;
    SaveRevision revision_{};
    WriteSave write_ = WriteSave::Saved;
    uint8_t slot_, guideReturn_ = 0;
    bool dirty_ = false, exitUnsaved_ = false, approaching_ = false;
    uint32_t moved_ = 0, noticeAt_ = 0;
    const char* notice_ = nullptr;
    bool saveFailed() const { return write_ != WriteSave::Saved; }
    // Even a clean session can lose a revision race on Save & exit.
    // Partial means this exact journey was verified in one copy.
    bool keepTrip() const { return dirty_ || (exitUnsaved_ && write_ != WriteSave::Partial); }
    const char* saveMessage() const;
    const char* trailSaveNotice() const;
    bool storeTrip(WriteSave replace = WriteSave::Saved);
    void manualSave(bool leave);
    void saveWarning(bool confirm);
    void enterTrail();
    void newTrip();
    void walk(uint8_t direction);
    void look();
    void toast(const char* message);
    void toWorld(const char* message=nullptr);
    void prepareWild();
    void beginWild();
    void wildTurn();
    circuit::Match match_{};
    circuit::Reward prize_{};
    bool assist_ = false, practice_ = false;
    bool showForecast() const { return mode_ == Story && (match_.stage < 3 || assist_); }
    uint8_t reserve_ = Count, tracking_ = 0, box_ = 0, lights_ = 0;
    mutable char mission_[40]{};
    char trainerHint_[36]{};
    int destination() const;
    const char* goal() const;
    const char* interact() const;
    const char* worldAction() const;
    bool visit();
    void challenge();
    void settleStory();
    void leaveStory();
    void storyKey(uint8_t k, bool ok, bool back, bool info, int dir);
    void drawStory(CardGFX::Canvas&) const;
    void adventureScreen(CardGFX::Canvas&) const;
    void drawWild(CardGFX::Canvas&) const;
    void drawPack(CardGFX::Canvas&) const;
    void go(Page page, uint8_t focus=0);
    void start(bool rematch);
    void stop();
    void home();
    void showTurn(const State& next, Action a, Action b);
    void commit();
    void lobby(CardGFX::Canvas&) const;
    void team(CardGFX::Canvas&) const;
    void battle(CardGFX::Canvas&) const;
    void roster(CardGFX::Canvas&) const;
    void result(CardGFX::Canvas&) const;
};
}
