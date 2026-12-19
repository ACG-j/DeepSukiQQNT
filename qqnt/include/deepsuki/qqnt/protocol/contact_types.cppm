module;
#include <cstdint>
#include <string>

export module deepsuki.qqnt.protocol.contact_types;

export namespace deepsuki::qqnt::protocol {

enum class BotGender : std::uint8_t {
    Unknown = 0,
    Male = 1,
    Female = 2,
};

enum class GroupMemberPermission : std::uint8_t {
    Member = 0,
    Owner = 1,
    Admin = 2,
};

struct BotFriendCategory {
    std::int32_t id{0};
    std::string name;
    std::int32_t memberCount{0};
    std::int32_t sortId{0};
};

struct BotFriend {
    std::uint64_t uin{0};
    std::string uid;
    std::string qid;
    std::string nickname;
    std::string remark;
    std::string signature;
    BotGender gender{BotGender::Unknown};
    std::uint32_t age{0};
    std::int32_t categoryId{0};
};

struct BotGroup {
    std::uint64_t groupUin{0};
    std::string groupName;
    std::string remark;
    std::string ownerUid;
    std::string description;
    std::string question;
    std::string announcement;
    std::uint32_t memberCount{0};
    std::uint32_t maxMemberCount{0};
    std::uint64_t createdTime{0};
    std::uint64_t lastSpeakTime{0};
    std::uint64_t latestMessageSeq{0};
};

struct BotGroupMember {
    std::uint64_t groupUin{0};
    std::uint64_t uin{0};
    std::string uid;
    std::string nickname;
    std::string card;
    std::uint32_t level{0};
    std::string specialTitle;
    GroupMemberPermission permission{GroupMemberPermission::Member};
    std::uint64_t joinTime{0};
    std::uint64_t lastMsgTime{0};
    std::uint64_t shutUpTimestamp{0};
};

struct BotStranger {
    std::uint64_t uin{0};
    std::string uid;
    std::string qid;
    std::string nickname;
    std::string remark;
    std::string signature;
    BotGender gender{BotGender::Unknown};
    std::uint32_t age{0};
    std::uint32_t level{0};
    std::string country;
    std::string province;
    std::string city;
};

struct BotGroupExtra {
    std::uint64_t groupUin{0};
    std::uint64_t latestMessageSeq{0};
    std::uint64_t lastMessageTime{0};
    std::uint32_t memberCount{0};
    std::uint32_t maxMemberCount{0};
    std::string groupName;
    std::string announcement;
    std::uint64_t ownerUin{0};
    std::uint64_t createdTime{0};
};

struct BotFriendRequest {
    std::uint64_t initiatorUin{0};
    std::string initiatorUid;
    std::uint64_t targetUin{0};
    std::string targetUid;
    std::string message;
    std::string source;
    std::uint64_t timestamp{0};
    std::uint32_t state{0};
    bool isFiltered{false};
};

enum class GroupNotificationOperate : std::uint64_t {
    Accept = 1,
    Reject = 2,
    Ignore = 3,
};

enum class BotGroupNotificationKind : std::uint8_t {
    Unknown = 0,
    JoinRequest = 1,
    InviteSelf = 2,
    InviteOther = 3,
    AdminSet = 4,
    AdminUnset = 5,
    Kick = 6,
    Quit = 7,
    Transfer = 8,
};

struct BotGroupNotification {
    std::uint64_t sequence{0};
    BotGroupNotificationKind kind{BotGroupNotificationKind::Unknown};
    std::uint32_t subType{0};
    std::uint64_t groupUin{0};
    std::string groupName;
    std::uint64_t initiatorUin{0};
    std::string initiatorUid;
    std::uint64_t targetUin{0};
    std::string targetUid;
    std::uint64_t operatorUin{0};
    std::string operatorUid;
    std::string comment;
    std::uint32_t state{0};
    bool isFiltered{false};
};

}  // namespace deepsuki::qqnt::protocol
