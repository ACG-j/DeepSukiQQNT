module deepsuki.qqnt.runtime.media_upload;
import std;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.crypto.hash;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.net.resource_loader;
import deepsuki.qqnt.protocol.account_ext;
import deepsuki.qqnt.protocol.group_fs;
import deepsuki.qqnt.protocol.highway_session;
import deepsuki.qqnt.protocol.message_codec;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.rich_media;
import deepsuki.qqnt.runtime.outbound_image;
import deepsuki.qqnt.runtime.sso_dispatch;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::runtime {
namespace {

using detail::fileNameOf;
using protocol::RichMediaFile;
using protocol::RichMediaKind;

constexpr std::size_t kMd5First10mBytes = 0x98A000U;

std::span<const std::uint8_t> first10m(const std::vector<std::uint8_t>& bytes) {
    return std::span<const std::uint8_t>(bytes.data(), std::min<std::size_t>(bytes.size(), kMd5First10mBytes));
}

bool isLoadableRef(std::string_view ref) {
    if (ref.empty()) return false;
    if (ref.starts_with("http://") || ref.starts_with("https://") ||
        ref.starts_with("file://") || ref.starts_with("base64://")) {
        return true;
    }
    std::error_code ec;
    return std::filesystem::exists(std::filesystem::path(ref), ec);
}

std::string selectMediaRef(const protocol::MessageSegment& segment) {
    if (isLoadableRef(segment.fileId)) {
        return segment.fileId;
    }
    if (!segment.url.empty()) {
        return segment.url;
    }
    return segment.fileId;
}

std::uint32_t nextRandomU32() {
    static thread_local std::mt19937 rng{std::random_device{}()};
    return rng();
}

std::uint64_t nextFileClientSequence() {
    static std::atomic<std::uint64_t> seq{0};
    return seq.fetch_add(1, std::memory_order_relaxed) + 1;
}

void withHighwaySession(
    const std::shared_ptr<session::BotSession>& session,
    std::function<void(std::expected<protocol::HighwaySessionResult, std::string>)> callback) {
    session->sendHighwaySessionRequest(
        [session, callback = std::move(callback)](std::expected<codec::SsoResponse, msf::SsoError> resp) {
            if (!resp.has_value()) {
                callback(std::unexpected(resp.error().message));
                return;
            }
            if (resp->retcode != 0) {
                callback(std::unexpected("HttpConn.0x6ff_501 retcode " + std::to_string(resp->retcode)));
                return;
            }
            callback(protocol::parseHighwaySessionResp(resp->payload, session->uin()));
        });
}

std::vector<std::string> highwayUrls(
    const protocol::HighwaySessionResult& session,
    const std::vector<std::string>& preferred) {
    std::vector<std::string> urls;
    auto pushUnique = [&urls](const std::string& candidate) {
        if (candidate.empty()) return;
        for (const auto& existing : urls) {
            if (existing == candidate) return;
        }
        urls.push_back(candidate);
    };
    for (const auto& url : preferred) {
        pushUnique(url);
    }
    if (const auto it = session.serversByServiceType.find(1);
        it != session.serversByServiceType.end()) {
        for (const auto& url : it->second) {
            pushUnique(url);
        }
    }
    return urls;
}

bool isFatalHighwayError(std::string_view err) {
    return err.starts_with("Highway block rejected") ||
           err.starts_with("Highway segment rejected");
}

void putHighwayAttempt(
    const std::shared_ptr<session::BotSession>& session,
    std::vector<std::string> candidates,
    std::size_t index,
    std::uint32_t commandId,
    std::vector<std::uint8_t> serviceTicket,
    std::vector<std::uint8_t> ext,
    std::vector<std::uint8_t> file,
    std::function<void(std::expected<void, std::string>)> callback) {
    const bool hasNext = index + 1 < candidates.size();
    session::BotSession::HighwayUploadRequest req;
    req.url = candidates[index];
    req.commandId = commandId;
    req.serviceTicket = hasNext ? serviceTicket : std::move(serviceTicket);
    req.extendInfo = hasNext ? ext : std::move(ext);
    req.file = hasNext ? file : std::move(file);
    session->uploadHighway(
        std::move(req),
        [session,
         candidates = std::move(candidates),
         index,
         commandId,
         serviceTicket = hasNext ? std::move(serviceTicket) : std::vector<std::uint8_t>{},
         ext = hasNext ? std::move(ext) : std::vector<std::uint8_t>{},
         file = hasNext ? std::move(file) : std::vector<std::uint8_t>{},
         callback = std::move(callback)](std::expected<void, std::string> result) mutable {
            if (result.has_value() || index + 1 >= candidates.size() || isFatalHighwayError(result.error())) {
                callback(std::move(result));
                return;
            }
            putHighwayAttempt(
                session,
                std::move(candidates),
                index + 1,
                commandId,
                std::move(serviceTicket),
                std::move(ext),
                std::move(file),
                std::move(callback));
        });
}

void putHighway(
    const std::shared_ptr<session::BotSession>& session,
    const protocol::HighwaySessionResult& ticket,
    std::uint32_t commandId,
    std::vector<std::uint8_t> ext,
    std::vector<std::uint8_t> file,
    const std::vector<std::string>& fallbackUrls,
    std::function<void(std::expected<void, std::string>)> callback) {
    auto urls = highwayUrls(ticket, fallbackUrls);
    if (urls.empty()) {
        callback(std::unexpected(std::string("Highway session did not include an upload server")));
        return;
    }
    putHighwayAttempt(
        session,
        std::move(urls),
        0,
        commandId,
        ticket.sigSession,
        std::move(ext),
        std::move(file),
        std::move(callback));
}

} // namespace

void detail::sendMediaRequest(
    const std::shared_ptr<session::BotSession>& session,
    std::string command,
    std::vector<std::uint8_t> payload,
    std::function<void(std::expected<std::vector<std::uint8_t>, std::string>)> callback) {
    if (!session || !session->isOnline()) {
        callback(std::unexpected(std::string("BotSession is not online")));
        return;
    }
    session->sendSsoRequest(
        makeDefaultSsoOptions(std::move(command), std::move(payload)),
        [callback = std::move(callback)](std::expected<codec::SsoResponse, msf::SsoError> resp) {
            if (!resp.has_value()) {
                callback(std::unexpected(resp.error().message));
                return;
            }
            if (resp->retcode != 0) {
                callback(std::unexpected(
                    "SSO retcode " + std::to_string(resp->retcode) +
                    (resp->extra.empty() ? "" : ": " + resp->extra)));
                return;
            }
            callback(std::move(resp->payload));
        });
}

void detail::uploadRich(
    const std::shared_ptr<session::BotSession>& session,
    bool isGroup,
    std::uint64_t peerUin,
    const std::string& peerUid,
    protocol::MessageSegment& segment,
    std::function<void(std::expected<void, std::string>)> callback) {
    const auto kind = segment.kind == protocol::SegmentKind::Record
                          ? RichMediaKind::Record
                          : (segment.kind == protocol::SegmentKind::Video ? RichMediaKind::Video : RichMediaKind::Image);
    const std::string ref = selectMediaRef(segment);
    net::loadResource(session->eventLoop(), ref, [session, isGroup, peerUin, peerUid, kind, ref, &segment, callback = std::move(callback)](auto loaded) mutable {
        if (!loaded.has_value()) {
            callback(std::unexpected(loaded.error()));
            return;
        }
        std::expected<RichMediaFile, std::string> main = std::unexpected(std::string("unsupported media"));
        std::optional<RichMediaFile> thumb;
        if (kind == RichMediaKind::Image) {
            main = detail::describeOutboundImage(std::move(*loaded), ref);
        } else if (kind == RichMediaKind::Record) {
            main = protocol::describeRecord(std::move(*loaded), fileNameOf(ref));
            if (!main.has_value()) {
                callback(std::unexpected(main.error()));
                return;
            }
        } else {
            main = protocol::describeVideo(std::move(*loaded), fileNameOf(ref), segment.duration);
            if (!segment.coverRef.empty()) {
                // Cover is resolved below before the OIDB request.
            } else {
                const std::uint8_t jpeg[] = {0xFF, 0xD8, 0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01,
                                             0x00, 0x01, 0x01, 0x01, 0x11, 0x00, 0xFF, 0xD9};
                thumb = protocol::describeImage(std::vector<std::uint8_t>(std::begin(jpeg), std::end(jpeg)), "cover.jpg");
            }
        }
        if (!main.has_value()) {
            callback(std::unexpected(main.error()));
            return;
        }
        auto mainFile = std::make_shared<RichMediaFile>(std::move(*main));
        auto onError = callback;
        auto sendUpload = [session, isGroup, peerUin, peerUid, kind, mainFile, &segment, callback = std::move(callback)](std::optional<RichMediaFile> cover) mutable {
            auto coverFile = cover ? std::make_shared<RichMediaFile>(std::move(*cover)) : std::shared_ptr<RichMediaFile>{};
            const auto random = static_cast<std::uint64_t>(segment.fileSize ^ mainFile->bytes.size() ^ peerUin);
            auto payload = protocol::buildRichUploadOidb(
                kind, isGroup, isGroup ? peerUin : 0, peerUid, *mainFile, coverFile ? coverFile.get() : nullptr,
                segment.subType, segment.summary, random == 0 ? 1 : random);
            detail::sendMediaRequest(session, protocol::oidbTrpcCommand(protocol::richUploadCommand(kind, isGroup), 100), std::move(payload),
                [session, isGroup, kind, mainFile, coverFile, &segment, callback = std::move(callback)](auto body) mutable {
                    if (!body.has_value()) {
                        callback(std::unexpected(body.error()));
                        return;
                    }
                    auto parsed = protocol::parseRichUploadOidb(*body);
                    if (!parsed.has_value()) {
                        callback(std::unexpected(parsed.error()));
                        return;
                    }
                    auto finish = [isGroup, kind, &segment, callback](const protocol::RichUploadResponse& res) mutable {
                        if (kind == RichMediaKind::Record && !isGroup) {
                            auto compat = protocol::extractRecordRichTextCompat(res.compatInner);
                            if (!compat.has_value()) {
                                callback(std::unexpected(compat.error()));
                                return;
                            }
                            segment.preparedRichText = std::move(*compat);
                        } else {
                            segment.preparedRichText.clear();
                        }
                        segment.preparedElems = protocol::buildNtv2MessageElems(isGroup, kind, res.compatInner, res.msgInfo);
                        segment.fileId = res.fileUuid;
                        callback({});
                    };
                    const bool needCover = kind == RichMediaKind::Video && coverFile && !coverFile->bytes.empty() && !parsed->subUKey.empty();
                    const bool needMain = !parsed->uKey.empty();
                    if (!needCover && !needMain) {
                        finish(*parsed);
                        return;
                    }
                    withHighwaySession(session, [session, isGroup, kind, mainFile, coverFile, needCover, needMain, finish = std::move(finish), callback = std::move(callback), parsed = std::move(*parsed)](auto ticket) mutable {
                        if (!ticket.has_value()) {
                            callback(std::unexpected(ticket.error()));
                            return;
                        }
                        auto uploadMain = [session, isGroup, kind, mainFile, needMain, finish = std::move(finish), callback, ticket = *ticket, parsed = std::move(parsed)]() mutable {
                            if (!needMain) {
                                finish(parsed);
                                return;
                            }
                            auto ext = protocol::buildNtv2HighwayExt(
                                parsed.fileUuid, parsed.uKey, parsed.fileSha1Hex, parsed.httpUrls, parsed.msgInfo);
                            auto fileBytes = std::move(mainFile->bytes);
                            putHighway(session, ticket, protocol::richHighwayCommandId(kind, isGroup, false), std::move(ext),
                                       std::move(fileBytes), parsed.httpUrls,
                                       [finish = std::move(finish), callback = std::move(callback), parsed = std::move(parsed)](auto put) mutable {
                                           if (!put.has_value()) {
                                               callback(std::unexpected(put.error()));
                                               return;
                                           }
                                           finish(parsed);
                                       });
                        };
                        if (!needCover) {
                            uploadMain();
                            return;
                        }
                        const auto& coverUrls = parsed.subHttpUrls.empty() ? parsed.httpUrls : parsed.subHttpUrls;
                        auto coverExt = protocol::buildNtv2HighwayExt(
                            parsed.fileUuid, parsed.subUKey, coverFile->sha1Hex, coverUrls, parsed.msgInfo);
                        auto coverBytes = std::move(coverFile->bytes);
                        putHighway(session, *ticket, protocol::richHighwayCommandId(kind, isGroup, true), std::move(coverExt),
                                   std::move(coverBytes), coverUrls,
                                   [uploadMain = std::move(uploadMain), callback = std::move(callback)](auto put) mutable {
                                       if (!put.has_value()) {
                                           callback(std::unexpected(put.error()));
                                           return;
                                       }
                                       uploadMain();
                                   });
                    });
                });
        };
        if (kind == RichMediaKind::Video && !segment.coverRef.empty()) {
            net::loadResource(session->eventLoop(), segment.coverRef, [onError, sendUpload = std::move(sendUpload)](auto coverBytes) mutable {
                if (!coverBytes.has_value()) {
                    onError(std::unexpected(coverBytes.error()));
                    return;
                }
                auto probed = protocol::probeImage(*coverBytes);
                if (!probed.has_value()) {
                    onError(std::unexpected(probed.error()));
                    return;
                }
                sendUpload(protocol::describeImage(std::move(*coverBytes), "cover.jpg"));
            }, session->httpProxy());
            return;
        }
        sendUpload(std::move(thumb));
    }, session->httpProxy());
}

void uploadGroupFileBytes(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t groupUin,
    std::string folderId,
    std::string fileName,
    std::vector<std::uint8_t> bytes,
    std::function<void(std::expected<std::string, std::string>)> callback) {
    const auto md5 = crypto::md5(bytes);
    const auto sha = crypto::sha1(bytes);
    const auto tri = crypto::triSha1(bytes);
    const auto md510 = crypto::md5(first10m(bytes));
    auto payload = protocol::buildGroupFileUploadOidb(groupUin, folderId, fileName, bytes.size(), sha, tri, md5);
    detail::sendMediaRequest(session, "OidbSvcTrpcTcp.0x6d6_0", std::move(payload),
        [=, bytes = std::move(bytes), callback = std::move(callback)](auto body) mutable {
            if (!body.has_value()) {
                callback(std::unexpected(body.error()));
                return;
            }
            auto ticket = protocol::parseGroupFileUploadOidb(*body);
            if (!ticket.has_value()) {
                callback(std::unexpected(ticket.error()));
                return;
            }
            const std::string fileId = ticket->fileId;
            auto feed = [session, groupUin, fileId, callback]() {
                const std::uint32_t random = nextRandomU32() & 0x7fffffffU;
                detail::sendMediaRequest(session, "OidbSvcTrpcTcp.0x6d9_4", protocol::buildGroupFileFeedOidb(groupUin, fileId, random),
                    [callback = std::move(callback), fileId](auto feedBody) {
                        if (!feedBody.has_value()) {
                            callback(std::unexpected(feedBody.error()));
                            return;
                        }
                        auto ack = protocol::parseGroupFsAck(*feedBody, 5, "OidbSvcTrpcTcp.0x6d9_4");
                        if (!ack.has_value()) {
                            callback(std::unexpected(ack.error()));
                            return;
                        }
                        callback(fileId);
                    });
            };
            if (ticket->exists) {
                feed();
                return;
            }
            withHighwaySession(session, [session, groupUin, fileName, bytes = std::move(bytes), md5, md510, tri, ticket = std::move(*ticket), callback, feed = std::move(feed)](auto hw) mutable {
                if (!hw.has_value()) {
                    callback(std::unexpected(hw.error()));
                    return;
                }
                const std::string host = ticket.uploadIp.empty() && !hw->serversByServiceType.empty()
                                             ? std::string()
                                             : ticket.uploadIp;
                auto ext = protocol::buildFileUploadExt(
                    session->uin(), groupUin, fileName, bytes.size(), md5, ticket.checkKey, md510, tri, ticket.fileId,
                    ticket.fileKey, host, ticket.uploadPort == 0 ? 80 : ticket.uploadPort, true);
                std::vector<std::string> fallback;
                if (!ticket.uploadIp.empty()) {
                    fallback.push_back("http://" + ticket.uploadIp + ":" + std::to_string(ticket.uploadPort == 0 ? 80 : ticket.uploadPort) + "/");
                }
                putHighway(session, *hw, 71, std::move(ext), std::move(bytes), fallback,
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

void uploadPrivateFileBytes(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t peerUin,
    std::string peerUid,
    std::string fileName,
    std::vector<std::uint8_t> bytes,
    std::function<void(std::expected<PrivateFileUploadResult, std::string>)> callback) {
    if (bytes.size() > 0xffffffffULL) {
        callback(std::unexpected(std::string("private file exceeds 4 GiB")));
        return;
    }
    const auto md5 = crypto::md5(bytes);
    const auto sha = crypto::sha1(bytes);
    const auto tri = crypto::triSha1(bytes);
    const auto md510 = crypto::md5(first10m(bytes));
    auto payload = protocol::buildOfflineFileUploadOidb(
        session->uid(), peerUid, fileName, static_cast<std::uint32_t>(bytes.size()), md5, md510, sha, tri);
    detail::sendMediaRequest(session, "OidbSvcTrpcTcp.0xe37_1700", std::move(payload),
        [=, bytes = std::move(bytes), callback = std::move(callback)](auto body) mutable {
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
            const auto fileSize = bytes.size();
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
                            session, "MessageSvc.PbSendMsg", std::move(msg), [callback, fileUuid](auto sent) {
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
                                callback(PrivateFileUploadResult{.sent = std::move(*parsed), .fileId = fileUuid});
                            });
                    });
            };
            if (ticket->exists) {
                sendMsg();
                return;
            }
            withHighwaySession(session, [session, fileName, bytes = std::move(bytes), md5, sha, md510, tri, ticket = std::move(*ticket), callback, sendMsg](auto hw) mutable {
                if (!hw.has_value()) {
                    callback(std::unexpected(hw.error()));
                    return;
                }
                std::string host;
                std::uint32_t port = 80;
                if (!ticket.uploadUrls.empty()) {
                    std::string_view url = ticket.uploadUrls.front();
                    if (url.starts_with("http://")) url.remove_prefix(7);
                    if (const auto slash = url.find('/'); slash != std::string_view::npos) {
                        url = url.substr(0, slash);
                    }
                    const auto colon = url.rfind(':');
                    if (colon != std::string_view::npos) {
                        host = std::string(url.substr(0, colon));
                        const auto portView = url.substr(colon + 1);
                        std::uint32_t parsedPort = 0;
                        const auto [ptr, ec] = std::from_chars(
                            portView.data(), portView.data() + portView.size(), parsedPort);
                        if (ec == std::errc{} && ptr == portView.data() + portView.size() && parsedPort != 0) {
                            port = parsedPort;
                        }
                    } else {
                        host = std::string(url);
                    }
                }
                auto ext = protocol::buildFileUploadExt(
                    session->uin(), 0, fileName, bytes.size(), md5, sha, md510, tri, ticket.uuid, ticket.uploadKey, host, port, false);
                putHighway(session, *hw, 95, std::move(ext), std::move(bytes), ticket.uploadUrls,
                           [sendMsg, callback](auto put) {
                               if (!put.has_value()) {
                                   callback(std::unexpected(put.error()));
                                   return;
                               }
                               sendMsg();
                           });
            });
        });
}

void uploadAvatarBytes(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t groupUin,
    std::vector<std::uint8_t> bytes,
    std::function<void(std::expected<void, std::string>)> callback) {
    if (!session || !session->isOnline()) {
        if (callback) callback(std::unexpected(std::string("BotSession is not online")));
        return;
    }
    if (bytes.empty()) {
        if (callback) callback(std::unexpected(std::string("avatar image is empty")));
        return;
    }
    const bool isGroup = groupUin != 0;
    const std::uint32_t cmdId = isGroup ? protocol::kHighwayCmdGroupAvatar : protocol::kHighwayCmdUserAvatar;
    std::vector<std::uint8_t> ext = isGroup ? protocol::buildGroupAvatarExtra(groupUin) : std::vector<std::uint8_t>{};
    withHighwaySession(session, [session, cmdId, ext = std::move(ext), bytes = std::move(bytes), callback = std::move(callback)](auto hw) mutable {
        if (!hw.has_value()) {
            if (callback) callback(std::unexpected(hw.error()));
            return;
        }
        putHighway(session, *hw, cmdId, std::move(ext), std::move(bytes), {}, std::move(callback));
    });
}

} // namespace deepsuki::qqnt::runtime
