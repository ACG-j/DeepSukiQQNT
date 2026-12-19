module deepsuki.qqnt.protocol.group_at_all_quota;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.contact_fs_oidb_reply;
import deepsuki.qqnt.protocol.proto_fields;
import deepsuki.qqnt.protocol.oidb;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using proto_fields::visitFields;

}  // namespace

std::vector<std::uint8_t> buildGroupAtAllRemainOidb(std::uint64_t selfUin, std::uint64_t groupUin) {
    ProtoWriter body;
    body.varintField(1, 1);
    body.varintField(2, 2);
    body.varintField(3, 1);
    body.varintField(4, selfUin);
    body.varintField(5, groupUin);
    return encodeOidb(0x8a7, 0, body.data());
}

std::expected<GroupAtAllRemain, std::string> parseGroupAtAllRemainOidb(std::span<const std::uint8_t> payload) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(payload, "OidbSvcTrpcTcp.0x8a7_0");
    if (!body.has_value()) return std::unexpected(body.error());
    GroupAtAllRemain out;
    visitFields(*body, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == 0) {
            bool can = false;
            if (reader.readBool(can)) out.canAtAll = can;
        } else if (field == 2 && wt == 0) (void)reader.readU32(out.remainForUin);
        else if (field == 3 && wt == 0) (void)reader.readU32(out.remainForGroup);
        else (void)reader.skipField(wt);
    });
    return out;
}

}  // namespace deepsuki::qqnt::protocol
