module;
#include <atomic>

module deepsuki.qqnt.onebot11.action_router;
import std;
import nlohmann.json;
import deepsuki.qqnt.onebot11.action_account;
import deepsuki.qqnt.onebot11.action_contacts;
import deepsuki.qqnt.onebot11.action_file_download;
import deepsuki.qqnt.onebot11.action_files;
import deepsuki.qqnt.onebot11.action_group;
import deepsuki.qqnt.onebot11.action_group_web;
import deepsuki.qqnt.onebot11.action_history;
import deepsuki.qqnt.onebot11.action_interactions;
import deepsuki.qqnt.onebot11.action_media;
import deepsuki.qqnt.onebot11.action_messages;
import deepsuki.qqnt.onebot11.action_ptt_trans;
import deepsuki.qqnt.onebot11.action_qzone;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.runtime.bot_client;

namespace deepsuki::qqnt::onebot11 {

struct ActionRouter::Impl {
    std::shared_ptr<runtime::BotClient> client;
    std::shared_ptr<const OneBot11Config> config;
    std::shared_ptr<GroupHistoryActions> groupHistory;
    std::shared_ptr<PttTransActions> pttTrans;

    Impl(std::shared_ptr<runtime::BotClient> bot, std::shared_ptr<const OneBot11Config> cfg)
        : client(std::move(bot)),
          config(std::move(cfg)),
          groupHistory(std::make_shared<GroupHistoryActions>(client, config->postFormat)),
          pttTrans(std::make_shared<PttTransActions>(client)) {}

    ~Impl() {
        pttTrans->stop();
    }
};

ActionRouter::ActionRouter(
    std::shared_ptr<runtime::BotClient> client,
    std::shared_ptr<const OneBot11Config> config)
    : impl_(std::make_unique<Impl>(std::move(client), std::move(config))) {}

ActionRouter::~ActionRouter() = default;

void ActionRouter::cancelHistory() {
    impl_->groupHistory->cancel();
}

void ActionRouter::invokeAction(
    const std::string& action,
    const nlohmann::json& params,
    std::function<void(nlohmann::json)> callback) {
    if (!impl_->client) {
        callback(errResp(10004, "BotClient is not configured"));
        return;
    }

    ActionCompletion finish(std::move(callback));

    if (impl_->config->managementOnly) {
        if (!impl_->config->managementHandler || action.rfind("management/", 0) != 0) {
            finish(errResp(1404, "Unsupported management action"));
            return;
        }
        try {
            auto result = impl_->config->managementHandler(action, params);
            if (!result) finish(errResp(10003, result.error()));
            else finish(okResp(std::move(*result)));
        } catch (const std::exception&) {
            finish(errResp(10003, "Invalid management request"));
        }
        return;
    }

    if (action == "get_status") {
        return getStatus(*impl_->client, std::move(finish));
    }
    if (action == "get_version_info") {
        return getVersionInfo(std::move(finish));
    }
    if (action == "get_login_info") {
        return getLoginInfo(*impl_->client, std::move(finish));
    }
    if (action == "can_send_image" || action == "can_send_record") {
        return canSendMedia(std::move(finish));
    }
    if (action == "get_image") {
        return getImage(*impl_->client, params, std::move(finish));
    }
    if (action == "get_record") {
        return getRecord(*impl_->client, params, std::move(finish));
    }
    if (action == "get_video") {
        return getVideo(*impl_->client, params, std::move(finish));
    }
    if (action == "fetch_ptt_text" || action == "get_ptt_text" || action == "get_record_text") {
        return impl_->pttTrans->fetchPttText(params, std::move(finish));
    }
    if (action == "get_msg") {
        return getMessage(*impl_->client, params, impl_->config->postFormat, std::move(finish));
    }
    if (action == "send_private_msg" || action == "send_group_msg" || action == "send_msg") {
        return sendMessage(*impl_->client, action, params, std::move(finish));
    }
    if (action == "delete_msg") {
        return deleteMessage(*impl_->client, params, std::move(finish));
    }
    if (action == "mark_msg_as_read" || action == "mark_group_msg_as_read" ||
        action == "mark_private_msg_as_read" || action == "_mark_all_as_read") {
        return markMessageAsRead(*impl_->client, action, params, std::move(finish));
    }
    if (action == "get_friend_list") {
        return getFriendList(*impl_->client, params, std::move(finish));
    }
    if (action == "get_friends_with_category") {
        return getFriendsWithCategory(*impl_->client, params, std::move(finish));
    }
    if (action == "get_unidirectional_friend_list") {
        return getUnidirectionalFriendList(*impl_->client, std::move(finish));
    }
    if (action == "get_recent_contact") {
        return getRecentContact(*impl_->client, params, std::move(finish));
    }
    if (action == "get_group_list") {
        return getGroupList(*impl_->client, params, std::move(finish));
    }
    if (action == "get_group_info") {
        return getGroupInfo(*impl_->client, params, std::move(finish));
    }
    if (action == "get_group_member_list") {
        return getGroupMemberList(*impl_->client, params, std::move(finish));
    }
    if (action == "get_group_member_info") {
        return getGroupMemberInfo(*impl_->client, params, std::move(finish));
    }
    if (action == "get_stranger_info") {
        return getStrangerInfo(*impl_->client, params, std::move(finish));
    }
    if (action == "get_group_msg_history") {
        return impl_->groupHistory->getGroupHistory(params, std::move(finish));
    }
    if (action == "set_essence_msg" || action == "delete_essence_msg") {
        return setEssenceMessage(*impl_->client, action, params, std::move(finish));
    }
    if (action == "set_group_add_request") {
        return setGroupAddRequest(*impl_->client, params, std::move(finish));
    }
    if (action == "get_cookies" || action == "get_csrf_token" || action == "get_credentials") {
        return getAccountCredentials(*impl_->client, action, params, std::move(finish));
    }
    if (action == "get_clientkey") {
        return getClientKey(*impl_->client, std::move(finish));
    }
    if (action == "set_group_whole_ban") {
        return setGroupWholeBan(*impl_->client, params, std::move(finish));
    }
    if (action == "set_group_ban") {
        return setGroupBan(*impl_->client, params, std::move(finish));
    }
    if (action == "set_group_kick") {
        return setGroupKick(*impl_->client, params, std::move(finish));
    }
    if (action == "set_group_name") {
        return setGroupName(*impl_->client, params, std::move(finish));
    }
    if (action == "set_group_card") {
        return setGroupCard(*impl_->client, params, std::move(finish));
    }
    if (action == "set_group_special_title") {
        return setGroupSpecialTitle(*impl_->client, params, std::move(finish));
    }
    if (action == "set_group_leave") {
        return setGroupLeave(*impl_->client, params, std::move(finish));
    }
    if (action == "set_group_remark") {
        return setGroupRemark(*impl_->client, params, std::move(finish));
    }
    if (action == "group_poke" || action == "friend_poke" || action == "send_poke") {
        return sendPoke(*impl_->client, action, params, std::move(finish));
    }
    if (action == "set_msg_emoji_like" || action == "set_group_reaction") {
        return setGroupReaction(*impl_->client, params, std::move(finish));
    }
    if (action == "set_group_sign" || action == "send_group_sign") {
        return sendGroupSign(*impl_->client, params, std::move(finish));
    }
    if (action == "get_friend_msg_history") {
        return getFriendHistory(*impl_->client, params, impl_->config->postFormat, std::move(finish));
    }
    if (action == "get_group_at_all_remain") {
        return getGroupAtAllRemain(*impl_->client, params, std::move(finish));
    }
    if (action == "set_online_status") {
        return setOnlineStatus(*impl_->client, params, std::move(finish));
    }
    if (action == "set_self_longnick") {
        return setSelfLongNick(*impl_->client, params, std::move(finish));
    }
    if (action == "get_online_clients") {
        return getOnlineClients(std::move(finish));
    }
    if (action == "set_qq_profile") {
        return setQqProfile(*impl_->client, params, std::move(finish));
    }
    if (action == "set_qq_avatar") {
        return setQqAvatar(*impl_->client, params, std::move(finish));
    }
    if (action == "set_group_portrait") {
        return setGroupPortrait(*impl_->client, params, std::move(finish));
    }
    if (action == "upload_group_file" || action == "upload_private_file") {
        return uploadFile(*impl_->client, action, params, std::move(finish));
    }
    if (action == "qzone_list_albums" || action == "qzone_list_photos" || action == "qzone_list_group_albums" ||
        action == "qzone_list_feeds") {
        return listQzoneContent(*impl_->client, action, params, std::move(finish));
    }
    if (action == "qzone_publish" || action == "qzone_delete" || action == "qzone_comment" ||
        action == "qzone_like" || action == "qzone_create_album" ||
        action == "qzone_delete_album" || action == "qzone_delete_photo") {
        return mutateQzoneContent(*impl_->client, action, params, std::move(finish));
    }
    if (action == "set_group_admin") {
        return setGroupAdmin(*impl_->client, params, std::move(finish));
    }
    if (action == "set_group_owner") {
        return setGroupOwner(*impl_->client, params, std::move(finish));
    }
    if (action == "set_pin_group" || action == "set_group_top") {
        return setPinGroup(*impl_->client, params, std::move(finish));
    }
    if (action == "set_pin_friend" || action == "set_friend_top") {
        return setPinFriend(*impl_->client, params, std::move(finish));
    }
    if (action == "get_friend_requests" || action == "get_doubt_friends_add_request") {
        return getFriendRequests(*impl_->client, std::move(finish));
    }
    if (action == "get_group_shut_list") {
        return getGroupShutList(*impl_->client, params, std::move(finish));
    }
    if (action == "get_group_system_msg") {
        return getGroupSystemMsg(*impl_->client, params, std::move(finish));
    }
    if (action == "get_group_notice" || action == "_get_group_notice") {
        return getGroupNotice(*impl_->client, params, std::move(finish));
    }
    if (action == "send_group_notice" || action == "_send_group_notice") {
        return sendGroupNotice(*impl_->client, params, std::move(finish));
    }
    if (action == "get_group_honor_info") {
        return getGroupHonorInfo(*impl_->client, params, std::move(finish));
    }
    if (action == "delete_friend") {
        return deleteFriend(*impl_->client, params, std::move(finish));
    }
    if (action == "set_friend_add_request") {
        return setFriendAddRequest(*impl_->client, params, std::move(finish));
    }
    if (action == "send_like") {
        return sendLike(*impl_->client, params, std::move(finish));
    }
    if (action == "get_rkey") {
        return getRKeys(*impl_->client, std::move(finish));
    }
    if (action == ".ocr_image" || action == "ocr_image") {
        return ocrImage(*impl_->client, params, std::move(finish));
    }
    if (action == "recall_poke" || action == "delete_poke") {
        return recallPoke(*impl_->client, params, std::move(finish));
    }
    if (action == "get_group_files" || action == "get_group_root_files" ||
        action == "get_group_files_by_folder") {
        return getGroupFiles(*impl_->client, params, std::move(finish));
    }
    if (action == "get_group_file_system_info") {
        return getGroupFileSystemInfo(*impl_->client, params, std::move(finish));
    }
    if (action == "get_group_file_url") {
        return getGroupFileUrl(*impl_->client, params, std::move(finish));
    }
    if (action == "get_private_file_url") {
        return getPrivateFileUrl(*impl_->client, params, std::move(finish));
    }
    if (action == "get_file") {
        return getFile(*impl_->client, params, std::move(finish));
    }
    if (action == "download_file") {
        return downloadFile(*impl_->client, params, std::move(finish));
    }
    if (action == "delete_group_file" || action == "create_group_file_folder" ||
        action == "delete_group_folder" || action == "move_group_file" ||
        action == "rename_group_file" || action == "rename_group_file_folder" ||
        action == "trans_group_file" || action == "persist_group_file") {
        return mutateGroupFiles(*impl_->client, action, params, std::move(finish));
    }
    if (action == "set_input_status") {
        return setInputStatus(impl_->client, params, std::move(finish));
    }
    if (action == "send_group_forward_msg" || action == "send_private_forward_msg") {
        return sendForwardMessage(*impl_->client, action, params, std::move(finish));
    }
    if (action == "get_forward_msg") {
        return getForwardMessage(*impl_->client, params, impl_->config->postFormat, std::move(finish));
    }

    if (action == "get_qun_feeds" || action == "qzone_group_like") {
        finish(errResp(
            1404,
            action + " is not implemented: the request format has not been verified"));
        return;
    }

    finish(errResp(1404, "Unsupported OneBot 11 action: " + action));
}

} // namespace deepsuki::qqnt::onebot11
