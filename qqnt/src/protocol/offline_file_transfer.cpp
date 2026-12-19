module deepsuki.qqnt.protocol.group_fs;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.contact_fs_oidb_reply;
import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using proto_fields::visitFields;

}  // namespace

std::vector<std::uint8_t> buildOfflineFileUploadOidb(
    std::string_view senderUid,
    std::string_view receiverUid,
    std::string_view fileName,
    std::uint32_t fileSize,
    std::span<const std::uint8_t> md5,
    std::span<const std::uint8_t> md5_10m,
    std::span<const std::uint8_t> sha1,
    std::span<const std::uint8_t> triSha1Bytes) {
    ProtoWriter body;
    body.varintField(1, 1700);
    body.varintField(2, 0);
    body.nestedField(
        19,
        [&](ProtoWriter& upload) {
            upload.stringField(10, senderUid);
            upload.stringField(20, receiverUid);
            upload.varintField(30, fileSize);
            upload.stringField(40, fileName);
            upload.bytesField(50, md5_10m);
            upload.bytesField(60, sha1);
            upload.stringField(70, std::string("/") + std::string(fileName));
            upload.bytesField(110, md5);
            upload.bytesField(120, triSha1Bytes);
        },
        true);
    body.varintField(101, 3);
    body.varintField(102, 1);
    body.varintField(200, 1);
    return encodeOidb(0xe37, 1700, body.data());
}

std::expected<OfflineUploadTicket, std::string> parseOfflineFileUploadOidb(std::span<const std::uint8_t> payload) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(payload, "OidbSvcTrpcTcp.0xe37_1700");
    if (!body.has_value()) return std::unexpected(body.error());
    const auto upload = contact_fs_oidb_reply::readLastLengthDelimitedField(*body, 19);
    OfflineUploadTicket out;
    std::int32_t code = 0;
    std::string message;
    std::string ip;
    std::uint32_t port = 80;
    visitFields(upload, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 10 && wt == 0) (void)reader.readI32(code);
        else if (field == 20 && wt == 2) (void)reader.readString(message);
        else if (field == 60 && wt == 2) (void)reader.readString(ip);
        else if (field == 80 && wt == 0) (void)reader.readU32(port);
        else if (field == 90 && wt == 2) (void)reader.readString(out.uuid);
        else if (field == 100 && wt == 2) (void)reader.readBytesVec(out.uploadKey);
        else if (field == 110 && wt == 0) {
            bool exists = false;
            if (reader.readBool(exists)) out.exists = exists;
        } else if (field == 200 && wt == 2) (void)reader.readString(out.crcMedia);
        else (void)reader.skipField(wt);
    });
    if (code != 0) {
        return std::unexpected("offline file upload rejected (" + std::to_string(code) + "): " + message);
    }
    if (!ip.empty()) {
        out.uploadUrls.push_back("http://" + ip + ":" + std::to_string(port) + "/");
    }
    return out;
}

std::vector<std::uint8_t> buildPrivateFileMessage(
    std::uint64_t peerUin,
    std::string_view peerUid,
    std::string_view fileName,
    std::string_view fileUuid,
    std::string_view crcMedia,
    std::span<const std::uint8_t> md5_10m,
    std::uint64_t fileSize,
    std::uint64_t clientSequence,
    std::uint32_t random,
    std::uint32_t expireTime) {
    ProtoWriter extra;
    extra.nestedField(
        1,
        [&](ProtoWriter& file) {
            file.varintField(1, 0);
            file.stringField(3, fileUuid);
            file.bytesField(4, md5_10m);
            file.stringField(5, fileName);
            file.varintField(6, fileSize);
            file.varintField(9, 1);
            file.varintField(50, 0);
            file.varintField(55, expireTime);
            file.stringField(57, crcMedia);
        },
        true);
    ProtoWriter req;
    req.nestedField(
        1,
        [&](ProtoWriter& routing) {
            routing.nestedField(
                15,
                [&](ProtoWriter& trans) {
                    trans.varintField(1, peerUin);
                    trans.varintField(2, 4);
                    trans.stringField(8, peerUid);
                },
                true);
        },
        true);
    req.nestedField(
        2,
        [](ProtoWriter& content) {
            content.varintField(1, 1);
            content.varintField(2, 0);
            content.varintField(3, 0);
            content.varintField(4, 0);
        },
        true);
    req.nestedField(
        3,
        [&](ProtoWriter& body) { body.bytesField(2, extra.data()); },
        true);
    req.varintField(4, clientSequence);
    req.varintField(5, random);
    return req.take();
}

}  // namespace deepsuki::qqnt::protocol
