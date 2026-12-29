module deepsuki.qqnt.protocol.group_fs;
import std;
import deepsuki.qqnt.codec.mini_proto;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoWriter;

}  // namespace

std::vector<std::uint8_t> buildFileUploadExt(
    std::uint64_t senderUin,
    std::uint64_t groupUin,
    std::string_view fileName,
    std::uint64_t fileSize,
    std::span<const std::uint8_t> md5,
    std::span<const std::uint8_t> checkKey,
    std::span<const std::uint8_t> md5_10m,
    std::span<const std::uint8_t> triSha1Bytes,
    std::string_view fileId,
    std::span<const std::uint8_t> uploadKey,
    std::string_view host,
    std::uint32_t port,
    bool group,
    std::uint32_t busId) {
    ProtoWriter ext;
    ext.varintField(1, 100);
    ext.varintField(2, 1);
    ext.nestedField(
        100,
        [&](ProtoWriter& entry) {
            entry.nestedField(
                100,
                [&](ProtoWriter& busi) {
                    if (group && busId != 0) {
                        busi.varintField(1, busId);
                    }
                    busi.varintField(100, senderUin);
                    if (group) {
                        busi.varintField(200, groupUin);
                        busi.varintField(400, groupUin);
                    }
                },
                true);
            entry.nestedField(
                200,
                [&](ProtoWriter& file) {
                    file.varintField(100, fileSize);
                    file.bytesField(200, md5);
                    file.bytesField(300, checkKey);
                    file.bytesField(400, md5_10m);
                    file.bytesField(500, triSha1Bytes);
                    file.stringField(600, fileId);
                    file.bytesField(700, uploadKey);
                },
                true);
            entry.nestedField(
                300,
                [](ProtoWriter& client) {
                    client.varintField(100, 3);
                    client.stringField(200, "100");
                    client.varintField(300, 3);
                    client.stringField(400, "1.1.1");
                    client.varintField(600, 4);
                },
                true);
            entry.nestedField(
                400,
                [&](ProtoWriter& name) { name.stringField(100, fileName); },
                true);
            entry.nestedField(
                500,
                [&](ProtoWriter& hostCfg) {
                    hostCfg.nestedField(
                        200,
                        [&](ProtoWriter& one) {
                            one.nestedField(
                                1,
                                [&](ProtoWriter& url) {
                                    url.varintField(1, 1);
                                    url.stringField(2, host);
                                },
                                true);
                            one.varintField(2, port);
                        },
                        true);
                },
                true);
        },
        true);
    if (!group) {
        ext.varintField(200, 1);
    }
    return ext.take();
}

}  // namespace deepsuki::qqnt::protocol
