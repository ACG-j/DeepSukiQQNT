module;
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

export module deepsuki.qqnt.protocol.message_types;

export namespace deepsuki::qqnt::protocol {

enum class ChatType : std::uint8_t {
    Private = 0,
    Group = 1,
    Temp = 2,
};

enum class SegmentKind : std::uint8_t {
    Text = 0,
    Mention,
    Face,
    Reply,
    Image,
    Record,
    Video,
    File,
    MarketFace,
    LightApp,
    Forward,
    Poke,
    Raw,
    Dice,
    Rps,
};

struct MessageSegment;

struct ForwardNode {
    std::uint64_t uin{0};
    std::string uid;
    std::string name;
    std::uint64_t time{0};
    std::vector<MessageSegment> content;
    std::optional<std::int64_t> sourceMessageId;
};

struct MessageSegment {
    SegmentKind kind{SegmentKind::Text};
    std::string text;

    // Mention
    std::uint64_t targetUin{0};
    std::string targetUid;
    bool mentionAll{false};

    // Face
    std::uint32_t faceId{0};
    bool isLargeFace{false};
    bool isEmojiFace{false};
    std::string summary;

    // Reply
    std::uint64_t replySeq{0};
    std::uint64_t replyClientSeq{0};
    std::uint64_t replySenderUin{0};
    std::string replySenderUid;
    std::uint64_t replyTime{0};
    std::uint64_t replyMsgUid{0};
    std::string replyPreview;

    // Rich Media / MarketFace / LightApp
    std::string fileId;
    std::string fileName;
    std::string fileMd5;
    std::string fileSha1;
    std::string fileHash;
    std::string url;
    std::uint64_t fileSize{0};
    std::uint32_t width{0};
    std::uint32_t height{0};
    std::uint32_t duration{0};
    std::uint32_t subType{0};
    std::uint32_t busiType{0};
    bool isFlash{false};
    std::uint32_t storeId{0};
    std::uint32_t packageId{0};
    std::uint32_t keyId{0};
    std::string key;
    std::string appPayload;
    std::string coverRef;
    std::vector<std::uint8_t> ntv2IndexNode;  // Original download descriptor, separate from display metadata.
    std::vector<std::uint8_t> rawElem;
    std::vector<std::vector<std::uint8_t>> preparedElems;
    std::vector<std::uint8_t> preparedRichText;

    std::vector<ForwardNode> forwardNodes;

    static MessageSegment makeText(std::string value) {
        MessageSegment seg;
        seg.kind = SegmentKind::Text;
        seg.text = std::move(value);
        return seg;
    }

    static MessageSegment makeMention(std::uint64_t uin, std::string uid = {}, std::string display = {}) {
        MessageSegment seg;
        seg.kind = SegmentKind::Mention;
        seg.targetUin = uin;
        seg.targetUid = std::move(uid);
        seg.text = std::move(display);
        seg.mentionAll = (uin == 0);
        return seg;
    }

    static MessageSegment makeMentionAll(std::string display = "@全体成员") {
        MessageSegment seg;
        seg.kind = SegmentKind::Mention;
        seg.targetUin = 0;
        seg.mentionAll = true;
        seg.text = std::move(display);
        return seg;
    }

    static MessageSegment makeFace(std::uint32_t id, bool large = false, bool emoji = false, std::string faceSummary = {}) {
        MessageSegment seg;
        seg.kind = SegmentKind::Face;
        seg.faceId = id;
        seg.isLargeFace = large;
        seg.isEmojiFace = emoji;
        seg.summary = std::move(faceSummary);
        return seg;
    }

    static MessageSegment makeReply(
        std::uint64_t seq,
        std::uint64_t senderUin,
        std::string senderUid = {},
        std::uint64_t time = 0,
        std::uint64_t msgUid = 0,
        std::string preview = {}) {
        MessageSegment seg;
        seg.kind = SegmentKind::Reply;
        seg.replySeq = seq;
        seg.replySenderUin = senderUin;
        seg.replySenderUid = std::move(senderUid);
        seg.replyTime = time;
        seg.replyMsgUid = msgUid;
        seg.replyPreview = std::move(preview);
        return seg;
    }

    static MessageSegment makeLightApp(std::string jsonPayload) {
        MessageSegment seg;
        seg.kind = SegmentKind::LightApp;
        seg.appPayload = std::move(jsonPayload);
        return seg;
    }

    static MessageSegment makeDice(std::uint32_t result = 0) {
        MessageSegment seg;
        seg.kind = SegmentKind::Dice;
        seg.faceId = 358;
        seg.subType = result;
        seg.summary = "/骰子";
        return seg;
    }

    static MessageSegment makeRps(std::uint32_t result = 0) {
        MessageSegment seg;
        seg.kind = SegmentKind::Rps;
        seg.faceId = 359;
        seg.subType = result;
        seg.summary = "/包剪锤";
        return seg;
    }

    static MessageSegment makeImageRef(
        std::string fileRef,
        std::string urlValue = {},
        std::string md5 = {},
        std::uint64_t size = 0,
        std::uint32_t imgWidth = 0,
        std::uint32_t imgHeight = 0) {
        MessageSegment seg;
        seg.kind = SegmentKind::Image;
        seg.fileId = std::move(fileRef);
        seg.url = std::move(urlValue);
        seg.fileMd5 = std::move(md5);
        seg.fileSize = size;
        seg.width = imgWidth;
        seg.height = imgHeight;
        return seg;
    }
};

struct BotMessage {
    ChatType chatType{ChatType::Group};
    std::uint64_t peerUin{0};
    std::string peerUid;
    std::uint64_t senderUin{0};
    std::string senderUid;
    std::string senderName;
    std::string senderCard;
    std::string groupName;
    std::uint64_t receiverUin{0};
    std::string receiverUid;

    std::uint64_t sequence{0};
    std::uint64_t clientSequence{0};
    std::uint32_t random{0};
    std::uint64_t timestamp{0};
    std::uint64_t messageUid{0};
    std::uint32_t contentType{0};
    std::uint32_t subType{0};
    bool isOutgoing{false};

    std::vector<MessageSegment> segments;
};

struct SendMessageResult {
    std::int32_t result{0};
    std::string errorMessage;
    std::uint64_t sequence{0};
    std::uint64_t clientSequence{0};
    std::uint32_t random{0};
    std::uint64_t timestamp{0};
    std::uint32_t messageInfoFlag{0};
};

}  // namespace deepsuki::qqnt::protocol
