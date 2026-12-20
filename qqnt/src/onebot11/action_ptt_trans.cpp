module;
#include <nlohmann/json.hpp>
#include <trantor/net/EventLoop.h>

module deepsuki.qqnt.onebot11.action_ptt_trans;
import std;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.protocol.account_ext;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.push_events;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::onebot11 {

PttTransActions::PttTransActions(std::shared_ptr<runtime::BotClient> client)
    : client_(std::move(client)) {}

PttTransActions::~PttTransActions() {
    stop();
}

void PttTransActions::start() {
    if (!client_) return;
    std::lock_guard lock(mutex_);
    if (listenerId_ != 0) return;
    runtime::BotClientCallbacks cb;
    cb.onNotice = [weak = weak_from_this()](const protocol::PushEvent& notice) {
        const auto* ptt = std::get_if<protocol::PttTransNotice>(&notice);
        if (!ptt || ptt->msgId == 0) return;
        auto self = weak.lock();
        if (!self) return;
        std::optional<ActionCompletion> finish;
        {
            std::lock_guard guard(self->mutex_);
            if (auto it = self->pending_.find(ptt->msgId); it != self->pending_.end()) {
                finish.emplace(std::move(it->second));
                self->pending_.erase(it);
            }
        }
        if (finish) (*finish)(okResp({{"text", ptt->text}}));
    };
    listenerId_ = client_->addListener(std::move(cb));
}

void PttTransActions::stop() {
    std::uint64_t listener = 0;
    std::unordered_map<std::uint64_t, ActionCompletion> cancelled;
    {
        std::lock_guard lock(mutex_);
        listener = listenerId_;
        listenerId_ = 0;
        cancelled.swap(pending_);
    }
    if (listener != 0 && client_) {
        client_->removeListener(listener);
    }
    for (auto& [_, finish] : cancelled) {
        finish(errResp(10003, "Voice transcription cancelled"));
    }
}

void PttTransActions::fetchPttText(const nlohmann::json& params, ActionCompletion finish) {
    const std::int64_t messageId = getJsonI64(params, "message_id");
    if (messageId == 0) {
        finish(errResp(10002, "Missing or invalid 'message_id'"));
        return;
    }
    if (!client_ || !client_->session() || !client_->session()->isOnline()) {
        finish(errResp(10003, "BotSession is not online"));
        return;
    }
    const auto rec = client_->messageStore().findById(messageId);
    if (!rec.has_value()) {
        finish(errResp(10004, "Message not found in cache"));
        return;
    }
    const protocol::MessageSegment* recordSeg = nullptr;
    for (const auto& seg : rec->segments) {
        if (seg.kind == protocol::SegmentKind::Record) {
            recordSeg = &seg;
            break;
        }
    }
    if (!recordSeg) {
        finish(errResp(10002, "Message does not contain a record segment"));
        return;
    }

    const bool isGroup = rec->chatType == protocol::ChatType::Group;
    protocol::PttTransRequest req;
    req.isGroup = isGroup;
    req.msgId = static_cast<std::uint64_t>(messageId);
    req.senderUin = rec->senderUin;
    req.peerUin = isGroup ? rec->peerUin : client_->session()->uin();
    req.uuid = recordSeg->fileId;
    req.md5Hex = recordSeg->fileMd5;
    req.duration = recordSeg->duration;
    req.fileSize = static_cast<std::uint32_t>(recordSeg->fileSize);
    req.format = recordSeg->subType;

    start();
    const std::uint64_t key = req.msgId;
    {
        std::lock_guard lock(mutex_);
        if (pending_.contains(key)) {
            finish(errResp(10003, "Voice transcription already in progress"));
            return;
        }
        pending_.emplace(key, std::move(finish));
    }

    auto* loop = client_->session()->eventLoop();
    if (loop) {
        loop->runAfter(20.0, [weak = weak_from_this(), key] {
            auto self = weak.lock();
            if (!self) return;
            std::optional<ActionCompletion> timedOut;
            {
                std::lock_guard guard(self->mutex_);
                if (auto it = self->pending_.find(key); it != self->pending_.end()) {
                    timedOut.emplace(std::move(it->second));
                    self->pending_.erase(it);
                }
            }
            if (timedOut) (*timedOut)(errResp(10003, "Voice transcription timed out"));
        });
    }

    client_->requestPttTrans(req, [weak = weak_from_this(), key](auto res) {
        auto self = weak.lock();
        if (!self) return;
        if (!res.has_value()) {
            std::optional<ActionCompletion> fail;
            {
                std::lock_guard guard(self->mutex_);
                if (auto it = self->pending_.find(key); it != self->pending_.end()) {
                    fail.emplace(std::move(it->second));
                    self->pending_.erase(it);
                }
            }
            if (fail) (*fail)(errResp(10003, res.error()));
            return;
        }
        if (!res->text.empty()) {
            std::optional<ActionCompletion> done;
            {
                std::lock_guard guard(self->mutex_);
                if (auto it = self->pending_.find(key); it != self->pending_.end()) {
                    done.emplace(std::move(it->second));
                    self->pending_.erase(it);
                }
            }
            if (done) (*done)(okResp({{"text", res->text}}));
        }
    });
}

}  // namespace deepsuki::qqnt::onebot11
