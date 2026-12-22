module deepsuki.qqnt.protocol.group_fs;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.contact_fs_oidb_reply;
import deepsuki.qqnt.protocol.ftn_url;
import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using proto_fields::visitFields;

std::string formatIpv4Le(std::uint32_t value) {
    return std::to_string(value & 0xffU) + "." +
           std::to_string((value >> 8U) & 0xffU) + "." +
           std::to_string((value >> 16U) & 0xffU) + "." +
           std::to_string((value >> 24U) & 0xffU);
}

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
    std::string domain;
    std::vector<std::string> ipList;
    std::vector<std::string> mediaPlatformUrls;
    std::vector<std::uint8_t> legacyUploadKey;
    std::vector<std::uint8_t> mediaPlatformUploadKey;
    std::uint32_t port = 80;
    visitFields(upload, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 10 && wt == 0) (void)reader.readI32(code);
        else if (field == 20 && wt == 2) (void)reader.readString(message);
        else if (field == 60 && wt == 2) (void)reader.readString(ip);
        else if (field == 70 && wt == 2) (void)reader.readString(domain);
        else if (field == 80 && wt == 0) (void)reader.readU32(port);
        else if (field == 90 && wt == 2) (void)reader.readString(out.uuid);
        else if (field == 100 && wt == 2) (void)reader.readBytesVec(legacyUploadKey);
        else if (field == 110 && wt == 0) {
            bool exists = false;
            if (reader.readBool(exists)) out.exists = exists;
        } else if (field == 130 && wt == 2) {
            std::string entry;
            if (reader.readString(entry) && !entry.empty()) ipList.push_back(std::move(entry));
        } else if (field == 200 && wt == 2) (void)reader.readString(out.crcMedia);
        else if (field == 210 && wt == 2) {
            std::span<const std::uint8_t> addr;
            if (!reader.readBytes(addr)) return;
            std::uint32_t outIp = 0;
            std::uint32_t outPort = 0;
            std::uint32_t inIp = 0;
            std::uint32_t inPort = 0;
            visitFields(addr, [&](ProtoReader& ar, std::uint32_t af, std::uint32_t awt) {
                if (af == 1 && awt == 0) (void)ar.readU32(outIp);
                else if (af == 2 && awt == 0) (void)ar.readU32(outPort);
                else if (af == 3 && awt == 0) (void)ar.readU32(inIp);
                else if (af == 4 && awt == 0) (void)ar.readU32(inPort);
                else (void)ar.skipField(awt);
            });
            const std::uint32_t chosenIp = outIp != 0 ? outIp : inIp;
            const std::uint32_t chosenPort = outIp != 0 ? (outPort != 0 ? outPort : 80U)
                                                        : (inPort != 0 ? inPort : 80U);
            if (chosenIp != 0) {
                mediaPlatformUrls.push_back(
                    "http://" + formatIpv4Le(chosenIp) + ":" + std::to_string(chosenPort) + "/");
            }
        } else if (field == 220 && wt == 2) (void)reader.readBytesVec(mediaPlatformUploadKey);
        else (void)reader.skipField(wt);
    });
    if (code != 0) {
        return std::unexpected("offline file upload rejected (" + std::to_string(code) + "): " + message);
    }
    out.uploadKey = !mediaPlatformUploadKey.empty() ? std::move(mediaPlatformUploadKey)
                                                    : std::move(legacyUploadKey);
    const std::uint32_t fallbackPort = port != 0 ? port : 80U;
    out.uploadUrls = std::move(mediaPlatformUrls);
    if (!ip.empty()) {
        out.uploadUrls.push_back("http://" + ip + ":" + std::to_string(fallbackPort) + "/");
    }
    for (const auto& entry : ipList) {
        out.uploadUrls.push_back("http://" + entry + ":" + std::to_string(fallbackPort) + "/");
    }
    if (!domain.empty()) {
        out.uploadUrls.push_back("http://" + domain + ":" + std::to_string(fallbackPort) + "/");
    }
    return out;
}

std::vector<std::uint8_t> buildOfflineFileFinalizeOidb(
    std::string_view senderUid,
    std::string_view receiverUid,
    std::string_view fileUuid,
    std::string_view fileHash) {
    ProtoWriter body;
    body.varintField(1, 800);
    body.varintField(2, 0);
    body.nestedField(
        10,
        [&](ProtoWriter& req) {
            req.stringField(10, senderUid);
            req.stringField(20, receiverUid);
            req.stringField(30, fileUuid);
            req.stringField(40, fileHash);
        },
        true);
    body.varintField(101, 3);
    body.varintField(102, 1);
    body.varintField(200, 1);
    return encodeOidb(0xe37, 800, body.data());
}

std::expected<OfflineFileFinalizeMetadata, std::string> parseOfflineFileFinalizeOidb(
    std::span<const std::uint8_t> payload) {
    auto oidbBody = contact_fs_oidb_reply::readSuccessfulBody(payload, "OidbSvcTrpcTcp.0xe37_800");
    if (!oidbBody.has_value()) return std::unexpected(oidbBody.error());
    const auto respBody = contact_fs_oidb_reply::readLastLengthDelimitedField(*oidbBody, 10);
    if (respBody.empty()) {
        return std::unexpected(std::string("offline file finalize response missing body"));
    }
    std::uint32_t retCode = 0;
    OfflineFileFinalizeMetadata out;
    visitFields(respBody, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 10 && wt == 0) {
            (void)reader.readU32(retCode);
        } else if (field == 30 && wt == 2) {
            std::span<const std::uint8_t> meta;
            if (!reader.readBytes(meta)) return;
            visitFields(meta, [&](ProtoReader& mr, std::uint32_t mf, std::uint32_t mwt) {
                if (mf == 3 && mwt == 0) (void)mr.readU32(out.field3);
                else if (mf == 100 && mwt == 2) (void)mr.readBytesVec(out.field100);
                else if (mf == 101 && mwt == 2) (void)mr.readBytesVec(out.field101);
                else if (mf == 110 && mwt == 0) (void)mr.readU32(out.field110);
                else if (mf == 130 && mwt == 0) (void)mr.readU32(out.timestamp1);
                else (void)mr.skipField(mwt);
            });
        } else {
            (void)reader.skipField(wt);
        }
    });
    if (retCode != 0) {
        return std::unexpected("offline file finalize rejected (" + std::to_string(retCode) + ")");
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
    std::uint32_t expireTime,
    std::string_view senderUid,
    const OfflineFileFinalizeMetadata* finalize) {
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
    if (finalize != nullptr) {
        extra.nestedField(
            6,
            [&](ProtoWriter& f6) {
                f6.nestedField(
                    2,
                    [&](ProtoWriter& f2) {
                        f2.varintField(1, finalize->field110);
                        f2.stringField(4, fileUuid);
                        f2.stringField(5, fileName);
                        f2.varintField(6, finalize->field3);
                        f2.bytesField(7, finalize->field101);
                        f2.bytesField(8, finalize->field100);
                        f2.varintField(9, finalize->timestamp1);
                        f2.stringField(14, crcMedia);
                        f2.stringField(15, senderUid);
                        f2.stringField(16, peerUid);
                    },
                    true);
            },
            true);
    }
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

std::vector<std::uint8_t> buildOfflineFileDownloadOidb(
    std::string_view receiverUid,
    std::string_view fileUuid,
    std::string_view fileHash) {
    static constexpr std::array<std::uint8_t, 4> kExt{0xc0, 0x85, 0x2c, 0x01};
    ProtoWriter body;
    body.varintField(1, 1200);
    body.varintField(2, 1);
    body.nestedField(
        14,
        [&](ProtoWriter& req) {
            req.stringField(10, receiverUid);
            req.stringField(20, fileUuid);
            req.varintField(30, 2);
            if (!fileHash.empty()) req.stringField(60, fileHash);
            req.varintField(601, 0);
        },
        true);
    body.varintField(101, 3);
    body.varintField(102, 103);
    body.varintField(200, 1);
    body.bytesField(99999, kExt);
    return encodeOidb(0xe37, 1200, body.data());
}

std::expected<PrivateFileDownloadInfo, std::string> parseOfflineFileDownloadOidb(
    std::span<const std::uint8_t> payload,
    std::string_view fallbackFileName) {
    auto oidbBody = contact_fs_oidb_reply::readSuccessfulBody(payload, "OidbSvcTrpcTcp.0xe37_1200");
    if (!oidbBody.has_value()) return std::unexpected(oidbBody.error());
    const auto respBody = contact_fs_oidb_reply::readLastLengthDelimitedField(*oidbBody, 14);
    if (respBody.empty()) {
        return std::unexpected(std::string("offline file download response missing body"));
    }
    std::uint32_t ret = 0;
    std::string state;
    std::string server;
    std::uint32_t port = 0;
    std::string rawPath;
    std::string downloadDns;
    std::vector<std::uint8_t> downloadUrlBytes;
    PrivateFileDownloadInfo out;
    out.fileName = std::string(fallbackFileName);
    visitFields(respBody, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 10 && wt == 0) {
            (void)reader.readU32(ret);
        } else if (field == 20 && wt == 2) {
            (void)reader.readString(state);
        } else if (field == 30 && wt == 2) {
            std::span<const std::uint8_t> result;
            if (!reader.readBytes(result)) return;
            visitFields(result, [&](ProtoReader& rr, std::uint32_t rf, std::uint32_t rwt) {
                if (rf == 20 && rwt == 2) (void)rr.readString(server);
                else if (rf == 40 && rwt == 0) (void)rr.readU32(port);
                else if (rf == 50 && rwt == 2) (void)rr.readString(rawPath);
                else if (rf == 120 && rwt == 2) {
                    std::span<const std::uint8_t> extra;
                    if (!rr.readBytes(extra)) return;
                    visitFields(extra, [&](ProtoReader& er, std::uint32_t ef, std::uint32_t ewt) {
                        if (ef == 102 && ewt == 2) {
                            std::span<const std::uint8_t> dl;
                            if (!er.readBytes(dl)) return;
                            visitFields(dl, [&](ProtoReader& dr, std::uint32_t df, std::uint32_t dwt) {
                                if (df == 8 && dwt == 2) (void)dr.readBytesVec(downloadUrlBytes);
                                else if (df == 11 && dwt == 2) (void)dr.readString(downloadDns);
                                else (void)dr.skipField(dwt);
                            });
                        } else {
                            (void)er.skipField(ewt);
                        }
                    });
                } else {
                    (void)rr.skipField(rwt);
                }
            });
        } else if (field == 40 && wt == 2) {
            std::span<const std::uint8_t> meta;
            if (!reader.readBytes(meta)) return;
            visitFields(meta, [&](ProtoReader& mr, std::uint32_t mf, std::uint32_t mwt) {
                // Live QQNT returns a fixed ~1209000 value in field 4 regardless of byte size.
                if (mf == 7 && mwt == 2) {
                    std::string name;
                    if (mr.readString(name) && !name.empty()) out.fileName = std::move(name);
                } else {
                    (void)mr.skipField(mwt);
                }
            });
        } else {
            (void)reader.skipField(wt);
        }
    });
    if (ret != 0) {
        return std::unexpected("offline file download rejected (" + std::to_string(ret) + "): " + state);
    }
    if (!downloadDns.empty() && !downloadUrlBytes.empty()) {
        out.url = ftn_url::formatFtnDownloadUrl(downloadDns, downloadUrlBytes, out.fileName);
        return out;
    }
    if (!server.empty() && !rawPath.empty()) {
        const std::string portPart = port != 0 ? (":" + std::to_string(port)) : "";
        out.url = "http://" + server + portPart + rawPath + "&isthumb=0";
        return out;
    }
    return std::unexpected(std::string("offline file download response has no URL"));
}

}  // namespace deepsuki::qqnt::protocol
