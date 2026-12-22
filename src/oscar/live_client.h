#pragma once
// A signed-on AIM session for the desktop client or a script.
//
// All network work happens on one background thread. Results arrive through a callback on that
// thread, so a window should post them to itself. Calls return at once and may be made from any
// thread. Text is UTF-8 and message bodies are AIM HTML.

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "oscar_session.h"

namespace openaim::oscar {

struct LiveBuddy {
    std::string name;
    std::string group;
    bool online = false;
    bool pending = false; // An ICQ contact who has not approved the request yet
    UserInfo info{};
};

struct LiveRoster {
    std::vector<std::string> groups;
    std::vector<LiveBuddy> buddies;
    PrivacyMode privacy = PrivacyMode::PermitAll;
    std::vector<std::string> permitted, denied;
    // How many set_privacy() calls this copy includes. A window that has made more can tell that the
    // privacy fields are older than what it shows.
    unsigned privacyEdits = 0;
};

struct LiveEvent {
    enum class Kind {
        Progress,      // text, level: 1 connecting, 2 checking the password, 3 starting services
        SignedOn,      // name as the server spells it, roster
        SignOnFailed,  // text
        Disconnected,  // text. Not sent after stop().
        RosterChanged, // roster
        Message,       // name, text, automatic, person
        AutoReply,     // name, text. This client answered while you were away.
        SendFailed,    // name, text
        Typing,        // name, level: 0 stopped, 1 paused, 2 typing
        Warned,        // name, level in percent
        WarnFailed,    // name, text
        WarnedYou,     // name (empty when anonymous), level in percent
        Details,       // name, text is the profile, away is the away message, person
        DetailsFailed, // name, text
        ListFailed,    // text. A RosterChanged event with the server's copy follows.
        RoomJoined,    // name
        RoomFailed,    // name, text
        RoomPeople,    // people
        RoomMessage,   // name, text
        RoomClosed,    // text
    };
    Kind kind = Kind::Progress;
    std::string name{}, text{}, away{};
    bool automatic = false;
    int level = 0;
    LiveRoster roster{};
    std::vector<std::string> people{};
    UserInfo person{};
};

// Fills in the marks people put in away messages and profiles: %n for the reader's screen name, %d for
// the date and %t for the time. The writer's client does this for replies, the reader's for profiles.
std::string fill_marks(const std::string &html, const std::string &reader);

// Whether a message or room line is short enough for the server, counting its formatting.
bool fits_in_message(const std::string &html);

class LiveClient {
public:
    using Sink = std::function<void(LiveEvent)>;
    struct Options {
        HostPort server{};
        std::string screenName{}, password{};
        std::string profile{};
        bool roast = false; // AIM 2.x and early ICQ sign-on. The password can be recovered from it.
        int timeoutMs = 20000;
    };

    LiveClient() = default;
    ~LiveClient() { stop(); }
    LiveClient(const LiveClient &) = delete;
    LiveClient &operator=(const LiveClient &) = delete;

    void start(Options options, Sink sink);
    // Signs off and waits for the thread. No event is delivered once this returns.
    void stop();
    // Abandons the session without waiting. A slow name lookup can keep the thread alive for a
    // while, so keep the object until running() is false.
    void cancel() { stop_ = true; }
    bool running() const { return running_.load(); }

    void send_im(const std::string &name, const std::string &html);
    void send_typing(const std::string &name, int level);
    // Empty text means back. While away, the first message from each person gets one reply.
    void set_away(const std::string &html);
    void set_idle(uint32_t seconds);
    void warn(const std::string &name, bool anonymous);
    void request_details(const std::string &name);

    // Edits to the list the server keeps. Names are matched without regard to case or spaces.
    void add_buddies(const std::string &group, const std::vector<std::string> &names);
    void remove_buddy(const std::string &name, const std::string &group);
    void add_group(const std::string &group);
    void remove_group(const std::string &group);
    void set_privacy(PrivacyMode mode, const std::vector<std::string> &permitted,
                     const std::vector<std::string> &denied);

    // One room at a time. Joining makes the room when nobody is in it yet.
    void join_room(const std::string &name, uint16_t exchange = 4);
    void send_room(const std::string &html);
    void leave_room();

private:
    struct Asked {
        LiveEvent::Kind failure;
        std::string name;
    };

    void post(std::function<void()> work);
    void run();
    bool sign_on();
    void serve();
    void on_bos(const SnacPacket &snac);
    void on_room(const SnacPacket &snac);
    void on_message(const IcbmMessage &message);
    void emit(LiveEvent event);
    void emit_roster(LiveEvent::Kind kind);
    LiveRoster snapshot() const;
    void push_info();
    void ask(uint32_t request, LiveEvent::Kind failure, const std::string &name);

    // List edits build on the last copy the server confirmed.
    const FeedbagItem *find_group(const std::string &name) const;
    uint16_t unused_id(bool group) const;
    void apply(const std::vector<FeedbagItem> &changed, bool removed);
    void edit(std::vector<FeedbagItem> inserted, std::vector<FeedbagItem> updated,
              std::vector<FeedbagItem> removed);
    void reload_list();

    Options options_;
    Sink sink_;
    std::thread thread_;
    std::atomic<bool> stop_{false}, running_{false};
    std::mutex mutex_;
    std::deque<std::function<void()>> work_;

    // Everything below belongs to the background thread.
    OscarSession bos_, room_;
    std::string roomName_;
    std::vector<std::string> roomPeople_;
    std::vector<FeedbagItem> items_;
    std::map<std::string, UserInfo> online_;
    std::map<std::string, std::string> spelling_; // Servers may store names in lower case
    std::map<uint32_t, Asked> asked_;
    std::set<std::string> answered_;
    std::string away_;
    unsigned privacyEdits_ = 0;
};

} // namespace openaim::oscar
