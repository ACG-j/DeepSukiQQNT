module;

module deepsuki.qqnt.session.session_requests;
import std;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.highway.frame;
import deepsuki.qqnt.highway.uploader;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.protocol.highway_session;
import deepsuki.qqnt.session.bot_session_types;
import deepsuki.qqnt.session.qr_login_state;
import deepsuki.qqnt.session.session_secret;

import mcpplibs.mwrap.trantor;

namespace deepsuki::qqnt::session::detail {

msf::SsoRequestId SessionRequests::send(msf::SsoRequestOptions options, msf::SsoResponseCallback callback) {
    auto tp = transport.share();
    if (!tp) {
        if (callback) {
            loop->runInLoop([cb = std::move(callback)]() mutable {
                cb(std::unexpected(msf::SsoError{
                    msf::SsoError::Kind::NotConnected, "session: not connected"}));
            });
        }
        return 0;
    }
    return tp->sendRequest(std::move(options), std::move(callback));
}

void SessionRequests::sendOneWay(msf::SsoRequestOptions options) {
    if (auto tp = transport.share()) tp->sendOneWay(std::move(options));
}

void SessionRequests::cancel(msf::SsoRequestId id) {
    if (id == 0) return;
    if (auto tp = transport.share()) tp->cancelRequest(id);
}

void SessionRequests::sendHighwaySessionRequest(msf::SsoResponseCallback cb) {
    if (state.publishedState() != QrLoginState::Online ||
        !state.store().hasCredentials()) {
        if (cb) {
            cb(std::unexpected(msf::SsoError{
                msf::SsoError::Kind::MissingCredentials, "session: not online or missing A2"}));
        }
        return;
    }
    auto tp = transport.share();
    if (!tp) {
        if (cb) {
            cb(std::unexpected(msf::SsoError{
                msf::SsoError::Kind::NotConnected, "session: not connected"}));
        }
        return;
    }
    msf::SsoRequestOptions opts;
    opts.command = "HttpConn.0x6ff_501";
    opts.payload = protocol::buildHighwaySessionReq(state.store().credentials().a2());
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::D2Key;
    opts.signIfWhitelisted = false;
    (void)tp->sendRequest(std::move(opts), std::move(cb));
}

void SessionRequests::uploadHighway(HighwayUploadRequest request,
    std::function<void(std::expected<void, std::string>)> callback) {
    if (state.publishedState() != QrLoginState::Online ||
        !state.store().hasCredentials()) {
        if (callback) {
            callback(std::unexpected(std::string("session: not online or missing credentials")));
        }
        return;
    }
    std::string url = request.url;
    if (url.find("://") == std::string::npos) {
        url.insert(0, "http://");
    }
    auto endpoint = net::parseSimpleUrl(url);
    if (!endpoint.has_value()) {
        if (callback) {
            callback(std::unexpected(std::string("Highway URL is invalid")));
        }
        return;
    }
    std::vector<std::uint8_t> loginSig(
        state.store().credentials().a2().begin(),
        state.store().credentials().a2().end());
    const auto appId = static_cast<std::uint32_t>(config.transport.profile.appId);
    auto stream = !request.filePath.empty()
        ? std::make_shared<highway::UploadFrameStream>(
              std::to_string(state.uin()),
              appId,
              request.commandId,
              request.serviceTicket,
              request.extendInfo,
              loginSig,
              std::move(request.filePath),
              request.fileSize,
              request.fileMd5,
              request.chunkSize)
        : std::make_shared<highway::UploadFrameStream>(
              std::to_string(state.uin()),
              appId,
              request.commandId,
              request.serviceTicket,
              request.extendInfo,
              loginSig,
              std::move(request.file),
              request.chunkSize);
    cleanseBytes(loginSig);
    cleanseBytes(request.file);
    const std::size_t frameCount = stream->frameCount();
    highway::uploadHighwayStream(
        loop,
        *endpoint,
        frameCount,
        [stream](std::size_t index) { return stream->buildFrame(index); },
        [stream, callback = std::move(callback)](std::expected<void, std::string> result) mutable {
            stream->cleanse();
            if (callback) callback(std::move(result));
        },
        net::HttpProxy{config.transport.msf.proxyHost, config.transport.msf.proxyPort});
}

} // namespace deepsuki::qqnt::session::detail
