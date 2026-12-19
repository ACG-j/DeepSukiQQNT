module deepsuki.qqnt.protocol.group_fs;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.contact_fs_oidb_reply;
import deepsuki.qqnt.protocol.group_fs_ack;
import deepsuki.qqnt.protocol.group_fs_request_ids;
import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using group_fs_request_ids::kApplicationId;
using proto_fields::visitFields;

GroupFsEntry decodeGroupFsFileEntry(std::span<const std::uint8_t> body) {
    GroupFsEntry entry;
    visitFields(body, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == 2) (void)reader.readString(entry.id);
        else if (field == 2 && wt == 2) (void)reader.readString(entry.name);
        else if (field == 3 && wt == 0) (void)reader.readU64(entry.size);
        else if (field == 4 && wt == 0) (void)reader.readU32(entry.busId);
        else if (field == 6 && wt == 0) (void)reader.readU32(entry.uploadTime);
        else if (field == 8 && wt == 0) (void)reader.readU32(entry.modifyTime);
        else if (field == 9 && wt == 0) (void)reader.readU32(entry.downloadTimes);
        else if (field == 15 && wt == 0) (void)reader.readU64(entry.uploaderUin);
        else if (field == 16 && wt == 2) (void)reader.readString(entry.parentId);
        else (void)reader.skipField(wt);
    });
    return entry;
}

GroupFsEntry decodeGroupFsFolderEntry(std::span<const std::uint8_t> body) {
    GroupFsEntry entry;
    entry.folder = true;
    visitFields(body, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == 2) (void)reader.readString(entry.id);
        else if (field == 2 && wt == 2) (void)reader.readString(entry.parentId);
        else if (field == 3 && wt == 2) (void)reader.readString(entry.name);
        else if (field == 4 && wt == 0) (void)reader.readU32(entry.uploadTime);
        else if (field == 5 && wt == 0) (void)reader.readU32(entry.modifyTime);
        else if (field == 6 && wt == 0) (void)reader.readU64(entry.uploaderUin);
        else (void)reader.skipField(wt);
    });
    return entry;
}

}  // namespace

std::vector<std::uint8_t> buildGroupFileListOidb(
    std::uint64_t groupUin,
    std::string_view folderId,
    std::uint32_t startIndex,
    std::uint32_t count) {
    ProtoWriter body;
    body.nestedField(
        2,
        [&](ProtoWriter& req) {
            req.varintField(1, groupUin);
            req.varintField(2, kApplicationId);
            req.stringField(3, folderId.empty() ? "/" : folderId);
            req.varintField(5, count == 0 ? 50U : count);
            req.varintField(9, 1);
            req.varintField(13, startIndex);
            req.varintField(17, 2);
        },
        true);
    return encodeOidb(0x6d8, 1, body.data(), 1);
}

std::expected<GroupFsList, std::string> parseGroupFileListOidb(std::span<const std::uint8_t> payload) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(payload, "OidbSvcTrpcTcp.0x6d8_1");
    if (!body.has_value()) return std::unexpected(body.error());
    const auto list = contact_fs_oidb_reply::readLastLengthDelimitedField(*body, 2);
    auto ack = group_fs_ack::readFileAck(list);
    if (ack.code != 0) {
        return std::unexpected("group file list rejected (" + std::to_string(ack.code) + "): " + ack.message);
    }
    GroupFsList out;
    visitFields(list, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 4 && wt == 0) {
            bool end = false;
            if (reader.readBool(end)) out.end = end;
        } else if (field == 5 && wt == 2) {
            std::span<const std::uint8_t> item;
            if (!reader.readBytes(item)) return;
            std::uint32_t type = 0;
            std::span<const std::uint8_t> folder;
            std::span<const std::uint8_t> file;
            visitFields(item, [&](ProtoReader& ir, std::uint32_t f, std::uint32_t w) {
                if (f == 1 && w == 0) (void)ir.readU32(type);
                else if (f == 2 && w == 2) (void)ir.readBytes(folder);
                else if (f == 3 && w == 2) (void)ir.readBytes(file);
                else (void)ir.skipField(w);
            });
            if (type == 2) out.folders.push_back(decodeGroupFsFolderEntry(folder));
            else if (type == 1) out.files.push_back(decodeGroupFsFileEntry(file));
        } else {
            (void)reader.skipField(wt);
        }
    });
    return out;
}

std::vector<std::uint8_t> buildGroupFileCountOidb(std::uint64_t groupUin) {
    ProtoWriter body;
    body.nestedField(
        3,
        [&](ProtoWriter& req) {
            req.varintField(1, groupUin);
            req.varintField(2, kApplicationId);
            req.varintField(3, 6);
        },
        true);
    return encodeOidb(0x6d8, 2, body.data(), 1);
}

std::expected<GroupFsCount, std::string> parseGroupFileCountOidb(std::span<const std::uint8_t> payload) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(payload, "OidbSvcTrpcTcp.0x6d8_2");
    if (!body.has_value()) return std::unexpected(body.error());
    const auto count = contact_fs_oidb_reply::readLastLengthDelimitedField(*body, 3);
    auto ack = group_fs_ack::readFileAck(count);
    if (ack.code != 0) return std::unexpected(ack.message);
    GroupFsCount out;
    visitFields(count, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 4 && wt == 0) (void)reader.readU32(out.fileCount);
        else if (field == 6 && wt == 0) (void)reader.readU32(out.limitCount);
        else if (field == 7 && wt == 0) {
            bool full = false;
            if (reader.readBool(full)) out.full = full;
        } else (void)reader.skipField(wt);
    });
    return out;
}

std::vector<std::uint8_t> buildGroupFileSpaceOidb(std::uint64_t groupUin) {
    ProtoWriter body;
    body.nestedField(
        4,
        [&](ProtoWriter& req) {
            req.varintField(1, groupUin);
            req.varintField(2, kApplicationId);
        },
        true);
    return encodeOidb(0x6d8, 3, body.data(), 1);
}

std::expected<GroupFsSpace, std::string> parseGroupFileSpaceOidb(std::span<const std::uint8_t> payload) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(payload, "OidbSvcTrpcTcp.0x6d8_3");
    if (!body.has_value()) return std::unexpected(body.error());
    const auto space = contact_fs_oidb_reply::readLastLengthDelimitedField(*body, 4);
    auto ack = group_fs_ack::readFileAck(space);
    if (ack.code != 0) return std::unexpected(ack.message);
    GroupFsSpace out;
    visitFields(space, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 4 && wt == 0) (void)reader.readU64(out.totalSpace);
        else if (field == 5 && wt == 0) (void)reader.readU64(out.usedSpace);
        else (void)reader.skipField(wt);
    });
    return out;
}

}  // namespace deepsuki::qqnt::protocol
