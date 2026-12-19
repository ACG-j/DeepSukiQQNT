#include "message_history.hpp"

#include "contact_directory.hpp"
#include "message_enrichment.hpp"
#include "sso_dispatch.hpp"

#include "deepsuki/qqnt/protocol/message_codec.hpp"

#include <utility>

namespace deepsuki::qqnt::runtime::detail {

MessageHistory::MessageHistory(std::shared_ptr<ContactDirectory> directory, std::shared_ptr<MessageIdStore> store)
    : directory_(std::move(directory)), store_(std::move(store)) {}

void MessageHistory::recallMessageById(
    int64_t messageId,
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
        static_cast<uint32_t>(rec->timestamp),
        rec->clientSequence,
        std::move(done));
}

void MessageHistory::recallGroupMessage(
    uint64_t groupUin,
    uint64_t sequence,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        "trpc.msg.msg_svc.MsgService.SsoGroupRecallMsg",
        protocol::buildGroupRecallMsgRequest(groupUin, sequence),
        [](std::span<const uint8_t>) -> std::expected<void, std::string> { return {}; },
        std::move(callback));
}

void MessageHistory::recallPrivateMessage(
    uint64_t userUin,
    uint64_t sequence,
    uint32_t random,
    uint32_t timestamp,
    uint64_t clientSequence,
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
        [](std::span<const uint8_t>) -> std::expected<void, std::string> { return {}; },
        std::move(callback));
}

void MessageHistory::setEssenceMessage(
    uint64_t groupUin,
    uint64_t sequence,
    uint32_t random,
    bool enable,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        enable ? "OidbSvcTrpcTcp.0xeac_1" : "OidbSvcTrpcTcp.0xeac_2",
        protocol::buildSetEssenceOidb(groupUin, sequence, random, enable),
        protocol::parseSetEssenceOidb,
        std::move(callback));
}

void MessageHistory::fetch(std::string command, std::vector<uint8_t> payload, Parser parser,
                           std::function<void(Result)> callback) {
    const auto& session = directory_->session;
    const uint64_t selfUin = session ? session->uin() : 0;
    dispatchTypedSso(
        session, std::move(command), std::move(payload),
        [selfUin, parser, weakDirectory = std::weak_ptr{directory_}, weakStore = std::weak_ptr{store_}](
            std::span<const uint8_t> data) {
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
    uint64_t groupUin,
    uint64_t startSequence,
    uint64_t endSequence,
    std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback) {
    fetch(
        "trpc.msg.register_proxy.RegisterProxy.SsoGetGroupMsg",
        protocol::buildGetGroupMsgRequest(groupUin, startSequence, endSequence),
        protocol::parseGetGroupMsgResponse,
        std::move(callback));
}

void MessageHistory::getC2CHistory(
    uint64_t userUin,
    uint64_t startSequence,
    uint64_t endSequence,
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
    uint64_t userUin,
    uint32_t time,
    uint32_t count,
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
