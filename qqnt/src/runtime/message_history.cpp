module deepsuki.qqnt.runtime.message_history;
import std;
import deepsuki.qqnt.protocol.message_codec;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.contact_directory;
import deepsuki.qqnt.runtime.message_enrichment;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.runtime.sso_dispatch;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::runtime::detail {

MessageHistory::MessageHistory(std::shared_ptr<ContactDirectory> directory, std::shared_ptr<MessageIdStore> store)
    : directory_(std::move(directory)), store_(std::move(store)) {}

void MessageHistory::recallMessageById(
    std::int64_t messageId,
    std::function<void(std::expected<void, std::string>)> callback) {
    auto rec = store_->findById(messageId);
    if (!rec.has_value()) {
        if (callback) {
            callback(std::unexpected("Unknown message_id: " + std::to_string(messageId)));
        }
        return;
    }
    auto done = [weak = std::weak_ptr{store_}, messageId, callback = std::move(callback)](
                    std::expected<void, std::string> result) {
        if (result) {
            if (auto store = weak.lock()) store->markRecalledById(messageId);
        }
        if (callback) callback(std::move(result));
    };
    if (rec->chatType == protocol::ChatType::Group) {
        recallGroupMessage(rec->peerUin, rec->sequence, std::move(done));
        return;
    }

    recallPrivateMessage(
        rec->peerUin,
        rec->sequence,
        rec->random,
        static_cast<std::uint32_t>(rec->timestamp),
        rec->clientSequence,
        std::move(done));
}

void MessageHistory::recallGroupMessage(
    std::uint64_t groupUin,
    std::uint64_t sequence,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        "trpc.msg.msg_svc.MsgService.SsoGroupRecallMsg",
        protocol::buildGroupRecallMsgRequest(groupUin, sequence),
        [](std::span<const std::uint8_t>) -> std::expected<void, std::string> { return {}; },
        std::move(callback));
}

void MessageHistory::recallPrivateMessage(
    std::uint64_t userUin,
    std::uint64_t sequence,
    std::uint32_t random,
    std::uint32_t timestamp,
    std::uint64_t clientSequence,
    std::function<void(std::expected<void, std::string>)> callback) {
    std::string uid = directory_->contacts.resolveUid(userUin);
    if (uid.empty()) {
        if (callback) {
            callback(std::unexpected(
                "Cannot recall C2C message: UID unavailable for UIN " + std::to_string(userUin)));
        }
        return;
    }

    dispatchTypedSso(
        directory_->session,
        "trpc.msg.msg_svc.MsgService.SsoC2CRecallMsg",
        protocol::buildC2CRecallMsgRequest(uid, sequence, random, timestamp, clientSequence),
        [](std::span<const std::uint8_t>) -> std::expected<void, std::string> { return {}; },
        std::move(callback));
}

void MessageHistory::setEssenceMessage(
    std::uint64_t groupUin,
    std::uint64_t sequence,
    std::uint32_t random,
    bool enable,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        enable ? "OidbSvcTrpcTcp.0xeac_1" : "OidbSvcTrpcTcp.0xeac_2",
        protocol::buildSetEssenceOidb(groupUin, sequence, random, enable),
        protocol::parseSetEssenceOidb,
        std::move(callback));
}

void MessageHistory::markMessageReadById(
    std::int64_t messageId,
    std::function<void(std::expected<void, std::string>)> callback) {
    auto rec = store_->findById(messageId);
    if (!rec.has_value()) {
        if (callback) {
            callback(std::unexpected("Unknown message_id: " + std::to_string(messageId)));
        }
        return;
    }
    const auto seq = rec->sequence != 0 ? rec->sequence : rec->clientSequence;
    if (rec->chatType == protocol::ChatType::Group) {
        markGroupMessagesRead(rec->peerUin, seq, std::move(callback));
        return;
    }
    if (!rec->peerUid.empty()) {
        dispatchTypedSso(
            directory_->session,
            "trpc.msg.msg_svc.MsgService.SsoReadedReport",
            protocol::buildC2CReadReportRequest(
                rec->peerUid, seq, rec->timestamp != 0 ? rec->timestamp : static_cast<std::uint64_t>(std::time(nullptr))),
            [](std::span<const std::uint8_t>) -> std::expected<void, std::string> { return {}; },
            std::move(callback));
        return;
    }
    markPrivateMessagesRead(rec->peerUin, seq, rec->timestamp, std::move(callback));
}

void MessageHistory::markGroupMessagesRead(
    std::uint64_t groupUin,
    std::uint64_t sequence,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        "trpc.msg.msg_svc.MsgService.SsoReadedReport",
        protocol::buildGroupReadReportRequest(groupUin, sequence),
        [](std::span<const std::uint8_t>) -> std::expected<void, std::string> { return {}; },
        std::move(callback));
}

void MessageHistory::markPrivateMessagesRead(
    std::uint64_t userUin,
    std::uint64_t sequence,
    std::uint64_t timestamp,
    std::function<void(std::expected<void, std::string>)> callback) {
    const auto effectiveTime = timestamp != 0 ? timestamp : static_cast<std::uint64_t>(std::time(nullptr));
    auto sendWithUid = [session = directory_->session, userUin, sequence, effectiveTime,
                        callback = std::move(callback)](std::string uid) mutable {
        if (uid.empty()) {
            if (callback) {
                callback(std::unexpected(
                    "Cannot mark C2C message read: UID unavailable for UIN " + std::to_string(userUin)));
            }
            return;
        }
        dispatchTypedSso(
            session,
            "trpc.msg.msg_svc.MsgService.SsoReadedReport",
            protocol::buildC2CReadReportRequest(uid, sequence, effectiveTime),
            [](std::span<const std::uint8_t>) -> std::expected<void, std::string> { return {}; },
            std::move(callback));
    };
    std::string uid = directory_->contacts.resolveUid(userUin);
    if (!uid.empty()) {
        sendWithUid(std::move(uid));
        return;
    }
    directory_->fetchFriends(
        false,
        [weakDir = std::weak_ptr{directory_}, userUin, sendWithUid = std::move(sendWithUid)](auto) mutable {
            std::string resolved;
            if (auto dir = weakDir.lock()) {
                resolved = dir->contacts.resolveUid(userUin);
            }
            sendWithUid(std::move(resolved));
        });
}

void MessageHistory::fetch(std::string command, std::vector<std::uint8_t> payload, Parser parser,
                           std::function<void(Result)> callback) {
    const auto& session = directory_->session;
    const std::uint64_t selfUin = session ? session->uin() : 0;
    dispatchTypedSso(
        session, std::move(command), std::move(payload),
        [selfUin, parser, weakDirectory = std::weak_ptr{directory_}, weakStore = std::weak_ptr{store_}](
            std::span<const std::uint8_t> data) {
            auto result = parser(data, selfUin);
            auto directory = weakDirectory.lock();
            auto store = weakStore.lock();
            if (result && directory && store) {
                for (auto& message : *result) {
                    enrichMessage(directory->contacts, message);
                    store->record(message);
                }
            }
            return result;
        },
        std::move(callback));
}

void MessageHistory::getGroupHistory(
    std::uint64_t groupUin,
    std::uint64_t startSequence,
    std::uint64_t endSequence,
    std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback) {
    fetch(
        "trpc.msg.register_proxy.RegisterProxy.SsoGetGroupMsg",
        protocol::buildGetGroupMsgRequest(groupUin, startSequence, endSequence),
        protocol::parseGetGroupMsgResponse,
        std::move(callback));
}

void MessageHistory::getC2CHistory(
    std::uint64_t userUin,
    std::uint64_t startSequence,
    std::uint64_t endSequence,
    std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback) {
    std::string uid = directory_->contacts.resolveUid(userUin);
    if (uid.empty()) {
        if (callback) {
            callback(std::unexpected("Cannot get C2C history: UID unavailable for UIN " + std::to_string(userUin)));
        }
        return;
    }
    fetch(
        "trpc.msg.register_proxy.RegisterProxy.SsoGetC2cMsg",
        protocol::buildGetC2CMsgRequest(uid, startSequence, endSequence, userUin),
        protocol::parseGetC2CMsgResponse,
        std::move(callback));
}

void MessageHistory::getRoamHistory(
    std::uint64_t userUin,
    std::uint32_t time,
    std::uint32_t count,
    std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback) {
    std::string uid = directory_->contacts.resolveUid(userUin);
    if (uid.empty()) {
        if (callback) {
            callback(std::unexpected("Cannot get roam history: UID unavailable for UIN " + std::to_string(userUin)));
        }
        return;
    }
    fetch(
        "trpc.msg.register_proxy.RegisterProxy.SsoGetRoamMsg",
        protocol::buildGetRoamMsgRequest(uid, time, count),
        protocol::parseGetRoamMsgResponse,
        std::move(callback));
}

}  // namespace deepsuki::qqnt::runtime::detail
