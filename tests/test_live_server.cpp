// Drives three OpenAIM sessions through a private AIM server. Run it with tools/check_live_server.sh,
// which starts the server and creates the accounts. Never point it at a public server.
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <mutex>
#include <sstream>
#include <string>

#include "aim_html.h"
#include "live_client.h"

using namespace openaim::oscar;
using Kind = LiveEvent::Kind;

namespace {
int failures = 0;

#define CHECK(condition)                                                                      \
    do {                                                                                      \
        if (!(condition)) {                                                                   \
            std::printf("FAIL line %d: %s\n", __LINE__, #condition);                          \
            ++failures;                                                                       \
        }                                                                                     \
    } while (0)

// One person at a keyboard: a client and everything it has reported so far.
struct Person {
    std::string name;
    LiveClient client;
    std::mutex mutex;
    std::condition_variable changed;
    std::deque<LiveEvent> events;
    LiveRoster roster;

    explicit Person(std::string screenName) : name(std::move(screenName)) {}

    void sign_on(const HostPort &server, const std::string &password) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            events.clear();
        }
        LiveClient::Options options;
        options.server = server;
        options.screenName = name;
        options.password = password;
        options.profile = "<HTML>Profile of " + name + "</HTML>";
        options.timeoutMs = 8000;
        client.start(options, [this](LiveEvent event) {
            std::lock_guard<std::mutex> lock(mutex);
            if (event.kind == Kind::SignedOn || event.kind == Kind::RosterChanged) roster = event.roster;
            events.push_back(std::move(event));
            changed.notify_all();
        });
    }

    // Wait for an event and take it. Others stay queued for later checks.
    bool take(Kind kind, LiveEvent &out, const std::function<bool(const LiveEvent &)> &accept = {}, int ms = 6000) {
        std::unique_lock<std::mutex> lock(mutex);
        auto find = [&] {
            for (auto it = events.begin(); it != events.end(); ++it) {
                if (it->kind != kind || (accept && !accept(*it))) continue;
                out = *it;
                events.erase(it);
                return true;
            }
            return false;
        };
        return changed.wait_for(lock, std::chrono::milliseconds(ms), find);
    }
    bool take(Kind kind, int ms = 6000) {
        LiveEvent ignored;
        return take(kind, ignored, {}, ms);
    }
    LiveRoster list() {
        std::lock_guard<std::mutex> lock(mutex);
        return roster;
    }
    bool until(const std::function<bool(const LiveRoster &)> &ready, int ms = 6000) {
        std::unique_lock<std::mutex> lock(mutex);
        return changed.wait_for(lock, std::chrono::milliseconds(ms), [&] { return ready(roster); });
    }
};

const LiveBuddy *buddy(const LiveRoster &roster, const std::string &name) {
    for (const auto &b : roster.buddies)
        if (normalize_screen_name(b.name) == normalize_screen_name(name)) return &b;
    return nullptr;
}

bool online(const LiveRoster &roster, const std::string &name) {
    auto b = buddy(roster, name);
    return b && b->online;
}
} // namespace

int main() {
    HostPort server{};
    auto setting = [](const char *name) {
        const char *value = std::getenv(name);
        return std::string(value ? value : "");
    };
    const auto password = setting("AIM_PASSWORD");
    std::istringstream list(setting("AIM_NAMES"));
    std::string names[3];
    for (auto &name : names) std::getline(list, name, ',');
    if (!parse_host_port(setting("AIM_SERVER"), server) || password.empty() || names[2].empty()) {
        std::puts("Run this through tools/check_live_server.sh.");
        return 2;
    }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Person ann(names[0]), ben(names[1]), cat(names[2]);
    LiveEvent event;

    // A refused password explains itself and leaves nothing running.
    ann.sign_on(server, "not the password");
    CHECK(ann.take(Kind::SignOnFailed, event) && event.text.find("incorrect") != std::string::npos);
    Person nobody("NotRegistered99");
    nobody.sign_on(server, password);
    CHECK(nobody.take(Kind::SignOnFailed, event) && event.text.find("not registered") != std::string::npos);

    ann.sign_on(server, password);
    for (int step : {1, 2, 3}) CHECK(ann.take(Kind::Progress, event) && event.level == step);
    CHECK(ann.take(Kind::SignedOn, event) && event.name == ann.name && event.roster.buddies.empty());
    std::puts("sign-on and its two refusals");

    // Build a list on the server. A repeated name in different spelling is one buddy.
    ann.client.add_buddies("Buddies", {ben.name, " " + ben.name + " ", "Never Here"});
    ann.client.add_buddies("Family", {cat.name});
    CHECK(ann.until([&](auto &r) { return r.buddies.size() == 3 && r.groups.size() == 2; }));
    CHECK(!online(ann.list(), ben.name));

    ben.sign_on(server, password);
    CHECK(ben.take(Kind::SignedOn));
    CHECK(ann.until([&](auto &r) { return online(r, ben.name) && buddy(r, ben.name)->name == ben.name; }));
    ben.client.add_buddies("Buddies", {ann.name});
    CHECK(ben.until([&](auto &r) { return online(r, ann.name); }));
    std::puts("buddy list on the server and arrivals");

    // Formatting and every script must survive the round trip.
    const std::string words = "Hi Ben! 1 < 2 & \"quotes\" \xC3\xA9\xC3\xBC \xD0\x9F\xD1\x80\xD0\xB8 \xE2\x98\x95 \xF0\x9F\x98\x80";
    TextStyle loud;
    loud.bold = true;
    loud.color = 0xD10000;
    ann.client.send_im(ben.name, to_aim_html({{words}, {"loud", loud}}));
    CHECK(ben.take(Kind::Message, event) && event.name == ann.name && !event.automatic);
    auto runs = parse_aim_html(event.text);
    CHECK(runs.size() == 2 && runs[0].text == words && runs[1].text == "loud" && runs[1].style == loud);
    ben.client.send_im(ann.name, "plain reply");
    CHECK(ann.take(Kind::Message, event) && event.name == ben.name && event.text == "plain reply");
    ann.client.send_im("Never Here", "hello?");
    CHECK(ann.take(Kind::SendFailed, event) && event.name == "Never Here");
    ann.client.send_im(ben.name, std::string(9000, 'x'));
    CHECK(ann.take(Kind::SendFailed, event) && event.text.find("too long") != std::string::npos);
    ben.client.send_typing(ann.name, 2);
    CHECK(ann.take(Kind::Typing, event) && event.level == 2 && event.name == ben.name);
    std::puts("messages in both directions, unreachable buddy, over-long message, typing");

    // Away: visible to others, readable on request and answered once per person.
    ben.client.set_away("<HTML>At the store \xE2\x98\x95</HTML>");
    CHECK(ann.until([&](auto &r) { auto b = buddy(r, ben.name); return b && b->info.away(); }));
    ann.client.request_details(ben.name);
    CHECK(ann.take(Kind::Details, event) && aim_html_to_text(event.away) == "At the store \xE2\x98\x95" &&
          aim_html_to_text(event.text) == "Profile of " + ben.name);
    ann.client.send_im(ben.name, "are you there?");
    CHECK(ann.take(Kind::Message, event) && event.automatic && aim_html_to_text(event.text) == "At the store \xE2\x98\x95");
    CHECK(ben.take(Kind::AutoReply));
    ann.client.send_im(ben.name, "guess not");
    CHECK(!ann.take(Kind::Message, 1200));
    ben.client.set_away("");
    CHECK(ann.until([&](auto &r) { auto b = buddy(r, ben.name); return b && b->online && !b->info.away(); }));
    ann.client.request_details("Never Here");
    CHECK(ann.take(Kind::DetailsFailed, event) && event.text.find("not signed on") != std::string::npos);
    ben.client.set_idle(25 * 60);
    CHECK(ann.until([&](auto &r) { auto b = buddy(r, ben.name); return b && b->info.idleMinutes >= 25; }));
    ben.client.set_idle(0);
    CHECK(ann.until([&](auto &r) { auto b = buddy(r, ben.name); return b && b->online && !b->info.idleMinutes; }));
    std::puts("away message, profile, single automatic reply and idle time");

    ann.client.warn(ben.name, false);
    CHECK(ann.take(Kind::Warned, event) && event.name == ben.name && event.level == 10);
    CHECK(ben.take(Kind::WarnedYou, event) && event.name == ann.name && event.level == 10);
    ben.client.send_im(ann.name, "hey!");
    CHECK(ann.take(Kind::Message));
    ann.client.warn(ben.name, true);
    CHECK(ann.take(Kind::Warned, event) && event.level == 13);
    CHECK(ben.take(Kind::WarnedYou, event) && event.name.empty() && event.level == 13);
    ann.client.warn(cat.name, false);
    CHECK(ann.take(Kind::WarnFailed, event) && event.name == cat.name);
    std::puts("warnings, named and anonymous, and a refused one");

    cat.sign_on(server, password);
    CHECK(cat.take(Kind::SignedOn));
    ann.client.join_room("OpenAIM check");
    CHECK(ann.take(Kind::RoomJoined, event) && event.name == "OpenAIM check");
    ben.client.join_room("openaim check");
    CHECK(ben.take(Kind::RoomJoined));
    cat.client.join_room("OpenAIM check");
    CHECK(cat.take(Kind::RoomJoined));
    auto three = [](const LiveEvent &e) { return e.people.size() == 3; };
    CHECK(ann.take(Kind::RoomPeople, event, three));
    CHECK(cat.take(Kind::RoomPeople, event, three));
    ann.client.send_room(to_aim_html({{"Welcome \xE2\x98\x95"}}));
    CHECK(ben.take(Kind::RoomMessage, event) && event.name == ann.name && aim_html_to_text(event.text) == "Welcome \xE2\x98\x95");
    CHECK(cat.take(Kind::RoomMessage, event) && event.name == ann.name);
    CHECK(!ann.take(Kind::RoomMessage, 500));
    // Direct messages keep working while a room is open.
    ben.client.send_im(ann.name, "psst");
    CHECK(ann.take(Kind::Message, event) && event.text == "psst");
    ben.client.leave_room();
    CHECK(ann.take(Kind::RoomPeople, event, [](const LiveEvent &e) { return e.people.size() == 2; }));
    std::puts("a chat room with three people");

    // Blocking hides you from the other person until you change your mind.
    ann.client.set_privacy(PrivacyMode::DenyListed, {}, {ben.name});
    CHECK(ben.until([&](auto &r) { return buddy(r, ann.name) && !online(r, ann.name); }));
    CHECK(ann.until([&](auto &r) { return r.privacy == PrivacyMode::DenyListed && r.denied.size() == 1; }));
    CHECK(ann.until([&](auto &r) { return !online(r, ben.name) && buddy(r, ben.name)->name == ben.name; }));
    ben.client.send_im(ann.name, "can you see this?");
    CHECK(ben.take(Kind::SendFailed));
    ann.client.set_privacy(PrivacyMode::PermitAll, {}, {});
    CHECK(ben.until([&](auto &r) { return online(r, ann.name); }));
    std::puts("block and unblock");

    // The list, its order and the privacy rule must still be there after signing off.
    ann.client.remove_buddy("never here", "buddies");
    ann.client.add_group("Co-Workers");
    ann.client.set_privacy(PrivacyMode::PermitBuddies, {}, {});
    CHECK(ann.until([&](auto &r) { return r.buddies.size() == 2 && r.groups.size() == 3 && r.privacy == PrivacyMode::PermitBuddies; }));
    CHECK(!ann.take(Kind::ListFailed, 500));
    ann.client.stop();
    CHECK(ben.until([&](auto &r) { return !online(r, ann.name); }));
    ann.sign_on(server, password);
    CHECK(ann.take(Kind::SignedOn, event));
    CHECK((event.roster.groups == std::vector<std::string>{"Buddies", "Family", "Co-Workers"}));
    CHECK(event.roster.buddies.size() == 2 && buddy(event.roster, ben.name) && buddy(event.roster, cat.name));
    CHECK(event.roster.privacy == PrivacyMode::PermitBuddies);
    ann.client.remove_group("Co-Workers");
    ann.client.set_privacy(PrivacyMode::PermitAll, {}, {});
    CHECK(ann.until([&](auto &r) { return r.groups.size() == 2; }));
    std::puts("list and privacy kept across sessions");

    // Signing on from a second computer ends the first session with a reason.
    Person again(ann.name);
    again.sign_on(server, password);
    CHECK(again.take(Kind::SignedOn));
    CHECK(ann.take(Kind::Disconnected, event) && event.text.find("somewhere else") != std::string::npos);

    // Leave the accounts as they were found, so that the check can be repeated.
    for (auto *person : {&again, &ben})
        for (const auto &group : person->list().groups) person->client.remove_group(group);
    CHECK(again.until([](auto &r) { return r.groups.empty(); }));
    CHECK(ben.until([](auto &r) { return r.groups.empty(); }));
    for (auto *person : {&again, &ben, &cat}) person->client.stop();

    if (failures) std::printf("%d checks failed\n", failures);
    else std::puts("PASS OpenAIM works against this server");
    return failures ? 1 : 0;
}
