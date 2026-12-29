module deepsuki.qqnt.protocol.group_fs;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.contact_fs_oidb_reply;
import deepsuki.qqnt.protocol.group_fs_ack;
import deepsuki.qqnt.protocol.group_fs_request_ids;
import deepsuki.qqnt.protocol.oidb;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoWriter;
using group_fs_request_ids::kApplicationId;
using group_fs_request_ids::kFileBusId;

}  // namespace

std::vector<std::uint8_t> buildGroupFileDeleteOidb(
    std::uint64_t groupUin,
    std::string_view fileId,
    std::uint32_t busId) {
    const std::uint32_t effectiveBusId = busId == 0 ? kFileBusId : busId;
    ProtoWriter body;
    body.nestedField(
        4,
        [&](ProtoWriter& req) {
            req.varintField(1, groupUin);
            req.varintField(2, kApplicationId);
            req.varintField(3, effectiveBusId);
            req.stringField(5, fileId);
        },
        true);
    return encodeOidb(0x6d6, 3, body.data());
}

std::vector<std::uint8_t> buildGroupFileMoveOidb(
    std::uint64_t groupUin,
    std::string_view fileId,
    std::string_view parentFolderId,
    std::string_view destFolderId,
    std::uint32_t busId) {
    const std::uint32_t effectiveBusId = busId == 0 ? kFileBusId : busId;
    ProtoWriter body;
    body.nestedField(
        6,
        [&](ProtoWriter& req) {
            req.varintField(1, groupUin);
            req.varintField(2, kApplicationId);
            req.varintField(3, effectiveBusId);
            req.stringField(4, fileId);
            req.stringField(5, parentFolderId);
            req.stringField(6, destFolderId);
        },
        true);
    return encodeOidb(0x6d6, 5, body.data());
}

std::vector<std::uint8_t> buildGroupFileRenameOidb(
    std::uint64_t groupUin,
    std::string_view fileId,
    std::string_view parentFolderId,
    std::string_view newFileName,
    std::uint32_t busId) {
    // Verified against Lagrange.Core Oidb_0x6D6.cs RenameFileReqBody (field 5)
    const std::uint32_t effectiveBusId = busId == 0 ? kFileBusId : busId;
    ProtoWriter body;
    body.nestedField(
        5,
        [&](ProtoWriter& req) {
            req.varintField(1, groupUin);
            req.varintField(2, kApplicationId);
            req.varintField(3, effectiveBusId);
            req.stringField(4, fileId);
            req.stringField(5, parentFolderId.empty() ? "/" : parentFolderId);
            req.stringField(6, newFileName);
        },
        true);
    return encodeOidb(0x6d6, 4, body.data());
}

std::vector<std::uint8_t> buildGroupFilePersistOidb(
    std::uint64_t groupUin,
    std::string_view fileId,
    std::uint32_t busId) {
    // Verified against acidify commit e3c80baeacb403d7c16506c43fabdb477c182596 (0x6d9_0)
    const std::uint32_t effectiveBusId = busId == 0 ? kFileBusId : busId;
    ProtoWriter body;
    body.nestedField(
        1,
        [&](ProtoWriter& req) {
            req.varintField(1, groupUin);
            req.varintField(3, effectiveBusId);
            req.stringField(4, fileId);
        },
        true);
    return encodeOidb(0x6d9, 0, body.data());
}

std::vector<std::uint8_t> buildGroupFolderCreateOidb(
    std::uint64_t groupUin,
    std::string_view parentFolderId,
    std::string_view name) {
    ProtoWriter body;
    body.nestedField(
        1,
        [&](ProtoWriter& req) {
            req.varintField(1, groupUin);
            req.varintField(2, kApplicationId);
            req.stringField(3, parentFolderId.empty() ? "/" : parentFolderId);
            req.stringField(4, name);
        },
        true);
    return encodeOidb(0x6d7, 0, body.data());
}

std::vector<std::uint8_t> buildGroupFolderDeleteOidb(std::uint64_t groupUin, std::string_view folderId) {
    ProtoWriter body;
    body.nestedField(
        2,
        [&](ProtoWriter& req) {
            req.varintField(1, groupUin);
            req.varintField(2, kApplicationId);
            req.stringField(3, folderId);
        },
        true);
    return encodeOidb(0x6d7, 1, body.data());
}

std::vector<std::uint8_t> buildGroupFolderRenameOidb(
    std::uint64_t groupUin,
    std::string_view folderId,
    std::string_view newName) {
    ProtoWriter body;
    body.nestedField(
        3,
        [&](ProtoWriter& req) {
            req.varintField(1, groupUin);
            req.varintField(2, kApplicationId);
            req.stringField(3, folderId);
            req.stringField(4, newName);
        },
        true);
    return encodeOidb(0x6d7, 2, body.data());
}

std::expected<void, std::string> parseGroupFsAck(
    std::span<const std::uint8_t> payload,
    std::uint32_t responseField,
    std::string_view label) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(payload, label);
    if (!body.has_value()) return std::unexpected(body.error());
    const auto inner = contact_fs_oidb_reply::readLastLengthDelimitedField(*body, responseField);
    auto ack = group_fs_ack::readFileAck(inner);
    if (ack.code != 0) {
        return std::unexpected(std::string(label) + " rejected (" + std::to_string(ack.code) + "): " + ack.message);
    }
    return {};
}

}  // namespace deepsuki::qqnt::protocol
