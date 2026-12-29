module deepsuki.qqnt.runtime.media_access;
import std;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.logging.console_logger;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.net.resource_loader;
import deepsuki.qqnt.protocol.account_ext;
import deepsuki.qqnt.protocol.group_fs;
import deepsuki.qqnt.protocol.highway_session;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.rich_media;
import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.runtime.sso_dispatch;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::runtime::detail {

MediaAccess::MediaAccess(std::shared_ptr<session::BotSession> bot) : session(std::move(bot)) {}

void MediaAccess::fetchRKeys(
    std::function<void(std::expected<std::vector<protocol::RKeyEntry>, std::string>)> callback) {
    dispatchTypedSso(
        session,
        "OidbSvcTrpcTcp.0x9067_202",
        protocol::buildFetchRKeyOidb(),
        protocol::parseFetchRKeyOidb,
        std::move(callback));
}

void MediaAccess::rememberRKeys(std::vector<protocol::RKeyEntry> keys) {
    std::string groupKey;
    std::string privateKey;
    std::uint64_t ttl = 0;
    for (auto& key : keys) {
        if (key.rkey.empty()) {
            continue;
        }
        if (key.ttlSeconds > 0 && (ttl == 0 || key.ttlSeconds < ttl)) {
            ttl = key.ttlSeconds;
        }
        if (key.type == 20) {
            groupKey = std::move(key.rkey);
        } else if (key.type == 10) {
            privateKey = std::move(key.rkey);
        } else if (groupKey.empty()) {
            groupKey = key.rkey;
        }
    }
    std::lock_guard lock(rkeyMutex);
    if (!groupKey.empty()) {
        groupRKey = std::move(groupKey);
    }
    if (!privateKey.empty()) {
        privateRKey = std::move(privateKey);
    }
    rkeyFetched = std::chrono::steady_clock::now();
    rkeyTtl = std::chrono::seconds{ttl == 0 ? 600 : ttl};
}

bool MediaAccess::hasFreshRKeys() const {
    std::lock_guard lock(rkeyMutex);
    if (groupRKey.empty() && privateRKey.empty()) {
        return false;
    }
    return std::chrono::steady_clock::now() - rkeyFetched < rkeyTtl;
}

std::string MediaAccess::imageDownloadUrl(std::string_view fileId, bool isGroup) const {
    std::lock_guard lock(rkeyMutex);
    const std::string& preferred = isGroup ? groupRKey : privateRKey;
    const std::string& fallback = isGroup ? privateRKey : groupRKey;
    const std::string& rkey = !preferred.empty() ? preferred : fallback;
    return protocol::ntImageDownloadUrl(fileId, rkey, isGroup);
}

namespace {

void resolveRichDownload(
    const std::shared_ptr<session::BotSession>& session,
    protocol::RichMediaKind kind,
    std::string_view label,
    bool isGroup,
    std::uint64_t peerUin,
    protocol::MessageSegment segment,
    std::function<void(std::string url)> callback) {
    if (segment.ntv2IndexNode.empty() || segment.url.find("&rkey=") != std::string::npos ||
        !session || !session->isOnline()) {
        if (callback) callback(std::move(segment.url));
        return;
    }
    const std::string selfUid = session->uid();
    if (isGroup ? peerUin == 0 : selfUid.empty()) {
        logging::console().warn(std::string(label), isGroup ? "download url failed: group uin is empty"
                                                            : "download url failed: self uid is empty");
        if (callback) callback(std::move(segment.url));
        return;
    }
    const auto command = protocol::oidbTrpcCommand(protocol::richDownloadCommand(kind, isGroup), 200);
    auto payload = protocol::buildRichDownloadOidb(kind, isGroup, peerUin, selfUid, segment.ntv2IndexNode);
    dispatchTypedSso(
        session,
        command,
        std::move(payload),
        protocol::parseRichDownloadOidb,
        [callback = std::move(callback), fallbackUrl = std::move(segment.url), tag = std::string(label)](
            std::expected<protocol::DownloadUrl, std::string> res) mutable {
            if (!callback) {
                return;
            }
            if (!res.has_value()) {
                logging::console().warn(tag, "download url failed: " + res.error());
                callback(std::move(fallbackUrl));
                return;
            }
            logging::console().success(tag, "download url ready");
            callback(std::move(res->url));
        });
}

}  // namespace

void MediaAccess::resolveImageDownloadUrl(
    bool isGroup,
    std::uint64_t peerUin,
    protocol::MessageSegment segment,
    std::function<void(std::string url)> callback) {
    resolveRichDownload(session, protocol::RichMediaKind::Image, "image", isGroup, peerUin,
                        std::move(segment), std::move(callback));
}

void MediaAccess::resolveRecordDownloadUrl(
    bool isGroup,
    std::uint64_t peerUin,
    protocol::MessageSegment segment,
    std::function<void(std::string url)> callback) {
    resolveRichDownload(session, protocol::RichMediaKind::Record, "record", isGroup, peerUin,
                        std::move(segment), std::move(callback));
}

void MediaAccess::resolveVideoDownloadUrl(
    bool isGroup,
    std::uint64_t peerUin,
    protocol::MessageSegment segment,
    std::function<void(std::string url)> callback) {
    resolveRichDownload(session, protocol::RichMediaKind::Video, "video", isGroup, peerUin,
                        std::move(segment), std::move(callback));
}

void MediaAccess::resolveFileDownloadUrl(
    std::string fileId,
    std::string fileHash,
    std::string fileName,
    std::function<void(std::string url)> callback) {
    if (!callback) return;
    if (fileId.empty() || !session || !session->isOnline()) {
        callback({});
        return;
    }
    const std::string selfUid = session->uid();
    if (selfUid.empty()) {
        logging::console().warn("file", "download url failed: self uid is empty");
        callback({});
        return;
    }
    auto payload = protocol::buildOfflineFileDownloadOidb(selfUid, fileId, fileHash);
    dispatchTypedSso(
        session,
        "OidbSvcTrpcTcp.0xe37_1200",
        std::move(payload),
        [name = std::move(fileName)](std::span<const std::uint8_t> data) {
            return protocol::parseOfflineFileDownloadOidb(data, name);
        },
        [callback = std::move(callback)](
            std::expected<protocol::PrivateFileDownloadInfo, std::string> res) mutable {
            if (!res.has_value()) {
                logging::console().warn("file", "download url failed: " + res.error());
                callback({});
                return;
            }
            callback(std::move(res->url));
        });
}

void MediaAccess::downloadMediaUrl(
    std::string url,
    std::function<void(std::expected<std::vector<std::uint8_t>, std::string>)> callback) {
    if (!session || !session->eventLoop()) {
        if (callback) callback(std::unexpected(std::string("BotSession event loop is unavailable")));
        return;
    }
    if (url.empty()) {
        if (callback) callback(std::unexpected(std::string("media download URL is empty")));
        return;
    }
    net::loadResource(session->eventLoop(), url, std::move(callback), session->httpProxy());
}

void MediaAccess::requestPttTrans(
    const protocol::PttTransRequest& req,
    std::function<void(std::expected<protocol::PttTransResult, std::string>)> callback) {
    const bool isGroup = req.isGroup;
    dispatchTypedSso(
        session,
        protocol::pttTransCommand(isGroup),
        protocol::buildPttTransReq(req),
        [isGroup](std::span<const std::uint8_t> data) {
            return protocol::parsePttTransResp(isGroup, data);
        },
        std::move(callback));
}

void MediaAccess::ocrImage(
    std::string imageUrl,
    std::function<void(std::expected<protocol::OcrResult, std::string>)> callback) {
    if (imageUrl.empty()) {
        if (callback) callback(std::unexpected(std::string("image URL is empty")));
        return;
    }
    dispatchTypedSso(
        session,
        "OidbSvcTrpcTcp.0xe07_0",
        protocol::buildImageOcrOidb(imageUrl),
        protocol::parseImageOcrOidb,
        std::move(callback));
}

void MediaAccess::fetchHighwaySession(
    std::function<void(std::expected<protocol::HighwaySessionResult, std::string>)> callback) {
    if (!session || !session->isOnline()) {
        if (callback) callback(std::unexpected(std::string("BotSession is not online")));
        return;
    }
    const std::uint64_t botUin = session->uin();
    session->sendHighwaySessionRequest(
        [botUin, callback = std::move(callback)](
            std::expected<codec::SsoResponse, msf::SsoError> resp) mutable {
            if (!callback) return;
            if (!resp.has_value()) {
                callback(std::unexpected(resp.error().message));
                return;
            }
            if (resp->retcode != 0) {
                callback(std::unexpected("HttpConn.0x6ff_501 failed with retcode " + std::to_string(resp->retcode)));
                return;
            }
            callback(protocol::parseHighwaySessionResp(resp->payload, botUin));
        });
}

}  // namespace deepsuki::qqnt::runtime::detail
