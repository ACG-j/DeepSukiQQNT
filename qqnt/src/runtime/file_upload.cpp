module deepsuki.qqnt.runtime.file_upload;
import std;
import deepsuki.qqnt.crypto.hash;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.resource_loader;
import deepsuki.qqnt.protocol.group_fs;
import deepsuki.qqnt.protocol.highway_session;
import deepsuki.qqnt.protocol.message_codec;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.media_upload;
import deepsuki.qqnt.runtime.outbound_image;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::runtime {
namespace {

constexpr std::size_t kMd5First10mBytes = 0x98A000U;
constexpr std::uint64_t kMaxFileBytes = 0xffffffffULL;
constexpr std::uint32_t kPermanentBusId = 102U;
constexpr std::uint32_t kTemporaryBusId = 104U;

struct FileSource {
    crypto::FileHashes hashes;
    std::filesystem::path diskPath;
    std::vector<std::uint8_t> memoryBytes;
};

FileSource makeMemorySource(std::vector<std::uint8_t> bytes) {
    FileSource src;
    src.hashes.size = bytes.size();
    src.hashes.md5 = crypto::md5(bytes);
    src.hashes.sha1 = crypto::sha1(bytes);
    src.hashes.triSha1 = crypto::triSha1(bytes);
    const auto first = std::span<const std::uint8_t>(
        bytes.data(), std::min<std::size_t>(bytes.size(), kMd5First10mBytes));
    src.hashes.md5First10m = crypto::md5(first);
    src.memoryBytes = std::move(bytes);
    return src;
}

std::uint32_t nextRandomU32() {
    static thread_local std::mt19937 rng{std::random_device{}()};
    return rng();
}

std::uint64_t nextFileClientSequence() {
    static std::atomic<std::uint64_t> seq{0};
    return seq.fetch_add(1, std::memory_order_relaxed) + 1;
}

void putSourceOnHighway(
    const std::shared_ptr<session::BotSession>& session,
    const protocol::HighwaySessionResult& hw,
    std::uint32_t commandId,
    std::vector<std::uint8_t> ext,
    FileSource src,
    const std::vector<std::string>& fallbackUrls,
    std::function<void(std::expected<void, std::string>)> callback) {
    if (!src.diskPath.empty()) {
        detail::putHighwayFile(
            session, hw, commandId, std::move(ext), std::move(src.diskPath),
            src.hashes.size, src.hashes.md5, fallbackUrls, std::move(callback));
        return;
    }
    detail::putHighway(
        session, hw, commandId, std::move(ext), std::move(src.memoryBytes),
        fallbackUrls, std::move(callback));
}

void uploadGroupSource(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t groupUin,
    std::string folderId,
    std::string fileName,
    FileSource src,
    std::uint32_t requestedBusId,
    bool allowTempFallback,
    std::function<void(std::expected<GroupFileUploadResult, std::string>)> callback) {
    if (src.hashes.size > kMaxFileBytes) {
        callback(std::unexpected(std::string("group file exceeds 4 GiB")));
        return;
    }
    const std::uint32_t busId = requestedBusId == 0 ? kPermanentBusId : requestedBusId;
    auto payload = protocol::buildGroupFileUploadOidb(
        groupUin, folderId, fileName, src.hashes.size,
        src.hashes.sha1, src.hashes.triSha1, src.hashes.md5, busId);
    detail::sendMediaRequest(
        session, "OidbSvcTrpcTcp.0x6d6_0", std::move(payload),
        [session, groupUin, folderId = std::move(folderId), fileName = std::move(fileName),
         src = std::move(src), busId, allowTempFallback,
         callback = std::move(callback)](auto body) mutable {
            if (!body.has_value()) {
                callback(std::unexpected(body.error()));
                return;
            }
            auto ticket = protocol::parseGroupFileUploadOidb(*body);
            if (!ticket.has_value()) {
                if (allowTempFallback && busId == kPermanentBusId &&
                    ticket.error().starts_with("group file upload rejected (")) {
                    uploadGroupSource(
                        session, groupUin, std::move(folderId), std::move(fileName),
                        std::move(src), kTemporaryBusId, false, std::move(callback));
                    return;
                }
                callback(std::unexpected(ticket.error()));
                return;
            }
            const std::string fileId = ticket->fileId;
            const std::uint64_t fileSize = src.hashes.size;
            auto feed = [session, groupUin, fileId, fileName, fileSize, busId, callback]() {
                const std::uint32_t random = nextRandomU32() & 0x7fffffffU;
                detail::sendMediaRequest(
                    session, "OidbSvcTrpcTcp.0x6d9_4",
                    protocol::buildGroupFileFeedOidb(groupUin, fileId, random, busId),
                    [callback, fileId, fileName, fileSize, busId](auto feedBody) {
                        if (!feedBody.has_value()) {
                            callback(std::unexpected(feedBody.error()));
                            return;
                        }
                        auto ack = protocol::parseGroupFsAck(*feedBody, 5, "OidbSvcTrpcTcp.0x6d9_4");
                        if (!ack.has_value()) {
                            callback(std::unexpected(ack.error()));
                            return;
                        }
                        callback(GroupFileUploadResult{
                            .fileId = fileId,
                            .fileName = fileName,
                            .fileSize = fileSize,
                            .busId = busId,
                        });
                    });
            };
            if (ticket->exists) {
                feed();
                return;
            }
            detail::withHighwaySession(
                session,
                [session, groupUin, fileName, src = std::move(src), ticket = std::move(*ticket),
                 busId, callback = std::move(callback), feed = std::move(feed)](auto hw) mutable {
                    if (!hw.has_value()) {
                        callback(std::unexpected(hw.error()));
                        return;
                    }
                    const std::string host = ticket.uploadIp.empty() && !hw->serversByServiceType.empty()
                                                 ? std::string()
                                                 : ticket.uploadIp;
                    const std::uint32_t port = ticket.uploadPort == 0 ? 80 : ticket.uploadPort;
                    auto ext = protocol::buildFileUploadExt(
                        session->uin(), groupUin, fileName, src.hashes.size,
                        src.hashes.md5, ticket.checkKey, src.hashes.md5First10m, src.hashes.triSha1,
                        ticket.fileId, ticket.fileKey, host, port, true, busId);
                    std::vector<std::string> fallback;
                    if (!ticket.uploadIp.empty()) {
                        fallback.push_back("http://" + ticket.uploadIp + ":" + std::to_string(port) + "/");
                    }
                    putSourceOnHighway(
                        session, *hw, 71, std::move(ext), std::move(src), fallback,
                        [feed = std::move(feed), callback = std::move(callback)](auto put) mutable {
                            if (!put.has_value()) {
                                callback(std::unexpected(put.error()));
                                return;
                            }
                            feed();
                        });
                });
        });
}

void uploadPrivateSource(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t peerUin,
    std::string peerUid,
    std::string fileName,
    FileSource src,
    std::function<void(std::expected<PrivateFileUploadResult, std::string>)> callback) {
    if (src.hashes.size > kMaxFileBytes) {
        callback(std::unexpected(std::string("private file exceeds 4 GiB")));
        return;
    }
    auto payload = protocol::buildOfflineFileUploadOidb(
        session->uid(), peerUid, fileName, src.hashes.size,
        src.hashes.md5, src.hashes.md5First10m, src.hashes.sha1, src.hashes.triSha1);
    detail::sendMediaRequest(
        session, "OidbSvcTrpcTcp.0xe37_1700", std::move(payload),
        [session, peerUin, peerUid = std::move(peerUid), fileName = std::move(fileName),
         src = std::move(src), callback = std::move(callback)](auto body) mutable {
            if (!body.has_value()) {
                callback(std::unexpected(body.error()));
                return;
            }
            auto ticket = protocol::parseOfflineFileUploadOidb(*body);
            if (!ticket.has_value()) {
                callback(std::unexpected(ticket.error()));
                return;
            }
            const auto fileUuid = ticket->uuid;
            const auto crcMedia = ticket->crcMedia;
            const auto fileSize = src.hashes.size;
            const auto md510 = src.hashes.md5First10m;
            auto sendMsg = [session, peerUin, peerUid, fileName, md510, fileUuid, crcMedia, fileSize, callback]() {
                const auto senderUid = session->uid();
                auto finalizePayload = protocol::buildOfflineFileFinalizeOidb(
                    senderUid, peerUid, fileUuid, crcMedia);
                detail::sendMediaRequest(
                    session, "OidbSvcTrpcTcp.0xe37_800", std::move(finalizePayload),
                    [session, peerUin, peerUid, senderUid, fileName, md510, fileUuid, crcMedia, fileSize, callback](
                        auto finBody) {
                        if (!finBody.has_value()) {
                            callback(std::unexpected(finBody.error()));
                            return;
                        }
                        auto finMeta = protocol::parseOfflineFileFinalizeOidb(*finBody);
                        if (!finMeta.has_value()) {
                            callback(std::unexpected(finMeta.error()));
                            return;
                        }
                        const auto now = static_cast<std::uint32_t>(std::time(nullptr));
                        const std::uint64_t clientSeq = nextFileClientSequence();
                        const std::uint32_t random = nextRandomU32();
                        auto msg = protocol::buildPrivateFileMessage(
                            peerUin, peerUid, fileName, fileUuid, crcMedia, md510, fileSize,
                            clientSeq, random, now + 7 * 24 * 3600, senderUid, &*finMeta);
                        detail::sendMediaRequest(
                            session, "MessageSvc.PbSendMsg", std::move(msg),
                            [callback, fileUuid, fileName, fileSize, crcMedia](auto sent) {
                                if (!sent.has_value()) {
                                    callback(std::unexpected(sent.error()));
                                    return;
                                }
                                auto parsed = protocol::parseSendMsgResponse(*sent);
                                if (!parsed.has_value()) {
                                    callback(std::unexpected(parsed.error()));
                                    return;
                                }
                                if (parsed->result != 0) {
                                    callback(std::unexpected(
                                        "PbSendMsg rejected with result " + std::to_string(parsed->result) +
                                        (parsed->errorMessage.empty() ? "" : ": " + parsed->errorMessage)));
                                    return;
                                }
                                callback(PrivateFileUploadResult{
                                    .sent = std::move(*parsed),
                                    .fileId = fileUuid,
                                    .fileName = fileName,
                                    .fileSize = fileSize,
                                    .fileHash = crcMedia,
                                });
                            });
                    });
            };
            if (ticket->exists) {
                sendMsg();
                return;
            }
            detail::withHighwaySession(
                session,
                [session, fileName, src = std::move(src), ticket = std::move(*ticket),
                 callback = std::move(callback), sendMsg = std::move(sendMsg)](auto hw) mutable {
                    if (!hw.has_value()) {
                        callback(std::unexpected(hw.error()));
                        return;
                    }
                    std::string host;
                    std::uint32_t port = 80;
                    if (!ticket.uploadUrls.empty()) {
                        if (auto parsedUrl = net::parseSimpleUrl(ticket.uploadUrls.front())) {
                            host = std::move(parsedUrl->host);
                            port = parsedUrl->port != 0
                                       ? parsedUrl->port
                                       : (parsedUrl->scheme == "https" ? 443U : 80U);
                        }
                    }
                    auto ext = protocol::buildFileUploadExt(
                        session->uin(), 0, fileName, src.hashes.size,
                        src.hashes.md5, src.hashes.sha1, src.hashes.md5First10m, src.hashes.triSha1,
                        ticket.uuid, ticket.uploadKey, host, port, false);
                    putSourceOnHighway(
                        session, *hw, 95, std::move(ext), std::move(src), ticket.uploadUrls,
                        [sendMsg = std::move(sendMsg), callback = std::move(callback)](auto put) {
                            if (!put.has_value()) {
                                callback(std::unexpected(put.error()));
                                return;
                            }
                            sendMsg();
                        });
                });
        });
}

template <typename Callback>
void resolveFileSource(
    const std::shared_ptr<session::BotSession>& session,
    const std::string& ref,
    Callback onSource,
    std::function<void(std::string)> onError) {
    if (!session || !session->eventLoop()) {
        onError("BotSession event loop is unavailable");
        return;
    }
    auto local = net::resolveLocalResourceFile(ref);
    if (!local.has_value()) {
        onError(std::move(local.error()));
        return;
    }
    if (local->has_value()) {
        auto diskPath = std::move(**local);
        net::hashResourceFile(
            session->eventLoop(), diskPath,
            [diskPath, onSource = std::move(onSource), onError = std::move(onError)](auto hashed) mutable {
                if (!hashed.has_value()) {
                    onError(std::move(hashed.error()));
                    return;
                }
                FileSource src;
                src.hashes = *hashed;
                src.diskPath = std::move(diskPath);
                onSource(std::move(src));
            });
        return;
    }
    net::loadResource(
        session->eventLoop(), ref,
        [onSource = std::move(onSource), onError = std::move(onError)](auto bytes) mutable {
            if (!bytes.has_value()) {
                onError(std::move(bytes.error()));
                return;
            }
            onSource(makeMemorySource(std::move(*bytes)));
        },
        session->httpProxy());
}

} // namespace

void uploadGroupFileBytes(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t groupUin,
    std::string folderId,
    std::string fileName,
    std::vector<std::uint8_t> bytes,
    std::function<void(std::expected<std::string, std::string>)> callback,
    std::uint32_t busId) {
    const bool allowFallback = (busId == 0);
    uploadGroupSource(
        session, groupUin, std::move(folderId), std::move(fileName),
        makeMemorySource(std::move(bytes)), busId, allowFallback,
        [callback = std::move(callback)](std::expected<GroupFileUploadResult, std::string> res) {
            if (!res.has_value()) {
                callback(std::unexpected(std::move(res.error())));
                return;
            }
            callback(std::move(res->fileId));
        });
}

void uploadGroupFileRef(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t groupUin,
    std::string folderId,
    std::string ref,
    std::string explicitFileName,
    std::function<void(std::expected<GroupFileUploadResult, std::string>)> callback,
    std::uint32_t busId) {
    std::string name = explicitFileName.empty() ? detail::fileNameOf(ref) : std::move(explicitFileName);
    const bool allowFallback = (busId == 0);
    resolveFileSource(
        session, ref,
        [session, groupUin, folderId = std::move(folderId), name = std::move(name),
         busId, allowFallback, callback](FileSource src) mutable {
            uploadGroupSource(
                session, groupUin, std::move(folderId), std::move(name),
                std::move(src), busId, allowFallback, std::move(callback));
        },
        [callback](std::string err) { callback(std::unexpected(std::move(err))); });
}

void uploadPrivateFileBytes(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t peerUin,
    std::string peerUid,
    std::string fileName,
    std::vector<std::uint8_t> bytes,
    std::function<void(std::expected<PrivateFileUploadResult, std::string>)> callback) {
    uploadPrivateSource(
        session, peerUin, std::move(peerUid), std::move(fileName),
        makeMemorySource(std::move(bytes)), std::move(callback));
}

void uploadPrivateFileRef(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t peerUin,
    std::string peerUid,
    std::string ref,
    std::string explicitFileName,
    std::function<void(std::expected<PrivateFileUploadResult, std::string>)> callback) {
    std::string name = explicitFileName.empty() ? detail::fileNameOf(ref) : std::move(explicitFileName);
    resolveFileSource(
        session, ref,
        [session, peerUin, peerUid = std::move(peerUid), name = std::move(name),
         callback](FileSource src) mutable {
            uploadPrivateSource(
                session, peerUin, std::move(peerUid), std::move(name),
                std::move(src), std::move(callback));
        },
        [callback](std::string err) { callback(std::unexpected(std::move(err))); });
}

} // namespace deepsuki::qqnt::runtime
