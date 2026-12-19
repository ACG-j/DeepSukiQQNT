#include "deepsuki/qqnt/protocol/rich_media.hpp"

#include "deepsuki/qqnt/protocol/system_services.hpp"

#include <array>
#include <sstream>
#include "deepsuki/qqnt/codec/mini_proto.hpp"
#include "../util/saturating_u32.hpp"

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoWriter;

constexpr std::array<std::uint8_t, 33> kPicReserveC2C = {
    0x08, 0x00, 0x18, 0x00, 0x20, 0x00, 0x42, 0x00, 0x50, 0x00, 0x62, 0x00, 0x92, 0x01, 0x00,
    0x9A, 0x01, 0x00, 0xA2, 0x01, 0x0C, 0x08, 0x00, 0x12, 0x00, 0x18, 0x00, 0x20, 0x00, 0x28, 0x00, 0x3A, 0x00};
constexpr std::array<std::uint8_t, 33> kPicReserveGroup = {
    0x08, 0x00, 0x18, 0x00, 0x20, 0x00, 0x4A, 0x00, 0x50, 0x00, 0x62, 0x00, 0x92, 0x01, 0x00,
    0x9A, 0x01, 0x00, 0xAA, 0x01, 0x0C, 0x08, 0x00, 0x12, 0x00, 0x18, 0x00, 0x20, 0x00, 0x28, 0x00, 0x3A, 0x00};
constexpr std::array<std::uint8_t, 4> kPttReserve = {0x08, 0x00, 0x38, 0x00};
constexpr std::array<std::uint8_t, 14> kPttFlagsC2C = {
    0x9A, 0x01, 0x0B, 0xAA, 0x03, 0x08, 0x08, 0x04, 0x12, 0x04, 0x00, 0x00, 0x00, 0x00};
constexpr std::array<std::uint8_t, 10> kPttFlagsGroup = {0x9A, 0x01, 0x07, 0xAA, 0x03, 0x04, 0x08, 0x08, 0x12, 0x00};
constexpr std::array<std::uint8_t, 3> kVideoReserve = {0x80, 0x01, 0x00};

std::vector<std::uint8_t> picReserve(bool isGroup, std::uint32_t subType) {
    auto bytes = isGroup ? std::vector<std::uint8_t>(kPicReserveGroup.begin(), kPicReserveGroup.end())
                         : std::vector<std::uint8_t>(kPicReserveC2C.begin(), kPicReserveC2C.end());
    if (bytes.size() > 1 && subType < 128) {
        bytes[1] = static_cast<std::uint8_t>(subType);
    }
    return bytes;
}

void writeFileInfo(ProtoWriter& info, const RichMediaFile& file) {
    info.varintField(1, deepsuki::qqnt::detail::saturatingU32(file.bytes.size()));
    info.stringField(2, file.md5Hex);
    info.stringField(3, file.sha1Hex);
    info.stringField(4, file.fileName);
    info.nestedField(
        5,
        [&](ProtoWriter& type) {
            type.varintField(1, file.typeCode);
            if (file.picFormat != 0) {
                type.varintField(2, file.picFormat);
            }
            if (file.typeCode == 3) {
                type.varintField(4, 1);
            }
        },
        true);
    info.varintFieldIfNonZero(6, file.width);
    info.varintFieldIfNonZero(7, file.height);
    info.varintFieldIfNonZero(8, file.durationSeconds);
    if (file.typeCode == 1) {
        info.varintField(9, 1);
    }
}

void writeScene(ProtoWriter& head, RichMediaKind kind, bool isGroup, std::uint64_t groupUin, std::string_view targetUid, std::uint32_t command) {
    head.nestedField(
        1,
        [&](ProtoWriter& common) {
            common.varintField(1, 1);
            common.varintField(2, command);
        },
        true);
    head.nestedField(
        2,
        [&](ProtoWriter& scene) {
            scene.varintField(101, 2);
            scene.varintField(102, static_cast<std::uint32_t>(kind));
            if (isGroup) {
                scene.varintField(200, 2);
                scene.nestedField(
                    202,
                    [&](ProtoWriter& group) { group.varintField(1, groupUin); },
                    true);
            } else {
                scene.varintField(200, 1);
                scene.nestedField(
                    201,
                    [&](ProtoWriter& c2c) {
                        c2c.varintField(1, 2);
                        c2c.stringField(2, targetUid);
                    },
                    true);
            }
        },
        true);
    head.nestedField(
        3,
        [](ProtoWriter& client) { client.varintField(1, 2); },
        true);
}

void writeExt(ProtoWriter& ext, RichMediaKind kind, bool isGroup, std::uint32_t subType, std::string_view summary) {
    if (kind == RichMediaKind::Image) {
        const auto reserve = picReserve(isGroup, subType);
        ext.nestedField(
            1,
            [&](ProtoWriter& pic) {
                pic.varintField(1, subType);
                if (!summary.empty()) {
                    pic.stringField(2, summary);
                }
                pic.bytesField(isGroup ? 12 : 11, reserve);
            },
            true);
        ext.nestedField(
            2,
            [](ProtoWriter& video) { video.bytesField(3, {}); },
            true);
        ext.nestedField(
            3,
            [](ProtoWriter& ptt) {
                ptt.messageField(5, {});
                ptt.messageField(12, {});
                ptt.messageField(13, {});
            },
            true);
    } else if (kind == RichMediaKind::Record) {
        ext.nestedField(
            1,
            [](ProtoWriter& pic) { pic.stringFieldAlways(2, ""); },
            true);
        ext.nestedField(
            2,
            [](ProtoWriter& video) { video.messageField(3, {}); },
            true);
        ext.nestedField(
            3,
            [&](ProtoWriter& ptt) {
                if (isGroup) {
                    ptt.messageField(5, {});
                    ptt.bytesField(12, kPttReserve);
                    ptt.bytesField(13, kPttFlagsGroup);
                } else {
                    ptt.bytesField(5, kPttReserve);
                    ptt.messageField(12, {});
                    ptt.bytesField(13, kPttFlagsC2C);
                }
            },
            true);
    } else {
        ext.nestedField(
            1,
            [](ProtoWriter& pic) {
                pic.varintField(1, 0);
                pic.stringFieldAlways(2, "");
            },
            true);
        ext.nestedField(
            2,
            [](ProtoWriter& video) { video.bytesField(3, kVideoReserve); },
            true);
        ext.nestedField(
            3,
            [](ProtoWriter& ptt) {
                ptt.messageField(5, {});
                ptt.messageField(12, {});
                ptt.messageField(13, {});
            },
            true);
    }
}

} // namespace

std::string oidbTrpcCommand(std::uint32_t command, std::uint32_t service) {
    std::ostringstream os;
    os << "OidbSvcTrpcTcp.0x" << std::hex << command << "_" << std::dec << service;
    return os.str();
}

std::uint32_t richUploadCommand(RichMediaKind kind, bool isGroup) noexcept {
    switch (kind) {
        case RichMediaKind::Image: return isGroup ? 0x11c4U : 0x11c5U;
        case RichMediaKind::Record: return isGroup ? 0x126eU : 0x126dU;
        case RichMediaKind::Video: return isGroup ? 0x11eaU : 0x11e9U;
    }
    return 0;
}

std::uint32_t richDownloadCommand(RichMediaKind kind, bool isGroup) noexcept {
    return richUploadCommand(kind, isGroup);
}

std::vector<std::uint8_t> buildRichUploadOidb(
    RichMediaKind kind,
    bool isGroup,
    std::uint64_t groupUin,
    std::string_view targetUid,
    const RichMediaFile& file,
    const RichMediaFile* thumbnail,
    std::uint32_t subType,
    std::string_view summary,
    std::uint64_t clientRandom) {
    ProtoWriter body;
    body.nestedField(
        1,
        [&](ProtoWriter& head) { writeScene(head, kind, isGroup, groupUin, targetUid, 100); },
        true);
    body.nestedField(
        2,
        [&](ProtoWriter& upload) {
            upload.nestedField(
                1,
                [&](ProtoWriter& info) {
                    info.nestedField(1, [&](ProtoWriter& fi) { writeFileInfo(fi, file); }, true);
                    info.varintField(2, 0);
                },
                true);
            if (thumbnail != nullptr) {
                upload.nestedField(
                    1,
                    [&](ProtoWriter& info) {
                        info.nestedField(1, [&](ProtoWriter& fi) { writeFileInfo(fi, *thumbnail); }, true);
                        info.varintField(2, 100);
                    },
                    true);
            }
            upload.boolField(2, true);
            upload.boolField(3, false);
            upload.varintField(4, clientRandom);
            upload.varintField(5, isGroup ? 2U : 1U);
            upload.nestedField(
                6,
                [&](ProtoWriter& ext) { writeExt(ext, kind, isGroup, subType, summary); },
                true);
            upload.varintField(7, 10);
            upload.boolField(8, false);
        },
        true);
    return encodeOidb(richUploadCommand(kind, isGroup), 100, body.data());
}

std::vector<std::uint8_t> buildRichDownloadOidb(
    RichMediaKind kind,
    bool isGroup,
    std::uint64_t groupUin,
    std::string_view selfUid,
    std::span<const std::uint8_t> indexNode) {
    ProtoWriter body;
    body.nestedField(
        1,
        [&](ProtoWriter& head) { writeScene(head, kind, isGroup, groupUin, selfUid, 200); },
        true);
    body.nestedField(
        3,
        [&](ProtoWriter& download) {
            download.bytesField(1, indexNode);
            download.nestedField(2, [&](ProtoWriter& ext) {
                // The image download request carries an empty VideoDownloadExt.
                if (kind == RichMediaKind::Image) {
                    ext.nestedField(2, [](ProtoWriter&) {}, true);
                }
            }, true);
        },
        true);
    // The OIDB envelope uses the UID form of the rich-media service.
    return encodeOidb(richDownloadCommand(kind, isGroup), 200, body.data(), 1);
}

std::vector<std::uint8_t> buildFetchRKeyOidb() {
    ProtoWriter body;
    body.nestedField(
        1,
        [](ProtoWriter& head) {
            head.nestedField(
                1,
                [](ProtoWriter& common) {
                    common.varintField(1, 1);
                    common.varintField(2, 202);
                },
                true);
            head.nestedField(
                2,
                [](ProtoWriter& scene) {
                    scene.varintField(101, 2);
                    scene.varintField(102, 1);
                    scene.varintField(200, 0);
                },
                true);
            head.nestedField(
                3,
                [](ProtoWriter& client) { client.varintField(1, 2); },
                true);
        },
        true);
    body.nestedField(
        4,
        [](ProtoWriter& rkey) {
            rkey.varintField(1, 10);
            rkey.varintField(1, 20);
            rkey.varintField(1, 2);
        },
        true);
    return encodeOidb(0x9067, 202, body.data());
}

} // namespace deepsuki::qqnt::protocol
