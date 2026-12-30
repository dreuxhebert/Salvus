// Everything that is said on a flight: the crew among themselves, mission control on Earth and
// the station over the radio. Nobody here knows more than the flight deck and what was reported:
// control sees the same readings as the crew, sent down by the ship, and just as wrong when a
// sensor is wrong. No graphics, so that the tests can listen in.
#pragma once
#include <deque>
#include <functional>
#include <set>
#include <string>
#include <vector>
#include "player.hpp"
#include "salvus/autopilot.hpp"

namespace salvus {

enum class Voice { Commander, Pilot, Engineer, Specialist, Salvus, Control, Station, Count };
const char* name(Voice v);
inline bool aboard(Voice v) { return v <= Voice::Salvus; }

class Talk {
public:
    struct Line {
        Voice who;
        std::string text;
        bool radio = false;            // over the radio, else only heard in the cabin
        double start = -1, end = 0;    // on the talk's own clock, start < 0 while it waits its turn
        double time = 0;               // mission seconds when it was said
        int id = 0;                    // counts up, so that the sound knows a new line from an old one
    };

    void reset();
    // Once per picture, whatever is on screen. `dt` is real time: people talk at the same speed in fast forward.
    void update(const Sim& sim, const Autopilot& pilot, Flier inCharge, double dt);
    void hush() { queue_.clear(); }                            // nobody says what has long passed
    const Line* speaking() const;                              // null while it is quiet
    double clock() const { return clock_; }

    // Whether the ship and the ground hear each other. The glow of re-entry and a dead ship cut the link.
    bool linked() const { return linked_; }
    double signal() const { return signal_; }                  // 0..1
    const std::deque<Line>& heard() const { return heard_; }   // the radio's last lines, newest last

    // What has to be recorded to say a line: sentences, and the words of its numbers one by one
    static std::vector<std::string> phrases(const std::string& text);
    // How long a recorded line takes, s, < 0 when there is none. Without it the length of the text decides
    std::function<double(Voice, const std::string&)> lasts;
    // Lines that few flights need, so that the recordings are complete
    static std::vector<std::pair<Voice, std::string>> rehearsal();

    // A line in a conversation. `gap`: s of silence before it, < 0 for what feels natural
    struct Turn { Voice who; bool radio; std::string text; double gap = -1; };

private:
    struct Queued { Line line; double gap; int weight; int talk; double expires; };
    // One conversation. It is dropped when it has not begun `patience` mission seconds from now.
    void talk(std::vector<Turn> turns, int weight = 1, double patience = 45);
    void say(Voice who, const std::string& text, int weight = 1) { talk({{who, false, text}}, weight); }
    void call(Voice who, const std::string& text, int weight = 1) { talk({{who, true, text}}, weight); }
    bool once(const std::string& what) { return said_.insert(what).second; }
    std::string pick(std::initializer_list<const char*> words);

    void listenIn(const Sim& sim, const Autopilot& pilot, Flier inCharge);
    void cabin(const Sim& sim, const Autopilot& pilot, bool ai, bool byHand);
    void ascent(const Sim& sim, const Autopilot& pilot);
    void trouble(const Sim& sim, const Autopilot& pilot);
    void polls(const Autopilot& pilot);
    void burns(const Sim& sim, const Autopilot& pilot, bool byHand);
    void timeline(const Sim& sim);
    void station(const Sim& sim, const Autopilot& pilot);
    void homeward(const Sim& sim, const Autopilot& pilot);
    void link(const Sim& sim, double dt);

    std::deque<Queued> queue_;
    std::deque<Line> heard_;
    std::set<std::string> said_;
    double clock_ = 0, now_ = 0, lastTime_ = -1, quietSince_ = 0;
    int nextId_ = 1, nextTalk_ = 1, picks_ = 0;
    bool linked_ = true;
    double signal_ = 1, lostAt_ = -1, lastReport_ = -1e9;

    // What has been noticed so far, so that it is said once
    struct Known {
        size_t events = 0, stops = 0;             // of the sim's list: what the cabin and what the radio has dealt with
        bool emergency = false, leak = false, fire = false, thin = false, booster = true, weak = false, thinking = false;
        bool holding = false;
        int lost = 0, unanswered = 0, called = -1;
        std::string burned;
        int pad = 0, loaded = 0;                  // number of the burn that was read up, and of the one that was seen in the computer
        size_t notes = 0;
        double decision = -1, jolt = -1, liftoff = -1;
        Phase phase = Phase::Countdown;
        CapsulePhase capsule = CapsulePhase::Attached;
        std::array<bool, size_t(AlarmId::Count)> alerts{};
        std::array<double, size_t(Check::Count)> checks{};
    } known_;
};

}  // namespace salvus
