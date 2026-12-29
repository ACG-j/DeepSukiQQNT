module deepsuki.qqnt.protocol.group_fs;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.contact_fs_oidb_reply;
import deepsuki.qqnt.protocol.ftn_url;
import deepsuki.qqnt.protocol.group_fs_ack;
import deepsuki.qqnt.protocol.group_fs_request_ids;
import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using group_fs_request_ids::kApplicationId;
using group_fs_request_ids::kFileBusId;
using proto_fields::visitFields;

}  // namespace

std::vector<std::uint8_t> buildGroupFileUploadOidb(
    std::uint64_t groupUin,
    std::string_view folderId,
    std::string_view fileName,
    std::uint64_t fileSize,
    std::span<const std::uint8_t> sha1,
    std::span<const std::uint8_t> triSha1Bytes,
    std::span<const std::uint8_t> md5,
    std::uint32_t busId) {
    const std::uint32_t effectiveBusId = busId == 0 ? kFileBusId : busId;
    ProtoWriter body;
    body.nestedField(
        1,
        [&](ProtoWriter& req) {
            req.varintField(1, groupUin);
            req.varintField(2, kApplicationId);
            req.varintField(3, effectiveBusId);
            req.varintField(4, 6);
            req.stringField(5, folderId.empty() ? "/" : folderId);
            req.stringField(6, fileName);
            req.stringField(7, std::string("/") + std::string(fileName));
            req.varintField(8, fileSize);
            req.bytesField(9, sha1);
            req.bytesField(10, triSha1Bytes);
            req.bytesField(11, md5);
        },
        true);
    return encodeOidb(0x6d6, 0, body.data());
}

std::expected<GroupFsUploadTicket, std::string> parseGroupFileUploadOidb(std::span<const std::uint8_t> payload) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(payload, "OidbSvcTrpcTcp.0x6d6_0");
    if (!body.has_value()) {
        return std::unexpected(body.error());
    }
    const auto upload = contact_fs_oidb_reply::readLastLengthDelimitedField(*body, 1);
    GroupFsUploadTicket out;
    auto ack = group_fs_ack::readFileAck(upload);
    if (ack.code != 0) {
        return std::unexpected("group file upload rejected (" + std::to_string(ack.code) + "): " + ack.message);
    }
    visitFields(upload, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 4 && wt == 2) (void)reader.readString(out.uploadIp);
        else if (field == 7 && wt == 2) (void)reader.readString(out.fileId);
        else if (field == 8 && wt == 2) (void)reader.readBytesVec(out.fileKey);
        else if (field == 9 && wt == 2) (void)reader.readBytesVec(out.checkKey);
        else if (field == 10 && wt == 0) {
            bool exists = false;
            if (reader.readBool(exists)) out.exists = exists;
        } else if (field == 14 && wt == 0) (void)reader.readU32(out.uploadPort);
        else (void)reader.skipField(wt);
    });
    return out;
}

std::vector<std::uint8_t> buildGroupFileDownloadOidb(
    std::uint64_t groupUin,
    std::string_view fileId,
    std::uint32_t busId) {
    const std::uint32_t effectiveBusId = busId == 0 ? kFileBusId : busId;
    ProtoWriter body;
    body.nestedField(
        3,
        [&](ProtoWriter& req) {
            req.varintField(1, groupUin);
            req.varintField(2, kApplicationId);
            req.varintField(3, effectiveBusId);
            req.stringField(4, fileId);
        },
        true);
    return encodeOidb(0x6d6, 2, body.data());
}

std::expected<std::string, std::string> parseGroupFileDownloadOidb(
    std::span<const std::uint8_t> payload,
    std::string_view fileName) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(payload, "OidbSvcTrpcTcp.0x6d6_2");
    if (!body.has_value()) return std::unexpected(body.error());
    const auto download = contact_fs_oidb_reply::readLastLengthDelimitedField(*body, 3);
    auto ack = group_fs_ack::readFileAck(download);
    if (ack.code != 0) {
        return std::unexpected("group file download rejected (" + std::to_string(ack.code) + "): " + ack.message);
    }
    std::string dns;
    std::string httpsDns;
    std::vector<std::uint8_t> urlBytes;
    visitFields(download, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 5 && wt == 2) (void)reader.readString(dns);
        else if (field == 6 && wt == 2) (void)reader.readBytesVec(urlBytes);
        else if (field == 13 && wt == 2) (void)reader.readString(httpsDns);
        else (void)reader.skipField(wt);
    });
    const std::string host = !httpsDns.empty() ? httpsDns : dns;
    if (host.empty() || urlBytes.empty()) {
        return std::unexpected(std::string("group file download response has no URL"));
    }
    return ftn_url::formatFtnDownloadUrl(host, urlBytes, fileName);
}

std::vector<std::uint8_t> buildGroupFileFeedOidb(
    std::uint64_t groupUin,
    std::string_view fileId,
    std::uint32_t random,
    std::uint32_t busId) {
    const std::uint32_t effectiveBusId = busId == 0 ? kFileBusId : busId;
    ProtoWriter body;
    body.nestedField(
        5,
        [&](ProtoWriter& req) {
            req.varintField(1, groupUin);
            req.varintField(2, 2);
            req.nestedField(
                3,
                [&](ProtoWriter& info) {
                    info.varintField(1, effectiveBusId);
                    info.stringField(2, fileId);
                    info.varintField(3, random);
                    info.varintField(5, 1);
                },
                true);
        },
        true);
    return encodeOidb(0x6d9, 4, body.data());
}

}  // namespace deepsuki::qqnt::protocol
