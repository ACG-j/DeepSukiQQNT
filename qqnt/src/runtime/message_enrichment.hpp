#pragma once

#include "deepsuki/qqnt/runtime/contact_cache.hpp"
#include "deepsuki/qqnt/runtime/message_id_store.hpp"

#include <variant>

import deepsuki.qqnt.protocol.push_events;

namespace deepsuki::qqnt::runtime::detail {

// Shared by live pushes and fetched history. Only notices mark existing records recalled.
void enrichMessage(ContactCache& contacts, protocol::BotMessage& msg);
void enrichEvent(ContactCache& contacts, MessageIdStore& messageStore, protocol::PushEvent& ev);

}  // namespace deepsuki::qqnt::runtime::detail
