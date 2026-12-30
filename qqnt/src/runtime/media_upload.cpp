module deepsuki.qqnt.runtime.media_upload;
import std;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.net.resource_loader;
import deepsuki.qqnt.protocol.account_ext;
import deepsuki.qqnt.protocol.highway_session;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.rich_media;
import deepsuki.qqnt.runtime.outbound_image;
import deepsuki.qqnt.runtime.sso_dispatch;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.session.bot_session_types;

namespace deepsuki::qqnt::runtime {
namespace {

using detail::fileNameOf;
using protocol::RichMediaFile;
using protocol::RichMediaKind;

bool isLoadableRef(std::string_view ref) {
    if (ref.empty()) return false;
    if (ref.starts_with("http://") || ref.starts_with("https://") ||
        ref.starts_with("file://") || ref.starts_with("base64://")) {
        return true;
    }
    std::error_code ec;
    return std::filesystem::exists(std::filesystem::path(ref), ec);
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
           err.starts_with("Highway segment rejected") ||
           err.starts_with("Highway frame read failed");
}

void putHighwayAttempt(
    const std::shared_ptr<session::BotSession>& session,
    std::vector<std::string> candidates,
    std::size_t index,
    session::HighwayUploadRequest protoReq,
    std::function<void(std::expected<void, std::string>)> callback) {
    const bool hasNext = index + 1 < candidates.size();
    session::HighwayUploadRequest req;
    req.url = candidates[index];
    req.commandId = protoReq.commandId;
    req.serviceTicket = hasNext ? protoReq.serviceTicket : std::move(protoReq.serviceTicket);
    req.extendInfo = hasNext ? protoReq.extendInfo : std::move(protoReq.extendInfo);
    req.file = hasNext ? protoReq.file : std::move(protoReq.file);
    req.filePath = hasNext ? protoReq.filePath : std::move(protoReq.filePath);
    req.fileSize = protoReq.fileSize;
    req.fileMd5 = protoReq.fileMd5;
    req.chunkSize = protoReq.chunkSize;
    session->uploadHighway(
        std::move(req),
        [session,
         candidates = std::move(candidates),
         index,
         protoReq = std::move(protoReq),
         callback = std::move(callback)](std::expected<void, std::string> result) mutable {
            if (result.has_value() || index + 1 >= candidates.size() || isFatalHighwayError(result.error())) {
                callback(std::move(result));
                return;
            }
            putHighwayAttempt(
                session,
                std::move(candidates),
                index + 1,
                std::move(protoReq),
                std::move(callback));
        });
}

} // namespace

std::string detail::selectMediaRef(const protocol::MessageSegment& segment) {
    if (isLoadableRef(segment.fileId)) {
        return segment.fileId;
    }
    if (!segment.url.empty()) {
        return segment.url;
    }
    return segment.fileId;
}

void detail::withHighwaySession(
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

void detail::putHighway(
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
    session::HighwayUploadRequest req;
    req.commandId = commandId;
    req.serviceTicket = ticket.sigSession;
    req.extendInfo = std::move(ext);
    req.file = std::move(file);
    putHighwayAttempt(session, std::move(urls), 0, std::move(req), std::move(callback));
}

void detail::putHighwayFile(
    const std::shared_ptr<session::BotSession>& session,
    const protocol::HighwaySessionResult& ticket,
    std::uint32_t commandId,
    std::vector<std::uint8_t> ext,
    std::filesystem::path filePath,
    std::uint64_t fileSize,
    std::array<std::uint8_t, 16> fileMd5,
    const std::vector<std::string>& fallbackUrls,
    std::function<void(std::expected<void, std::string>)> callback) {
    auto urls = highwayUrls(ticket, fallbackUrls);
    if (urls.empty()) {
        callback(std::unexpected(std::string("Highway session did not include an upload server")));
        return;
    }
    session::HighwayUploadRequest req;
    req.commandId = commandId;
    req.serviceTicket = ticket.sigSession;
    req.extendInfo = std::move(ext);
    req.filePath = std::move(filePath);
    req.fileSize = fileSize;
    req.fileMd5 = fileMd5;
    putHighwayAttempt(session, std::move(urls), 0, std::move(req), std::move(callback));
}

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
    if (!session) {
        callback(std::unexpected(std::string("BotSession is unavailable")));
        return;
    }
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
            if (segment.coverRef.empty()) {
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
                    detail::withHighwaySession(session, [session, isGroup, kind, mainFile, coverFile, needCover, needMain, finish = std::move(finish), callback = std::move(callback), parsed = std::move(*parsed)](auto ticket) mutable {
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
                            detail::putHighway(session, ticket, protocol::richHighwayCommandId(kind, isGroup, false), std::move(ext),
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
                        detail::putHighway(session, *ticket, protocol::richHighwayCommandId(kind, isGroup, true), std::move(coverExt),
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
    detail::withHighwaySession(session, [session, cmdId, ext = std::move(ext), bytes = std::move(bytes), callback = std::move(callback)](auto hw) mutable {
        if (!hw.has_value()) {
            if (callback) callback(std::unexpected(hw.error()));
            return;
        }
        detail::putHighway(session, *hw, cmdId, std::move(ext), std::move(bytes), {}, std::move(callback));
    });
}

} // namespace deepsuki::qqnt::runtime
