import type { ConversationTarget, GroupMember, Message, Segment } from "../../api/types";
import type { DraftPart } from "../../utils/draft";
import type { LocalImage } from "../../utils/images";

export type { ConversationTarget };

export type ReplyDraft = { sourceId: string; name: string; text: string };

export type PendingSend = {
  id: number;
  key: string;
  target: ConversationTarget;
  parts: DraftPart[];
  reply: ReplyDraft | null;
  image: LocalImage | null;
  state: "sending" | "failed" | "unknown";
  error?: string;
};

export type MemberState = {
  peer: string;
  items: GroupMember[];
  error: string | null;
  loading: boolean;
};

export const keyOf = (target: ConversationTarget) => `${target.kind}:${target.peer}`;

export function pendingSegments(parts: DraftPart[], reply: ReplyDraft | null): Segment[] {
  const segments: Segment[] = [];
  if (reply) segments.push({ type: "reply", data: { quote: { name: reply.name, text: reply.text } } });
  for (const part of parts) {
    if (part.type === "text") segments.push({ type: "text", data: { text: part.text } });
    else if (part.type === "at") segments.push({ type: "at", data: { qq: part.qq, name: part.name } });
    else segments.push({ type: "face", data: { id: String(part.id) } });
  }
  return segments;
}

export function mergeMessages(...groups: Message[][]): Message[] {
  const map = new Map<number, Message>();
  for (const group of groups) for (const item of group) map.set(item.id, item);
  return [...map.values()].sort((a, b) => a.time - b.time || a.id - b.id);
}
