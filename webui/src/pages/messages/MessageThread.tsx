import { useMemo, type RefObject } from "react";
import { describeError, type ApiError } from "../../api/client";
import type { ConversationTarget, Message } from "../../api/types";
import { Avatar } from "../../components/Avatar";
import { Button } from "../../components/Controls";
import { MessageBody } from "../../components/MessageBody";
import { EmptyState, ErrorState, SkeletonRows } from "../../components/States";
import { dayLabel, formatTimeOfDay } from "../../utils/format";
import { pendingSegments, type PendingSend } from "./types";

export function MessageThread({
  current,
  accountId,
  messages,
  visiblePending,
  hasMoreOlder,
  loadingOlder,
  pageLoading,
  hasPage,
  activeError,
  flashId,
  listRef,
  onScroll,
  onLoadOlder,
  onReloadPage,
  onStartReply,
  onShowQuote,
  onRetryPending,
  onRemovePending,
}: {
  current: ConversationTarget;
  accountId: string;
  messages: Message[];
  visiblePending: PendingSend[];
  hasMoreOlder: boolean;
  loadingOlder: boolean;
  pageLoading: boolean;
  hasPage: boolean;
  activeError: ApiError | null;
  flashId: number | null;
  listRef: RefObject<HTMLDivElement | null>;
  onScroll: (element: HTMLDivElement) => void;
  onLoadOlder: () => void;
  onReloadPage: () => void;
  onStartReply: (message: Message) => void;
  onShowQuote: (localId: number) => void;
  onRetryPending: (item: PendingSend) => void;
  onRemovePending: (id: number) => void;
}) {
  const grouped = useMemo(() => {
    const rows: { key: string; label: string; items: Message[] }[] = [];
    for (const message of messages) {
      const label = dayLabel(message.time);
      const last = rows[rows.length - 1];
      if (last && last.label === label) last.items.push(message);
      else rows.push({ key: `${label}-${message.id}`, label, items: [message] });
    }
    return rows;
  }, [messages]);

  return (
    <div
      className="chat-messages"
      ref={listRef}
      onScroll={(event) => onScroll(event.currentTarget)}
    >
      {hasMoreOlder && (
        <Button
          className="btn-secondary btn-sm self-center"
          onClick={onLoadOlder}
          disabled={loadingOlder}
        >
          {loadingOlder ? "加载中…" : "加载更早的消息"}
        </Button>
      )}

      {pageLoading && !hasPage && messages.length === 0 ? (
        <SkeletonRows rows={4} size="lg" />
      ) : activeError && messages.length === 0 ? (
        <ErrorState message={describeError(activeError)} onRetry={onReloadPage} />
      ) : grouped.length === 0 && visiblePending.length === 0 ? (
        <EmptyState
          title="还没有保存的消息"
          description="这个会话在本地没有记录。可以同步近期历史，或等待新消息。"
        />
      ) : (
        grouped.map((group) => (
          <div className="stack" key={group.key}>
            <span className="chat-day">{group.label}</span>
            {group.items.map((message) => {
              const classes = ["msg"];
              if (message.direction === "out") classes.push("msg-out");
              if (flashId === message.id) classes.push("is-flash");
              return (
                <article
                  className={classes.join(" ")}
                  data-message-id={message.id}
                  key={message.id}
                >
                  <Avatar
                    kind="user"
                    id={message.direction === "out" ? accountId : message.sender || current.peer}
                    label={message.name || message.sender}
                    size="sm"
                  />
                  <div className="msg-body">
                    <span className="msg-meta">
                      {message.name || message.sender} · {formatTimeOfDay(message.time)}
                      {message.direction === "out" && message.delivery === "sent" && (
                        <span className="msg-state" data-state="sent">
                          已发送
                        </span>
                      )}
                      {message.source_id && (
                        <Button
                          className="btn-link btn-sm"
                          onClick={() => onStartReply(message)}
                        >
                          回复
                        </Button>
                      )}
                    </span>
                    <MessageBody
                      segments={Array.isArray(message.message) ? message.message : []}
                      messageId={message.id}
                      onQuote={onShowQuote}
                    />
                  </div>
                </article>
              );
            })}
          </div>
        ))
      )}

      {visiblePending.map((item) => (
        <article className="msg msg-out" key={item.id}>
          <Avatar kind="user" id={accountId} label="我" size="sm" />
          <div className="msg-body">
            <span className="msg-meta">
              我 · 刚刚
              <span className="msg-state" data-state={item.state}>
                {item.state === "sending"
                  ? "发送中…"
                  : item.state === "failed"
                    ? "发送失败"
                    : "结果未知，可能已送达"}
              </span>
            </span>
            <MessageBody
              segments={pendingSegments(item.parts, item.reply)}
              localImage={item.image?.preview}
            />
            {item.state !== "sending" && (
              <div className="inline-actions">
                <span className="faint">{item.error}</span>
                <Button className="btn-link" onClick={() => onRetryPending(item)}>
                  {item.state === "failed" ? "重试" : "再次发送（可能重复）"}
                </Button>
                <Button className="btn-link" onClick={() => onRemovePending(item.id)}>
                  移除
                </Button>
              </div>
            )}
          </div>
        </article>
      ))}
    </div>
  );
}
