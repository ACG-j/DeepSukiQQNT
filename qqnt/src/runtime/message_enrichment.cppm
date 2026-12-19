export module deepsuki.qqnt.runtime.message_enrichment;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.push_events;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.message_id_store;

export namespace deepsuki::qqnt::runtime::detail {

// Shared by live pushes and fetched history. Only notices mark existing records recalled.
void enrichMessage(ContactCache& contacts, protocol::BotMessage& msg);
void enrichEvent(ContactCache& contacts, MessageIdStore& messageStore, protocol::PushEvent& ev);

}  // namespace deepsuki::qqnt::runtime::detail
