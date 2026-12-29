module;
#include <cstdint>
#include <string>
#include <variant>

export module deepsuki.qqnt.protocol.push_events;
import deepsuki.qqnt.protocol.message_types;

export namespace deepsuki::qqnt::protocol {

struct FriendRecallNotice {
    std::uint64_t fromUin{0};
    std::string fromUid;
    std::uint64_t toUin{0};
    std::string toUid;
    std::uint64_t sequence{0};
    std::uint64_t timestamp{0};
    std::uint32_t random{0};
    std::uint64_t messageUid{0};
    std::string tip;
};

struct GroupRecallNotice {
    std::uint64_t groupUin{0};
    std::uint64_t operatorUin{0};
    std::string operatorUid;
    std::uint64_t authorUin{0};
    std::string authorUid;
    std::uint64_t sequence{0};
    std::uint64_t timestamp{0};
    std::uint32_t random{0};
    std::string tip;
};

struct GroupNudgeNotice {
    std::uint64_t groupUin{0};
    std::uint64_t operatorUin{0};
    std::string operatorUid;
    std::uint64_t targetUin{0};
    std::string targetUid;
    std::string action;
    std::string suffix;
};

struct FriendNudgeNotice {
    std::uint64_t operatorUin{0};
    std::uint64_t targetUin{0};
    std::string action;
    std::string suffix;
};

struct GroupReactionNotice {
    std::uint64_t groupUin{0};
    std::uint64_t sequence{0};
    std::uint64_t operatorUin{0};
    std::string operatorUid;
    std::string code;
    bool isAdd{true};
    std::uint32_t count{0};
};

struct GroupMemberChangeNotice {
    std::uint64_t groupUin{0};
    std::uint64_t memberUin{0};
    std::string memberUid;
    std::uint64_t operatorUin{0};
    std::string operatorUid;
    bool isIncrease{true};
    std::uint32_t subType{0};
};

struct GroupMuteNotice {
    std::uint64_t groupUin{0};
    std::uint64_t operatorUin{0};
    std::string operatorUid;
    std::uint64_t targetUin{0};
    std::string targetUid;
    std::uint32_t duration{0};
};

struct GroupAdminNotice {
    std::uint64_t groupUin{0};
    std::uint64_t targetUin{0};
    std::string targetUid;
    bool isSet{true};
};

struct FriendRequestNotice {
    std::uint64_t sourceUin{0};
    std::string sourceUid;
    std::string message;
    std::string source;
};

struct GroupJoinRequestNotice {
    std::uint64_t groupUin{0};
    std::uint64_t targetUin{0};
    std::string targetUid;
    std::uint64_t invitorUin{0};
    std::string invitorUid;
    std::string comment;
};

struct GroupInviteNotice {
    std::uint64_t groupUin{0};
    std::uint64_t invitorUin{0};
    std::string invitorUid;
    std::uint64_t targetUin{0};
    std::string targetUid;
};

struct PttTransNotice {
    std::uint64_t msgId{0};
    std::string text;
};

using PushEvent = std::variant<
    BotMessage,
    FriendRecallNotice,
    GroupRecallNotice,
    GroupNudgeNotice,
    FriendNudgeNotice,
    GroupReactionNotice,
    GroupMemberChangeNotice,
    GroupMuteNotice,
    GroupAdminNotice,
    FriendRequestNotice,
    GroupJoinRequestNotice,
    GroupInviteNotice,
    PttTransNotice>;

}  // namespace deepsuki::qqnt::protocol
