module;
#include <atomic>
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.action_router;
import std;
import deepsuki.qqnt.onebot11.action_account;
import deepsuki.qqnt.onebot11.action_contacts;
import deepsuki.qqnt.onebot11.action_files;
import deepsuki.qqnt.onebot11.action_group;
import deepsuki.qqnt.onebot11.action_history;
import deepsuki.qqnt.onebot11.action_interactions;
import deepsuki.qqnt.onebot11.action_media;
import deepsuki.qqnt.onebot11.action_messages;
import deepsuki.qqnt.onebot11.action_qzone;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.runtime.bot_client;

namespace deepsuki::qqnt::onebot11 {

ActionRouter::ActionRouter(
    std::shared_ptr<runtime::BotClient> client,
    std::shared_ptr<const OneBot11Config> config)
    : client_(std::move(client)),
      config_(std::move(config)),
      groupHistory_(std::make_shared<GroupHistoryActions>(client_, config_->postFormat)) {}

void ActionRouter::cancelHistory() {
    groupHistory_->cancel();
}

void ActionRouter::invokeAction(
    const std::string& action,
    const nlohmann::json& params,
    std::function<void(nlohmann::json)> callback) {
    if (!client_) {
        callback(errResp(10004, "BotClient is not configured"));
        return;
    }

    ActionCompletion finish(std::move(callback));

    if (config_->managementOnly) {
        if (!config_->managementHandler || action.rfind("management/", 0) != 0) {
            finish(errResp(1404, "Unsupported management action"));
            return;
        }
        try {
            auto result = config_->managementHandler(action, params);
            if (!result) finish(errResp(10003, result.error()));
            else finish(okResp(std::move(*result)));
        } catch (const std::exception&) {
            finish(errResp(10003, "Invalid management request"));
        }
        return;
    }

    if (action == "get_status") {
        return getStatus(*client_, std::move(finish));
    }
    if (action == "get_version_info") {
        return getVersionInfo(std::move(finish));
    }
    if (action == "get_login_info") {
        return getLoginInfo(*client_, std::move(finish));
    }
    if (action == "can_send_image" || action == "can_send_record") {
        return canSendMedia(std::move(finish));
    }
    if (action == "get_image") {
        return getImage(*client_, params, std::move(finish));
    }
    if (action == "get_msg") {
        return getMessage(*client_, params, config_->postFormat, std::move(finish));
    }
    if (action == "send_private_msg" || action == "send_group_msg" || action == "send_msg") {
        return sendMessage(*client_, action, params, std::move(finish));
    }
    if (action == "delete_msg") {
        return deleteMessage(*client_, params, std::move(finish));
    }
    if (action == "get_friend_list") {
        return getFriendList(*client_, params, std::move(finish));
    }
    if (action == "get_group_list") {
        return getGroupList(*client_, params, std::move(finish));
    }
    if (action == "get_group_info") {
        return getGroupInfo(*client_, params, std::move(finish));
    }
    if (action == "get_group_member_list") {
        return getGroupMemberList(*client_, params, std::move(finish));
    }
    if (action == "get_group_member_info") {
        return getGroupMemberInfo(*client_, params, std::move(finish));
    }
    if (action == "get_stranger_info") {
        return getStrangerInfo(*client_, params, std::move(finish));
    }
    if (action == "get_group_msg_history") {
        return groupHistory_->getGroupHistory(params, std::move(finish));
    }
    if (action == "set_essence_msg" || action == "delete_essence_msg") {
        return setEssenceMessage(*client_, action, params, std::move(finish));
    }
    if (action == "set_group_add_request") {
        return setGroupAddRequest(*client_, params, std::move(finish));
    }
    if (action == "get_cookies" || action == "get_csrf_token" || action == "get_credentials") {
        return getAccountCredentials(*client_, action, params, std::move(finish));
    }
    if (action == "set_group_whole_ban") {
        return setGroupWholeBan(*client_, params, std::move(finish));
    }
    if (action == "set_group_ban") {
        return setGroupBan(*client_, params, std::move(finish));
    }
    if (action == "set_group_kick") {
        return setGroupKick(*client_, params, std::move(finish));
    }
    if (action == "set_group_name") {
        return setGroupName(*client_, params, std::move(finish));
    }
    if (action == "set_group_card") {
        return setGroupCard(*client_, params, std::move(finish));
    }
    if (action == "set_group_special_title") {
        return setGroupSpecialTitle(*client_, params, std::move(finish));
    }
    if (action == "set_group_leave") {
        return setGroupLeave(*client_, params, std::move(finish));
    }
    if (action == "set_group_remark") {
        return setGroupRemark(*client_, params, std::move(finish));
    }
    if (action == "group_poke" || action == "friend_poke" || action == "send_poke") {
        return sendPoke(*client_, action, params, std::move(finish));
    }
    if (action == "set_msg_emoji_like" || action == "set_group_reaction") {
        return setGroupReaction(*client_, params, std::move(finish));
    }
    if (action == "set_group_sign" || action == "send_group_sign") {
        return sendGroupSign(*client_, params, std::move(finish));
    }
    if (action == "get_friend_msg_history") {
        return getFriendHistory(*client_, params, config_->postFormat, std::move(finish));
    }
    if (action == "get_group_at_all_remain") {
        return getGroupAtAllRemain(*client_, params, std::move(finish));
    }
    if (action == "set_online_status") {
        return setOnlineStatus(*client_, params, std::move(finish));
    }
    if (action == "upload_group_file" || action == "upload_private_file") {
        return uploadFile(*client_, action, params, std::move(finish));
    }
    if (action == "qzone_list_albums" || action == "qzone_list_photos" || action == "qzone_list_group_albums" ||
        action == "qzone_list_feeds") {
        return listQzoneContent(*client_, action, params, std::move(finish));
    }
    if (action == "qzone_publish" || action == "qzone_delete" || action == "qzone_comment" ||
        action == "qzone_create_album" || action == "qzone_delete_album" || action == "qzone_delete_photo") {
        return mutateQzoneContent(*client_, action, params, std::move(finish));
    }
    if (action == "set_group_admin") {
        return setGroupAdmin(*client_, params, std::move(finish));
    }
    if (action == "delete_friend") {
        return deleteFriend(*client_, params, std::move(finish));
    }
    if (action == "set_friend_add_request") {
        return setFriendAddRequest(*client_, params, std::move(finish));
    }
    if (action == "send_like") {
        return sendLike(*client_, params, std::move(finish));
    }
    if (action == "get_rkey") {
        return getRKeys(*client_, std::move(finish));
    }
    if (action == ".ocr_image" || action == "ocr_image") {
        return ocrImage(*client_, params, std::move(finish));
    }
    if (action == "recall_poke" || action == "delete_poke") {
        return recallPoke(*client_, params, std::move(finish));
    }
    if (action == "get_group_files" || action == "get_group_root_files") {
        return getGroupFiles(*client_, params, std::move(finish));
    }
    if (action == "get_group_file_url") {
        return getGroupFileUrl(*client_, params, std::move(finish));
    }
    if (action == "delete_group_file" || action == "create_group_file_folder" || action == "delete_group_folder") {
        return mutateGroupFiles(*client_, action, params, std::move(finish));
    }
    if (action == "set_input_status") {
        return setInputStatus(client_, params, std::move(finish));
    }
    if (action == "send_group_forward_msg" || action == "send_private_forward_msg") {
        return sendForwardMessage(*client_, action, params, std::move(finish));
    }
    if (action == "get_forward_msg") {
        return getForwardMessage(*client_, params, config_->postFormat, std::move(finish));
    }

    if (action == "qzone_like" ||
        action == "get_qun_feeds" || action == "qzone_group_like" ||
        action == "set_qq_profile" || action == "set_qq_avatar" || action == "set_group_portrait") {
        finish(errResp(
            1404,
            action + " is not implemented: the request format has not been verified"));
        return;
    }

    finish(errResp(1404, "Unsupported OneBot 11 action: " + action));
}

} // namespace deepsuki::qqnt::onebot11
