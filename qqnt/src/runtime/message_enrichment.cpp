module deepsuki.qqnt.runtime.message_enrichment;
import std;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.push_events;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.message_id_store;

namespace deepsuki::qqnt::runtime::detail {

void enrichMessage(ContactCache& contacts, protocol::BotMessage& msg) {
    contacts.learnIdentity(msg.senderUin, msg.senderUid);
    contacts.learnIdentity(msg.receiverUin, msg.receiverUid);

    if (msg.senderUin == 0 && !msg.senderUid.empty()) {
        msg.senderUin = contacts.resolveUin(msg.senderUid);
    }
    if (msg.peerUin == 0 && !msg.peerUid.empty()) {
        msg.peerUin = contacts.resolveUin(msg.peerUid);
    }

    if (msg.chatType == protocol::ChatType::Group && msg.senderName.empty() && msg.senderUin != 0) {
        if (auto member = contacts.findGroupMember(msg.peerUin, msg.senderUin); member.has_value()) {
            msg.senderCard = member->card;
            msg.senderName = !member->card.empty() ? member->card : member->nickname;
        }
    } else if (msg.chatType != protocol::ChatType::Group && msg.senderName.empty() && msg.senderUin != 0) {
        if (auto fr = contacts.findFriend(msg.senderUin); fr.has_value()) {
            msg.senderName = !fr->remark.empty() ? fr->remark : fr->nickname;
        }
    }

    for (auto& seg : msg.segments) {
        if (seg.kind == protocol::SegmentKind::Mention && !seg.mentionAll) {
            if (seg.targetUin == 0 && !seg.targetUid.empty()) {
                seg.targetUin = contacts.resolveUin(seg.targetUid);
            } else if (seg.targetUin != 0 && !seg.targetUid.empty()) {
                contacts.learnIdentity(seg.targetUin, seg.targetUid);
            }
        } else if (seg.kind == protocol::SegmentKind::Reply) {
            if (seg.replySenderUin == 0 && !seg.replySenderUid.empty()) {
                seg.replySenderUin = contacts.resolveUin(seg.replySenderUid);
            }
        }
    }
}

void enrichEvent(ContactCache& contacts, MessageIdStore& messageStore, protocol::PushEvent& ev) {
    if (auto* fr = std::get_if<protocol::FriendRecallNotice>(&ev)) {
        if (fr->fromUin == 0) {
            fr->fromUin = contacts.resolveUin(fr->fromUid);
        }
        if (fr->toUin == 0) {
            fr->toUin = contacts.resolveUin(fr->toUid);
        }
        const std::uint64_t peer = fr->fromUin != 0 ? fr->fromUin : fr->toUin;
        messageStore.markRecalled(protocol::ChatType::Private, peer, fr->sequence);
    } else if (auto* gr = std::get_if<protocol::GroupRecallNotice>(&ev)) {
        if (gr->operatorUin == 0) {
            gr->operatorUin = contacts.resolveUin(gr->operatorUid);
        }
        if (gr->authorUin == 0) {
            gr->authorUin = contacts.resolveUin(gr->authorUid);
        }
        messageStore.markRecalled(protocol::ChatType::Group, gr->groupUin, gr->sequence);
    } else if (auto* grx = std::get_if<protocol::GroupReactionNotice>(&ev)) {
        if (grx->operatorUin == 0) {
            grx->operatorUin = contacts.resolveUin(grx->operatorUid);
        }
    } else if (auto* mc = std::get_if<protocol::GroupMemberChangeNotice>(&ev)) {
        if (mc->memberUin == 0) {
            mc->memberUin = contacts.resolveUin(mc->memberUid);
        }
        if (mc->operatorUin == 0) {
            mc->operatorUin = contacts.resolveUin(mc->operatorUid);
        }
    } else if (auto* jr = std::get_if<protocol::GroupJoinRequestNotice>(&ev)) {
        if (jr->targetUin == 0) {
            jr->targetUin = contacts.resolveUin(jr->targetUid);
        }
    } else if (auto* inv = std::get_if<protocol::GroupInviteNotice>(&ev)) {
        if (inv->targetUin == 0) {
            inv->targetUin = contacts.resolveUin(inv->targetUid);
        }
        if (inv->invitorUin == 0) {
            inv->invitorUin = contacts.resolveUin(inv->invitorUid);
        }
    } else if (auto* mute = std::get_if<protocol::GroupMuteNotice>(&ev)) {
        if (mute->operatorUin == 0 && !mute->operatorUid.empty()) {
            mute->operatorUin = contacts.resolveUin(mute->operatorUid);
        }
        if (mute->targetUin == 0 && !mute->targetUid.empty()) {
            mute->targetUin = contacts.resolveUin(mute->targetUid);
        }
    } else if (auto* admin = std::get_if<protocol::GroupAdminNotice>(&ev)) {
        if (admin->targetUin == 0 && !admin->targetUid.empty()) {
            admin->targetUin = contacts.resolveUin(admin->targetUid);
        }
    }
}

}  // namespace deepsuki::qqnt::runtime::detail
