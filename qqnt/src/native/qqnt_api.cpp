#include "deepsuki/qqnt/native/qqnt_api.h"


import std;
import deepsuki.qqnt.milky.server;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.session.bot_session_types;
import deepsuki.qqnt.onebot11.server;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.session.bot_session;

#include "qqnt_api_internal.hpp"

import nlohmann.json;
import mcpplibs.mwrap.trantor;

struct ds_qqnt_instance {
    std::unique_ptr<trantor::EventLoopThread> loopThread;
    std::shared_ptr<deepsuki::qqnt::session::BotSession> session;
    std::shared_ptr<deepsuki::qqnt::runtime::BotClient> client;
    std::unique_ptr<deepsuki::qqnt::onebot11::OneBot11Server> ob11;
    std::unique_ptr<deepsuki::qqnt::milky::MilkyServer> milky;
    std::mutex invokeMutex;
    std::shared_ptr<deepsuki::qqnt::onebot11::OneBot11Server> invokeRunner;

    ds_qqnt_event_cb eventCb{nullptr};
    void* userData{nullptr};
    std::mutex errorMutex;
    std::string lastError;
    uint64_t listenerId{0};
    bool reportSelfMessage{false};
};

namespace {

thread_local std::string gCreateError;

void setError(ds_qqnt_handle_t handle, std::string msg) {
    if (!handle) {
        gCreateError = std::move(msg);
        return;
    }
    std::lock_guard lock(handle->errorMutex);
    handle->lastError = std::move(msg);
}

}  // namespace

extern "C" {

uint32_t ds_qqnt_abi_version(void) {
    return DS_QQNT_ABI_VERSION;
}

ds_qqnt_handle_t ds_qqnt_create(
    const char* config_json,
    ds_qqnt_event_cb event_cb,
    void* user_data) {
    auto parsedConfig = deepsuki::qqnt::native_detail::parseCreateConfig(config_json);
    if (!parsedConfig.has_value()) {
        gCreateError = parsedConfig.error();
        return nullptr;
    }
    auto sessCfg = std::move(parsedConfig->session);
    const bool sukiCommand = parsedConfig->sukiCommand;
    const bool reportSelfMessage = parsedConfig->reportSelfMessage;

    auto inst = std::make_unique<ds_qqnt_instance>();
    inst->reportSelfMessage = reportSelfMessage;
    inst->eventCb = event_cb;
    inst->userData = user_data;
    inst->loopThread = std::make_unique<trantor::EventLoopThread>("ds-qqnt-native");
    inst->loopThread->run();
    trantor::EventLoop* loop = inst->loopThread->getLoop();

    std::promise<void> initPromise;
    auto initFuture = initPromise.get_future();
    ds_qqnt_instance* rawPtr = inst.get();
    loop->runInLoop([rawPtr, &sessCfg, sukiCommand, &initPromise]() {
        rawPtr->session = std::make_shared<deepsuki::qqnt::session::BotSession>(
            rawPtr->loopThread->getLoop(), sessCfg);
        rawPtr->client = std::make_shared<deepsuki::qqnt::runtime::BotClient>(rawPtr->session);
        rawPtr->client->setSukiCommandEnabled(sukiCommand);

        auto callbacks = deepsuki::qqnt::native_detail::makeBotClientCallbacks(
            rawPtr->eventCb,
            rawPtr->userData,
            rawPtr->reportSelfMessage,
            [rawPtr]() { return rawPtr->session ? rawPtr->session->uin() : 0; });
        rawPtr->listenerId = rawPtr->client->addListener(std::move(callbacks));
        initPromise.set_value();
    });
    initFuture.wait();
    return inst.release();
}

void ds_qqnt_destroy(ds_qqnt_handle_t handle) {
    if (!handle) {
        return;
    }
    trantor::EventLoop* loop = handle->loopThread ? handle->loopThread->getLoop() : nullptr;
    if (loop) {
        std::promise<void> stopPromise;
        auto stopFuture = stopPromise.get_future();
        loop->runInLoop([handle, &stopPromise]() {
            if (handle->ob11) {
                handle->ob11->stop();
                handle->ob11.reset();
            }
            {
                std::lock_guard lock(handle->invokeMutex);
                handle->invokeRunner.reset();
            }
            if (handle->milky) {
                handle->milky->stop();
                handle->milky.reset();
            }
            if (handle->client && handle->listenerId != 0) {
                handle->client->removeListener(handle->listenerId);
                handle->listenerId = 0;
            }
            handle->client.reset();
            handle->session.reset();
            stopPromise.set_value();
        });
        stopFuture.wait();
    }
    handle->loopThread.reset();
    delete handle;
}

int32_t ds_qqnt_start_qr_login(ds_qqnt_handle_t handle) {
    if (!handle || !handle->session) {
        setError(handle, "Invalid handle");
        return -1;
    }
    handle->session->startQrLogin();
    return 0;
}

int32_t ds_qqnt_logout(ds_qqnt_handle_t handle) {
    if (!handle || !handle->session) {
        setError(handle, "Invalid handle");
        return -1;
    }
    handle->session->logout();
    return 0;
}

int32_t ds_qqnt_is_online(ds_qqnt_handle_t handle) {
    return (handle && handle->session && handle->session->isOnline()) ? 1 : 0;
}

uint64_t ds_qqnt_get_uin(ds_qqnt_handle_t handle) {
    return (handle && handle->session) ? handle->session->uin() : 0;
}

int32_t ds_qqnt_send_group_text(
    ds_qqnt_handle_t handle,
    uint64_t group_uin,
    const char* text_utf8,
    ds_qqnt_result_cb cb,
    void* user_data) {
    if (!handle || !handle->client || !text_utf8) {
        setError(handle, "Invalid argument");
        return -1;
    }
    std::vector<deepsuki::qqnt::protocol::MessageSegment> segs = {
        deepsuki::qqnt::protocol::MessageSegment::makeText(text_utf8),
    };
    handle->client->sendGroupMessage(
        group_uin,
        std::move(segs),
        [cb, user_data](std::expected<deepsuki::qqnt::runtime::SentMessageInfo, std::string> res) {
            if (!cb) return;
            if (!res.has_value()) {
                cb(-1, res.error().c_str(), user_data);
                return;
            }
            const std::string out = nlohmann::json{{"message_id", res->messageId}}.dump();
            cb(0, out.c_str(), user_data);
        });
    return 0;
}

int32_t ds_qqnt_send_private_text(
    ds_qqnt_handle_t handle,
    uint64_t user_uin,
    const char* text_utf8,
    ds_qqnt_result_cb cb,
    void* user_data) {
    if (!handle || !handle->client || !text_utf8) {
        setError(handle, "Invalid argument");
        return -1;
    }
    std::vector<deepsuki::qqnt::protocol::MessageSegment> segs = {
        deepsuki::qqnt::protocol::MessageSegment::makeText(text_utf8),
    };
    handle->client->sendPrivateMessage(
        user_uin,
        std::move(segs),
        [cb, user_data](std::expected<deepsuki::qqnt::runtime::SentMessageInfo, std::string> res) {
            if (!cb) return;
            if (!res.has_value()) {
                cb(-1, res.error().c_str(), user_data);
                return;
            }
            const std::string out = nlohmann::json{{"message_id", res->messageId}}.dump();
            cb(0, out.c_str(), user_data);
        });
    return 0;
}

int32_t ds_qqnt_invoke_onebot11(
    ds_qqnt_handle_t handle,
    const char* action,
    const char* params_json,
    ds_qqnt_result_cb cb,
    void* user_data) {
    if (!handle || !handle->client || !action) {
        setError(handle, "Invalid argument");
        return -1;
    }
    nlohmann::json params = nlohmann::json::object();
    if (params_json && params_json[0] != '\0') {
        params = nlohmann::json::parse(params_json, nullptr, false);
        if (params.is_discarded() || !params.is_object()) {
            setError(handle, "Invalid params_json");
            return -1;
        }
    }
    std::shared_ptr<deepsuki::qqnt::onebot11::OneBot11Server> runner;
    {
        std::lock_guard lock(handle->invokeMutex);
        if (!handle->invokeRunner) {
            deepsuki::qqnt::onebot11::OneBot11Config cfg;
            cfg.enableHttp = false;
            cfg.enableWs = false;
            cfg.enableHeartbeats = false;
            handle->invokeRunner = std::make_shared<deepsuki::qqnt::onebot11::OneBot11Server>(
                handle->loopThread->getLoop(), handle->client, cfg);
        }
        runner = handle->invokeRunner;
    }
    runner->invokeAction(action, params, [runner, cb, user_data](nlohmann::json resp) {
        if (!cb) return;
        const int32_t rc = resp.contains("retcode") ? resp["retcode"].get<int32_t>() : 0;
        const std::string dumped = resp.dump();
        cb(rc, dumped.c_str(), user_data);
    });
    return 0;
}

int32_t ds_qqnt_start_onebot11(ds_qqnt_handle_t handle, const char* config_json) {
    if (!handle || !handle->client) {
        setError(handle, "Invalid handle");
        return -1;
    }
    auto parsedConfig = deepsuki::qqnt::native_detail::parseOneBot11Config(config_json);
    if (!parsedConfig.has_value()) {
        setError(handle, parsedConfig.error());
        return -1;
    }
    auto cfg = std::move(*parsedConfig);

    std::promise<void> p;
    auto f = p.get_future();
    handle->loopThread->getLoop()->runInLoop([handle, cfg = std::move(cfg), &p]() mutable {
        if (handle->ob11) {
            handle->ob11->stop();
            handle->ob11.reset();
        }
        handle->ob11 = std::make_unique<deepsuki::qqnt::onebot11::OneBot11Server>(
            handle->loopThread->getLoop(), handle->client, std::move(cfg));
        handle->ob11->start();
        p.set_value();
    });
    f.wait();
    return 0;
}

void ds_qqnt_stop_onebot11(ds_qqnt_handle_t handle) {
    if (!handle || !handle->loopThread) return;
    std::promise<void> p;
    auto f = p.get_future();
    handle->loopThread->getLoop()->runInLoop([handle, &p]() {
        if (handle->ob11) {
            handle->ob11->stop();
            handle->ob11.reset();
        }
        p.set_value();
    });
    f.wait();
}

int32_t ds_qqnt_start_milky(ds_qqnt_handle_t handle, const char* config_json) {
    if (!handle || !handle->client) {
        setError(handle, "Invalid handle");
        return -1;
    }
    auto parsedConfig = deepsuki::qqnt::native_detail::parseMilkyConfig(config_json);
    if (!parsedConfig.has_value()) {
        setError(handle, parsedConfig.error());
        return -1;
    }
    auto cfg = std::move(*parsedConfig);

    std::promise<void> p;
    auto f = p.get_future();
    handle->loopThread->getLoop()->runInLoop([handle, cfg = std::move(cfg), &p]() mutable {
        if (handle->milky) {
            handle->milky->stop();
            handle->milky.reset();
        }
        handle->milky = std::make_unique<deepsuki::qqnt::milky::MilkyServer>(
            handle->loopThread->getLoop(), handle->client, std::move(cfg));
        handle->milky->start();
        p.set_value();
    });
    f.wait();
    return 0;
}

void ds_qqnt_stop_milky(ds_qqnt_handle_t handle) {
    if (!handle || !handle->loopThread) return;
    std::promise<void> p;
    auto f = p.get_future();
    handle->loopThread->getLoop()->runInLoop([handle, &p]() {
        if (handle->milky) {
            handle->milky->stop();
            handle->milky.reset();
        }
        p.set_value();
    });
    f.wait();
}

const char* ds_qqnt_last_error(ds_qqnt_handle_t handle) {
    if (!handle) {
        return gCreateError.c_str();
    }
    std::lock_guard lock(handle->errorMutex);
    return handle->lastError.c_str();
}

}  // extern "C"
