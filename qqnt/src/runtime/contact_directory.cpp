module deepsuki.qqnt.runtime.contact_directory;
import std;
import deepsuki.qqnt.protocol.contact_services;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.sso_dispatch;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.session.session_identity;

namespace deepsuki::qqnt::runtime::detail {

namespace {
constexpr int kMaxFriendPages = 64;
constexpr int kMaxGroupMemberPages = 128;
}  // namespace

ContactDirectory::ContactDirectory(std::shared_ptr<session::BotSession> bot, std::stop_token stop)
    : session(std::move(bot)), stop_(std::move(stop)) {}

struct ContactDirectory::FriendPages {
    std::function<void(std::expected<std::vector<protocol::BotFriend>, std::string>)> callback;
    std::vector<protocol::BotFriend> friends;
    std::vector<protocol::BotFriendCategory> categories;
    int count{0};
};

void ContactDirectory::fetchFriends(
    bool forceRefresh,
    std::function<void(std::expected<std::vector<protocol::BotFriend>, std::string>)> callback) {
    if (!forceRefresh && contacts.hasFriends()) {
        if (callback) {
            callback(contacts.friends());
        }
        return;
    }
    fetchFriendPage({std::move(callback), {}, {}}, {});
}

void ContactDirectory::fetchFriendPage(FriendPages pages, std::vector<std::uint8_t> cookie) {
    if (stop_.stop_requested()) return;
    dispatchTypedSso(
        session,
        "OidbSvcTrpcTcp.0xfd4_1",
        protocol::buildFetchFriendsOidb(13, 0, cookie),
        protocol::parseFetchFriendsOidb,
        [weak = weak_from_this(), pages = std::move(pages)](
            std::expected<protocol::FetchFriendsPage, std::string> page) mutable {
            auto directory = weak.lock();
            if (!directory) return;
            if (!page) {
                if (pages.callback) pages.callback(std::unexpected(page.error()));
                return;
            }
            pages.friends.insert(pages.friends.end(),
                std::make_move_iterator(page->friends.begin()), std::make_move_iterator(page->friends.end()));
            if (!page->categories.empty()) pages.categories = std::move(page->categories);
            ++pages.count;
            if (!page->isEnd && !page->nextCookie.empty() && pages.count < kMaxFriendPages) {
                directory->fetchFriendPage(std::move(pages), std::move(page->nextCookie));
                return;
            }
            directory->contacts.setFriends(pages.friends, std::move(pages.categories));
            if (pages.callback) pages.callback(std::move(pages.friends));
        });
}

void ContactDirectory::fetchGroups(
    bool forceRefresh,
    std::function<void(std::expected<std::vector<protocol::BotGroup>, std::string>)> callback) {
    if (!forceRefresh && contacts.hasGroups()) {
        if (callback) {
            callback(contacts.groups());
        }
        return;
    }

    dispatchTypedSso(
        session,
        "OidbSvcTrpcTcp.0xfe5_2",
        protocol::buildFetchGroupsOidb(),
        [weak = weak_from_this()](std::span<const std::uint8_t> data)
            -> std::expected<std::vector<protocol::BotGroup>, std::string> {
            auto parsed = protocol::parseFetchGroupsOidb(data);
            if (parsed.has_value()) {
                if (auto directory = weak.lock()) {
                    directory->contacts.setGroups(*parsed);
                }
            }
            return parsed;
        },
        std::move(callback));
}

struct ContactDirectory::MemberPages {
    std::uint64_t groupUin;
    std::function<void(std::expected<std::vector<protocol::BotGroupMember>, std::string>)> callback;
    std::vector<protocol::BotGroupMember> members;
    int count{0};
};

void ContactDirectory::fetchGroupMembers(
    std::uint64_t groupUin,
    bool forceRefresh,
    std::function<void(std::expected<std::vector<protocol::BotGroupMember>, std::string>)> callback) {
    if (!forceRefresh && contacts.hasGroupMembers(groupUin)) {
        if (callback) {
            callback(contacts.groupMembers(groupUin));
        }
        return;
    }
    fetchMemberPage({groupUin, std::move(callback), {}}, {});
}

void ContactDirectory::fetchMemberPage(MemberPages pages, std::vector<std::uint8_t> cookie) {
    if (stop_.stop_requested()) return;
    auto payload = protocol::buildFetchGroupMembersOidb(pages.groupUin, cookie);
    dispatchTypedSso(
        session,
        "OidbSvcTrpcTcp.0xfe7_3",
        std::move(payload),
        protocol::parseFetchGroupMembersOidb,
        [weak = weak_from_this(), pages = std::move(pages)](
            std::expected<protocol::FetchGroupMembersPage, std::string> page) mutable {
            auto directory = weak.lock();
            if (!directory) return;
            if (!page) {
                if (pages.callback) pages.callback(std::unexpected(page.error()));
                return;
            }
            pages.members.insert(pages.members.end(),
                std::make_move_iterator(page->members.begin()), std::make_move_iterator(page->members.end()));
            ++pages.count;
            if (!page->nextCookie.empty() && pages.count < kMaxGroupMemberPages) {
                directory->fetchMemberPage(std::move(pages), std::move(page->nextCookie));
                return;
            }
            directory->contacts.setGroupMembers(pages.groupUin, pages.members);
            if (pages.callback) pages.callback(std::move(pages.members));
        });
}

void ContactDirectory::fetchStranger(
    std::uint64_t userUin,
    std::function<void(std::expected<protocol::BotStranger, std::string>)> callback) {
    dispatchTypedSso(
        session,
        "OidbSvcTrpcTcp.0xfe1_2",
        protocol::buildFetchStrangerByUinOidb(userUin),
        [weak = weak_from_this()](std::span<const std::uint8_t> data)
            -> std::expected<protocol::BotStranger, std::string> {
            auto res = protocol::parseFetchStrangerOidb(data);
            if (res.has_value()) {
                if (auto directory = weak.lock()) {
                    directory->contacts.setStranger(*res);
                }
            }
            return res;
        },
        std::move(callback));
}

void ContactDirectory::loadSelfProfile(std::function<void(std::string nickname)> callback) {
    if (!session || session->uin() == 0) {
        if (callback) callback({});
        return;
    }
    if (auto prof = session->accountProfile(); prof && !prof->nickname.empty()) {
        if (callback) callback(prof->nickname);
        return;
    }
    if (!session->isOnline()) {
        if (callback) callback({});
        return;
    }
    const std::uint64_t uin = session->uin();
    std::weak_ptr<session::BotSession> weakSession = session;
    fetchStranger(uin, [weakSession, callback = std::move(callback)](auto res) {
        std::string nick;
        if (res.has_value() && !res->nickname.empty()) {
            nick = res->nickname;
            if (auto session = weakSession.lock()) {
                auto profile = session->accountProfile().value_or(session::AccountProfile{});
                profile.nickname = nick;
                if (res->age <= 255) {
                    profile.age = static_cast<std::uint8_t>(res->age);
                }
                session->setAccountProfile(std::move(profile));
            }
        }
        if (callback) callback(std::move(nick));
    });
}

}  // namespace deepsuki::qqnt::runtime::detail
