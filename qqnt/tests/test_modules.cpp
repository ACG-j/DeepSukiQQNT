// Compile outside the library to check that its public module is reachable.

import std;
import deepsuki.qqnt;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.http_server;
import deepsuki.qqnt.net.websocket;
import deepsuki.qqnt.net.async_http;
import deepsuki.qqnt.net.http_response_reader;
import deepsuki.qqnt.net.resource_loader;
import deepsuki.qqnt.net.backup_dns;
import deepsuki.qqnt.net.doh_dns;
import deepsuki.qqnt.crypto.hash;
import deepsuki.qqnt.crypto.tea;
import deepsuki.qqnt.crypto.secp192k1;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.highway.frame;
import deepsuki.qqnt.highway.uploader;
import deepsuki.qqnt.msf.msf_client;
import deepsuki.qqnt.msf.sso_transport;
import deepsuki.qqnt.sign.qsign_client;
import deepsuki.qqnt.wtlogin.trans_emp;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.server;
import deepsuki.qqnt.milky.server;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.push_events;
import deepsuki.qqnt.protocol.contact_services;
import deepsuki.qqnt.protocol.group_fs;
import deepsuki.qqnt.protocol.group_at_all_quota;
import deepsuki.qqnt.protocol.message_codec;
import deepsuki.qqnt.protocol.long_msg;
import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.protocol.highway_session;
import deepsuki.qqnt.protocol.group_operations;
import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.protocol.system_services;
import deepsuki.qqnt.protocol.rich_media;
import deepsuki.qqnt.protocol.qzone;
import deepsuki.qqnt.device_identity;
import deepsuki.qqnt.platform.profile;
import deepsuki.qqnt.logging.event_log;
import deepsuki.qqnt.logging.console_logger;
import deepsuki.qqnt.util.qr_code;
import deepsuki.qqnt.util.saturating_u32;

namespace qq = deepsuki::qqnt;
static_assert(std::string_view{qq::kFrameworkVersion}.size() > 0);
static_assert(std::default_initializable<qq::DeviceIdentity>);
static_assert(std::same_as<decltype(qq::platform::ClientProfile::windows()), qq::platform::ClientProfile>);
static_assert(std::constructible_from<qq::logging::EventLog, std::size_t>);
static_assert(std::same_as<decltype(qq::logging::console()), qq::logging::ConsoleLogger&>);
static_assert(std::same_as<decltype(qq::util::QrCode::encodeText("fixture")),
                           std::expected<qq::util::QrCode, std::string>>);
static_assert(qq::detail::saturatingU32(0x100000000ULL) == 0xffffffffU);

static_assert(std::default_initializable<qq::msf::SsoTransportConfig>);
static_assert(std::default_initializable<qq::sign::SecurityChannelBatch>);
static_assert(!std::copy_constructible<qq::wtlogin::QrPollResult::Confirmation>);
static_assert(!std::copy_constructible<qq::session::BotSession>);
static_assert(std::constructible_from<qq::runtime::BotClient, std::shared_ptr<qq::session::BotSession>>);
static_assert(std::default_initializable<qq::onebot11::OneBot11Config>);
static_assert(std::default_initializable<qq::milky::MilkyConfig>);

using Bytes = std::vector<std::uint8_t>;
static_assert(std::same_as<decltype(qq::crypto::md5({})), std::array<std::uint8_t, 16>>);
static_assert(std::same_as<decltype(qq::crypto::teaEncrypt({}, qq::crypto::kZeroTeaKey)), Bytes>);
static_assert(std::same_as<decltype(qq::crypto::Secp192K1::generate()),
                           std::expected<qq::crypto::Secp192K1::KeyPair, std::string>>);
static_assert(std::same_as<decltype(qq::codec::parseServiceFrame({})), std::optional<qq::codec::ServiceFrame>>);
static_assert(std::same_as<decltype(qq::codec::buildSso12Head({})), Bytes>);

namespace net = qq::net;
static_assert(std::same_as<decltype(net::parseSimpleUrl({})), std::optional<net::ParsedEndpointUrl>>);
static_assert(std::default_initializable<net::HttpRequest>);
static_assert(std::default_initializable<net::WsReaderState>);
static_assert(std::constructible_from<net::detail::HttpResponseReader, std::size_t>);
static_assert(requires {
    { net::asyncHttp(nullptr, {}, {}, {}, {}, 0, {}) } -> std::same_as<void>;
    { net::resolveWithBackupDns(nullptr, {}, {}, {}) } -> std::same_as<void>;
    { net::encodeDnsQuery({}, net::kDnsTypeA) } -> std::same_as<std::expected<std::string, std::string>>;
    { net::decodeDnsResponse({}) } -> std::same_as<net::DnsResult>;
    { net::resolveWithDoh(nullptr, {}, {}, {}) } -> std::same_as<void>;
});
static_assert(std::same_as<decltype(net::decodeResourceBase64({})), net::ResourceResult>);

namespace protocol = qq::protocol;
static_assert(std::default_initializable<qq::msf::MsfOptions>);
static_assert(requires {
    { qq::highway::encodeHighwayFrame({}, {}) } -> std::same_as<Bytes>;
    { qq::highway::uploadHighwayFrames(nullptr, {}, {}, {}) } -> std::same_as<void>;
    { protocol::buildFetchFriendsOidb() } -> std::same_as<Bytes>;
    { protocol::buildGroupFileListOidb(1, "/", 0, 10) } -> std::same_as<Bytes>;
    { protocol::buildGroupAtAllRemainOidb(1, 2) } -> std::same_as<Bytes>;
    { protocol::parseMsgPush({}) } -> std::same_as<std::expected<protocol::PushEvent, std::string>>;
    { protocol::buildLongMsgRecvRequest(false, {}, {}) } -> std::same_as<Bytes>;
    { protocol::decodeOidb({}) } -> std::same_as<std::expected<protocol::OidbEnvelope, std::string>>;
    { protocol::buildHighwaySessionReq({}) } -> std::same_as<Bytes>;
    { protocol::buildGroupMuteGlobalOidb(1, true) } -> std::same_as<Bytes>;
    { protocol::buildPinGroupOidb(1, false) } -> std::same_as<Bytes>;
    { protocol::buildSsoHeartBeatRequest() } -> std::same_as<Bytes>;
    { protocol::richHighwayCommandId(protocol::RichMediaKind::Image, false, false) } -> std::same_as<std::uint32_t>;
    { protocol::qzoneGtk({}) } -> std::same_as<std::uint32_t>;
});
