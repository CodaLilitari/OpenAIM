#include "live_client.h"

#include <algorithm>
#include <chrono>
#include <ctime>

namespace openaim::oscar {

namespace {
using Kind = LiveEvent::Kind;

constexpr size_t kMostText = 7900;    // The server accepts 8000 bytes including the envelope
constexpr auto kKeepAlive = std::chrono::seconds(60);

const Tlv *attribute(const FeedbagItem &item, uint16_t tag) {
    for (const auto &t : item.attributes)
        if (t.tag == tag) return &t;
    return nullptr;
}

void set_attribute(FeedbagItem &item, uint16_t tag, std::vector<uint8_t> value) {
    for (auto &t : item.attributes) {
        if (t.tag != tag) continue;
        t.value = std::move(value);
        return;
    }
    item.attributes.push_back({tag, std::move(value)});
}

std::vector<uint16_t> read_order(const FeedbagItem &item) {
    std::vector<uint16_t> ids;
    if (auto t = attribute(item, ssi::kAttrOrder)) {
        ByteReader r(t->value);
        for (uint16_t id = 0; r.u16(id);) ids.push_back(id);
    }
    return ids;
}

void write_order(FeedbagItem &item, const std::vector<uint16_t> &ids) {
    ByteWriter w;
    for (auto id : ids) w.u16(id);
    set_attribute(item, ssi::kAttrOrder, w.take());
}

bool same_item(const FeedbagItem &a, const FeedbagItem &b) {
    return a.groupId == b.groupId && a.itemId == b.itemId;
}

// Position in a stored order. Entries the order does not mention keep their place at the end.
size_t rank(const std::vector<uint16_t> &order, uint16_t id) {
    return static_cast<size_t>(std::find(order.begin(), order.end(), id) - order.begin());
}

std::string signoff_text(const OscarSession &session) {
    switch (session.signoff_code()) {
        case 0x0001: return "Your screen name signed on somewhere else, so this session ended.";
        case 0x0002: return "This account was deleted.";
        default: return "The connection to the server was lost.";
    }
}
} // namespace

std::string fill_marks(const std::string &html, const std::string &reader) {
    if (html.find('%') == std::string::npos) return html;
    std::time_t now = std::time(nullptr);
    char date[32]{}, time[32]{};
    if (auto *local = std::localtime(&now)) {
        std::strftime(date, sizeof(date), "%m/%d/%Y", local);
        std::strftime(time, sizeof(time), "%I:%M:%S %p", local);
    }
    const std::string clock = time[0] == '0' ? time + 1 : time;
    std::string name; // A name goes into HTML, so escape it.
    for (char c : reader) name += c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '&' ? "&amp;" : std::string(1, c);
    std::string out;
    for (size_t i = 0; i < html.size(); ++i) {
        const char mark = html[i] == '%' && i + 1 < html.size() ? html[i + 1] : '\0';
        if (mark != 'n' && mark != 'd' && mark != 't') {
            out += html[i];
            continue;
        }
        out += mark == 'n' ? name : mark == 'd' ? date : clock;
        ++i;
    }
    return out;
}

bool fits_in_message(const std::string &html) { return encode_text(html).bytes.size() <= kMostText; }

// --- Calls from the owner's thread ---

void LiveClient::start(Options options, Sink sink) {
    stop();
    options_ = std::move(options);
    sink_ = std::move(sink);
    stop_ = false;
    running_ = true;
    thread_ = std::thread([this] { run(); });
}

void LiveClient::stop() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
    running_ = false;
    std::lock_guard<std::mutex> lock(mutex_);
    work_.clear();
}

void LiveClient::post(std::function<void()> work) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (running_ && !stop_) work_.push_back(std::move(work));
}

void LiveClient::send_im(const std::string &name, const std::string &html) {
    post([=] {
        if (!fits_in_message(html)) {
            emit({Kind::SendFailed, name, snac_error_text(0x000B)});
            return;
        }
        auto id = bos_.next_request();
        ask(id, Kind::SendFailed, name);
        bos_.send_snac(build_icbm_send_im(id, bos_.next_cookie(), name, html));
    });
}

void LiveClient::send_typing(const std::string &name, int level) {
    post([=] { bos_.send_typing(name, static_cast<uint16_t>(level)); });
}

void LiveClient::set_away(const std::string &html) {
    post([=] {
        away_ = html;
        answered_.clear();
        push_info();
    });
}

void LiveClient::set_idle(uint32_t seconds) {
    post([=] {
        ByteWriter w;
        w.u32(seconds);
        bos_.send_snac({fam::kGeneric, sub::kGenSetIdle, 0, bos_.next_request(), w.take()});
    });
}

void LiveClient::warn(const std::string &name, bool anonymous) {
    post([=] {
        ByteWriter w;
        w.u16(anonymous ? 1 : 0);
        w.len8_str(name);
        auto id = bos_.next_request();
        ask(id, Kind::WarnFailed, name);
        bos_.send_snac({fam::kIcbm, sub::kIcbmEvilRequest, 0, id, w.take()});
    });
}

void LiveClient::request_details(const std::string &name) {
    post([=] {
        ByteWriter w;
        w.u16(0x0003); // Profile and away message
        w.len8_str(name);
        auto id = bos_.next_request();
        ask(id, Kind::DetailsFailed, name);
        bos_.send_snac({fam::kLocate, sub::kLocUserInfoQuery, 0, id, w.take()});
    });
}

void LiveClient::join_room(const std::string &name, uint16_t exchange) {
    post([=] {
        room_.disconnect();
        roomPeople_.clear();
        std::string problem;
        OscarSession navigation;
        navigation.set_timeout(options_.timeoutMs);
        navigation.set_cancel(&stop_);
        SnacPacket reply{};
        ChatRoom where{};
        bool ok = navigation.connect_service(bos_, fam::kChatNav, nullptr, problem) &&
                  navigation.request(build_chat_create_room(navigation.next_request(), exchange, name),
                                     fam::kChatNav, sub::kNavInfo, reply, problem);
        navigation.disconnect();
        if (ok && !parse_chat_room_reply(reply, where)) {
            problem = "The server sent an unreadable room description.";
            ok = false;
        }
        ok = ok && room_.connect_service(bos_, fam::kChat, &where, problem);
        if (!ok) {
            emit({Kind::RoomFailed, name, problem});
            return;
        }
        roomName_ = where.name.empty() ? name : where.name;
        emit({Kind::RoomJoined, roomName_});
    });
}

void LiveClient::send_room(const std::string &html) {
    post([=] {
        if (room_.is_connected()) room_.send_snac(build_chat_send_msg(room_.next_request(), room_.next_cookie(), html));
    });
}

void LiveClient::leave_room() {
    post([=] {
        room_.disconnect();
        roomPeople_.clear();
    });
}

// --- List edits ---

const FeedbagItem *LiveClient::find_group(const std::string &name) const {
    const auto key = normalize_screen_name(name);
    for (const auto &item : items_)
        if (item.type == ssi::kGroup && item.groupId && normalize_screen_name(item.name) == key) return &item;
    return nullptr;
}

uint16_t LiveClient::unused_id(bool group) const {
    for (uint16_t id = 1; id < 0x7FFF; ++id) {
        bool taken = std::any_of(items_.begin(), items_.end(), [&](const FeedbagItem &item) {
            return group ? item.groupId == id : item.itemId == id;
        });
        if (!taken) return id;
    }
    return 0x7FFF;
}

void LiveClient::apply(const std::vector<FeedbagItem> &changed, bool removed) {
    for (const auto &item : changed) {
        auto at = std::find_if(items_.begin(), items_.end(), [&](const FeedbagItem &x) { return same_item(x, item); });
        if (removed) {
            if (at != items_.end()) items_.erase(at);
        } else if (at != items_.end()) {
            *at = item;
        } else {
            items_.push_back(item);
        }
    }
}

// Send one batch. The server announces presence for the whole batch when the cluster ends.
void LiveClient::edit(std::vector<FeedbagItem> inserted, std::vector<FeedbagItem> updated,
                      std::vector<FeedbagItem> removed) {
    auto send = [&](uint16_t subtype, const std::vector<FeedbagItem> &items) {
        if (items.empty()) return;
        auto id = bos_.next_request();
        ask(id, Kind::ListFailed, {});
        bos_.send_snac({fam::kFeedbag, subtype, 0, id, encode_feedbag_items(items)});
    };
    bos_.send_snac({fam::kFeedbag, sub::kSsiStartCluster, 0, bos_.next_request(), {}});
    send(sub::kSsiDelete, removed);
    send(sub::kSsiInsert, inserted);
    send(sub::kSsiUpdate, updated);
    bos_.send_snac({fam::kFeedbag, sub::kSsiEndCluster, 0, bos_.next_request(), {}});
    apply(removed, true);
    apply(inserted, false);
    apply(updated, false);
    emit_roster(Kind::RosterChanged);
}

void LiveClient::reload_list() {
    bos_.send_snac({fam::kFeedbag, sub::kSsiQuery, 0, bos_.next_request(), {}});
}

void LiveClient::add_group(const std::string &group) {
    add_buddies(group, {});
}

void LiveClient::add_buddies(const std::string &group, const std::vector<std::string> &names) {
    post([=] {
        std::vector<FeedbagItem> inserted, updated;
        FeedbagItem home{};
        bool fresh = false;
        if (auto found = find_group(group)) {
            home = *found;
        } else {
            home.name = group;
            home.groupId = unused_id(true);
            home.type = ssi::kGroup;
            fresh = true;
            // The unnamed group 0 lists the other groups in display order.
            auto top = std::find_if(items_.begin(), items_.end(), [](const FeedbagItem &item) {
                return item.type == ssi::kGroup && !item.groupId;
            });
            FeedbagItem root{};
            root.type = ssi::kGroup;
            if (top != items_.end()) root = *top;
            auto order = read_order(root);
            if (order.empty())
                for (const auto &item : items_)
                    if (item.type == ssi::kGroup && item.groupId) order.push_back(item.groupId);
            order.push_back(home.groupId);
            write_order(root, order);
            (top != items_.end() ? updated : inserted).push_back(root);
        }
        auto order = read_order(home);
        uint16_t next = unused_id(false);
        for (const auto &name : names) {
            const auto key = normalize_screen_name(name);
            auto listed = [&](const FeedbagItem &item) {
                return item.type == ssi::kBuddy && item.groupId == home.groupId &&
                       normalize_screen_name(item.name) == key;
            };
            if (key.empty() || std::any_of(items_.begin(), items_.end(), listed) ||
                std::any_of(inserted.begin(), inserted.end(), listed))
                continue;
            while (std::any_of(items_.begin(), items_.end(), [&](const FeedbagItem &i) { return i.itemId == next; })) ++next;
            inserted.push_back({name, home.groupId, next, ssi::kBuddy});
            order.push_back(next++);
        }
        if (!fresh && inserted.empty()) return;
        write_order(home, order);
        (fresh ? inserted : updated).push_back(home);
        edit(std::move(inserted), std::move(updated), {});
    });
}

void LiveClient::remove_buddy(const std::string &name, const std::string &group) {
    post([=] {
        auto found = find_group(group);
        if (!found) return;
        auto home = *found;
        const auto key = normalize_screen_name(name);
        std::vector<FeedbagItem> removed;
        for (const auto &item : items_)
            if (item.type == ssi::kBuddy && item.groupId == home.groupId && normalize_screen_name(item.name) == key)
                removed.push_back(item);
        if (removed.empty()) return;
        auto order = read_order(home);
        for (const auto &item : removed) order.erase(std::remove(order.begin(), order.end(), item.itemId), order.end());
        write_order(home, order);
        edit({}, {home}, std::move(removed));
    });
}

void LiveClient::remove_group(const std::string &group) {
    post([=] {
        auto found = find_group(group);
        if (!found) return;
        const auto id = found->groupId;
        std::vector<FeedbagItem> updated, removed;
        for (const auto &item : items_) {
            if (item.groupId == id && (item.type == ssi::kBuddy || item.type == ssi::kGroup)) removed.push_back(item);
            if (item.type == ssi::kGroup && !item.groupId) {
                auto root = item;
                auto order = read_order(root);
                order.erase(std::remove(order.begin(), order.end(), id), order.end());
                write_order(root, order);
                updated.push_back(root);
            }
        }
        edit({}, std::move(updated), std::move(removed));
    });
}

void LiveClient::set_privacy(PrivacyMode mode, const std::vector<std::string> &permitted,
                             const std::vector<std::string> &denied) {
    post([=] {
        ++privacyEdits_;
        std::vector<FeedbagItem> inserted, updated, removed;
        uint16_t next = 1;
        auto fresh_id = [&] {
            auto used = [&](const FeedbagItem &i) { return i.itemId == next; };
            while (std::any_of(items_.begin(), items_.end(), used) || std::any_of(inserted.begin(), inserted.end(), used)) ++next;
            return next;
        };
        auto match = [&](uint16_t type, const std::vector<std::string> &wanted) {
            std::set<std::string> missing;
            for (const auto &name : wanted) missing.insert(normalize_screen_name(name));
            for (const auto &item : items_)
                if (item.type == type && !missing.erase(normalize_screen_name(item.name))) removed.push_back(item);
            for (const auto &name : wanted)
                if (missing.erase(normalize_screen_name(name))) inserted.push_back({name, 0, fresh_id(), type});
        };
        match(ssi::kPermit, permitted);
        match(ssi::kDeny, denied);
        auto info = std::find_if(items_.begin(), items_.end(), [](const FeedbagItem &i) { return i.type == ssi::kPdInfo; });
        const std::vector<uint8_t> value = {static_cast<uint8_t>(mode)};
        if (info == items_.end()) {
            FeedbagItem item{"", 0, fresh_id(), ssi::kPdInfo};
            set_attribute(item, ssi::kAttrPdMode, value);
            inserted.push_back(item);
        } else if (auto now = attribute(*info, ssi::kAttrPdMode); !now || now->value != value) {
            auto item = *info;
            set_attribute(item, ssi::kAttrPdMode, value);
            updated.push_back(item);
        }
        if (!inserted.empty() || !updated.empty() || !removed.empty())
            edit(std::move(inserted), std::move(updated), std::move(removed));
        else
            emit_roster(Kind::RosterChanged);
    });
}

// --- Background thread ---

void LiveClient::emit(LiveEvent event) {
    if (!stop_ && sink_) sink_(std::move(event));
}

void LiveClient::ask(uint32_t request, Kind failure, const std::string &name) {
    // Replies normally arrive in order. Forget very old requests a server never answered.
    if (asked_.size() > 512) asked_.erase(asked_.begin());
    asked_[request] = {failure, name};
}

LiveRoster LiveClient::snapshot() const {
    LiveRoster out;
    out.privacyEdits = privacyEdits_;
    std::vector<const FeedbagItem *> groups;
    std::vector<uint16_t> top;
    for (const auto &item : items_) {
        if (item.type == ssi::kGroup) {
            if (item.groupId) groups.push_back(&item);
            else top = read_order(item);
        } else if (item.type == ssi::kPermit) {
            out.permitted.push_back(item.name);
        } else if (item.type == ssi::kDeny) {
            out.denied.push_back(item.name);
        } else if (item.type == ssi::kPdInfo) {
            auto mode = attribute(item, ssi::kAttrPdMode);
            if (mode && !mode->value.empty() && mode->value.back() >= 1 && mode->value.back() <= 5)
                out.privacy = static_cast<PrivacyMode>(mode->value.back());
        }
    }
    std::stable_sort(groups.begin(), groups.end(),
                     [&](auto a, auto b) { return rank(top, a->groupId) < rank(top, b->groupId); });
    for (auto group : groups) {
        out.groups.push_back(group->name);
        std::vector<const FeedbagItem *> members;
        for (const auto &item : items_)
            if (item.type == ssi::kBuddy && item.groupId == group->groupId) members.push_back(&item);
        auto order = read_order(*group);
        std::stable_sort(members.begin(), members.end(),
                         [&](auto a, auto b) { return rank(order, a->itemId) < rank(order, b->itemId); });
        for (auto member : members) {
            const auto key = normalize_screen_name(member->name);
            auto spelled = spelling_.find(key);
            LiveBuddy buddy{spelled == spelling_.end() ? member->name : spelled->second, group->name};
            auto now = online_.find(key);
            buddy.online = now != online_.end();
            if (buddy.online) buddy.info = now->second;
            buddy.pending = attribute(*member, ssi::kAttrPending) != nullptr;
            out.buddies.push_back(std::move(buddy));
        }
    }
    return out;
}

void LiveClient::emit_roster(Kind kind) {
    LiveEvent event{kind, bos_.screen_name()};
    event.roster = snapshot();
    emit(std::move(event));
}

void LiveClient::push_info() { bos_.set_profile_and_away(options_.profile, away_); }

void LiveClient::run() {
    bos_.set_timeout(options_.timeoutMs);
    bos_.set_cancel(&stop_);
    room_.set_timeout(options_.timeoutMs);
    room_.set_cancel(&stop_);
    items_.clear();
    online_.clear();
    spelling_.clear();
    asked_.clear();
    answered_.clear();
    away_.clear();
    privacyEdits_ = 0;
    if (sign_on()) serve();
    // Say goodbye properly. The cancel flag is set by now, so lift it for the last frames, but do
    // not let a dead connection hold up the caller.
    room_.set_cancel(nullptr);
    bos_.set_cancel(nullptr);
    room_.set_timeout(300);
    bos_.set_timeout(300);
    room_.disconnect();
    bos_.disconnect();
    running_ = false;
}

bool LiveClient::sign_on() {
    BosLoginResult where{};
    std::string problem;
    auto progress = [this](int step, const std::string &text) {
        LiveEvent event{Kind::Progress, options_.screenName, text};
        event.level = step;
        emit(std::move(event));
    };
    progress(1, "Connecting to " + options_.server.host + "...");
    bos_.set_answered([&] { progress(2, "Checking your name and password..."); });
    bool ok = options_.roast ? bos_.login_roast(options_.server, options_.screenName, options_.password, where, problem)
                             : bos_.login_bucp(options_.server, options_.screenName, options_.password, where, problem);
    bos_.set_answered(nullptr);
    // The password has done its work. Do not keep it for the rest of the session.
    std::fill(options_.password.begin(), options_.password.end(), '\0');
    options_.password.clear();
    if (ok) {
        progress(3, "Starting services...");
        ok = bos_.connect_bos(where, items_, problem);
    }
    if (!ok) {
        emit({Kind::SignOnFailed, options_.screenName, problem});
        return false;
    }
    push_info();
    emit_roster(Kind::SignedOn);
    return true;
}

void LiveClient::serve() {
    auto spoke = std::chrono::steady_clock::now();
    while (!stop_) {
        std::deque<std::function<void()>> work;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            work.swap(work_);
        }
        for (auto &task : work) {
            task();
            if (stop_) return;
        }
        SnacPacket snac{};
        const bool inRoom = room_.is_connected();
        auto result = bos_.poll_snac(snac, inRoom ? 20 : 60);
        if (result == PollResult::Packet) on_bos(snac);
        if (inRoom) {
            auto from = room_.poll_snac(snac, 20);
            if (from == PollResult::Packet) on_room(snac);
            if (from == PollResult::Closed) {
                roomPeople_.clear();
                emit({Kind::RoomClosed, roomName_, "The chat room connection was lost."});
            }
        }
        if (result == PollResult::Closed) {
            emit({Kind::Disconnected, {}, signoff_text(bos_)});
            return;
        }
        if (auto now = std::chrono::steady_clock::now(); now - spoke > kKeepAlive) {
            spoke = now;
            bos_.send_keepalive();
            if (room_.is_connected()) room_.send_keepalive();
        }
    }
}

void LiveClient::on_message(const IcbmMessage &message) {
    LiveEvent event{Kind::Message, message.screenName, message.htmlText};
    event.automatic = message.isAutoResponse;
    event.person = message.sender;
    emit(std::move(event));
    // Answer once per person for as long as the away message stays up. Never answer an automatic
    // message, or two away clients would talk to each other forever.
    if (away_.empty() || message.isAutoResponse || !answered_.insert(normalize_screen_name(message.screenName)).second)
        return;
    const auto reply = fill_marks(away_, message.screenName);
    bos_.send_snac(build_icbm_send_im(bos_.next_request(), bos_.next_cookie(), message.screenName, reply, true));
    emit({Kind::AutoReply, message.screenName, reply});
}

void LiveClient::on_bos(const SnacPacket &snac) {
    Asked asked{Kind::Progress, {}};
    if (auto found = asked_.find(snac.requestId); found != asked_.end()) {
        asked = found->second;
        asked_.erase(found);
    }
    uint16_t code = 0;
    if (is_error(snac, &code)) {
        if (asked.failure == Kind::Progress) return;
        emit({asked.failure, asked.name, snac_error_text(code)});
        if (asked.failure == Kind::ListFailed) reload_list();
        return;
    }
    ByteReader r(snac.payload);
    switch (snac.family) {
        case fam::kGeneric:
            if (snac.subtype == sub::kGenEvilNotice) {
                uint16_t level = 0;
                UserInfo from;
                if (!r.u16(level)) return;
                read_user_info(r, from);
                LiveEvent event{Kind::WarnedYou, from.screenName};
                event.level = (level + 5) / 10;
                emit(std::move(event));
            }
            return;
        case fam::kBuddy:
            if (snac.subtype != sub::kBuddyArrived && snac.subtype != sub::kBuddyDeparted) return;
            for (auto &person : parse_user_list(snac.payload)) {
                auto key = normalize_screen_name(person.screenName);
                if (snac.subtype != sub::kBuddyArrived) {
                    online_.erase(key); // Departures may name people in lower case
                    continue;
                }
                spelling_[key] = person.screenName;
                online_[key] = person;
            }
            emit_roster(Kind::RosterChanged);
            return;
        case fam::kIcbm:
            if (snac.subtype == sub::kIcbmChannelMsgCli) {
                IcbmMessage message{};
                if (parse_icbm_incoming_im(snac, message) && message.channel == 1) on_message(message);
            } else if (snac.subtype == sub::kIcbmClientEvent) {
                uint64_t cookie = 0;
                uint16_t channel = 0, level = 0;
                LiveEvent event{Kind::Typing};
                if (!r.u64(cookie) || !r.u16(channel) || !r.len8_str(event.name) || !r.u16(level)) return;
                event.level = level > 2 ? 0 : level;
                emit(std::move(event));
            } else if (snac.subtype == sub::kIcbmEvilReply) {
                uint16_t change = 0, level = 0;
                if (!r.u16(change) || !r.u16(level)) return;
                LiveEvent event{Kind::Warned, asked.name};
                event.level = (level + 5) / 10;
                emit(std::move(event));
            }
            return;
        case fam::kLocate:
            if (snac.subtype == sub::kLocUserInfoReply) {
                UserInfo who;
                if (!read_user_info(r, who)) return;
                std::vector<uint8_t> rest;
                r.bytes(r.remaining(), rest);
                auto tlvs = parse_tlvs(rest.data(), rest.size());
                auto text = [&](uint16_t type, uint16_t body) {
                    auto value = find_tlv(tlvs, body);
                    if (!value) return std::string();
                    auto label = find_tlv(tlvs, type);
                    const bool wide = label && label->as_string().find("unicode") != std::string::npos;
                    return decode_text(wide ? kCharsetUtf16 : kCharsetAscii, value->value.data(), value->value.size());
                };
                LiveEvent event{Kind::Details, who.screenName, text(0x0001, 0x0002), text(0x0003, 0x0004)};
                event.level = who.warningPercent();
                event.person = who;
                emit(std::move(event));
            }
            return;
        case fam::kFeedbag:
            if (snac.subtype == sub::kSsiReply) {
                std::vector<FeedbagItem> items;
                if (!parse_feedbag_reply_payload(snac.payload, items)) return;
                items_ = std::move(items);
                emit_roster(Kind::RosterChanged);
            } else if (snac.subtype == sub::kSsiStatus) {
                bool failed = false;
                while (r.u16(code)) failed = failed || code != 0;
                if (!failed) return;
                emit({Kind::ListFailed, {}, "The server did not accept the change to your list."});
                reload_list();
            } else if (snac.subtype == sub::kSsiInsert || snac.subtype == sub::kSsiUpdate ||
                       snac.subtype == sub::kSsiDelete) {
                // The same account changed its list from another computer.
                std::vector<FeedbagItem> items;
                if (!parse_feedbag_items(snac.payload, items)) return;
                apply(items, snac.subtype == sub::kSsiDelete);
                emit_roster(Kind::RosterChanged);
            }
            return;
        default:
            return;
    }
}

void LiveClient::on_room(const SnacPacket &snac) {
    if (snac.family != fam::kChat) return;
    if (snac.subtype == sub::kChatUserJoined || snac.subtype == sub::kChatUserLeft) {
        for (const auto &person : parse_user_list(snac.payload)) {
            const auto key = normalize_screen_name(person.screenName);
            roomPeople_.erase(std::remove_if(roomPeople_.begin(), roomPeople_.end(),
                                             [&](const std::string &name) { return normalize_screen_name(name) == key; }),
                              roomPeople_.end());
            if (snac.subtype == sub::kChatUserJoined) roomPeople_.push_back(person.screenName);
        }
        LiveEvent event{Kind::RoomPeople, roomName_};
        event.people = roomPeople_;
        emit(std::move(event));
    } else if (snac.subtype == sub::kChatMsgCli) {
        LiveEvent event{Kind::RoomMessage};
        if (parse_chat_incoming_msg(snac, event.name, event.text)) emit(std::move(event));
    }
}

} // namespace openaim::oscar
