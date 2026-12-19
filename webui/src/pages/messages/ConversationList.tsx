import { useMemo, type RefObject } from "react";
import { RefreshCw, Search, X } from "lucide-react";
import { describeError } from "../../api/client";
import type { Conversation, ConversationTarget } from "../../api/types";
import { Avatar } from "../../components/Avatar";
import { Button, Tabs } from "../../components/Controls";
import { EmptyState, ErrorState, SkeletonRows } from "../../components/States";
import { formatTimeOfDay, messageText } from "../../utils/format";

export function ConversationList({
  items,
  loading,
  error,
  query,
  chatKind,
  current,
  listHeadingRef,
  selectedRowRef,
  onQueryChange,
  onKindChange,
  onReload,
  onSelect,
}: {
  items: Conversation[];
  loading: boolean;
  error: Error | null;
  query: string;
  chatKind: "all" | "group" | "private";
  current: ConversationTarget | null;
  listHeadingRef: RefObject<HTMLHeadingElement | null>;
  selectedRowRef: RefObject<HTMLButtonElement | null>;
  onQueryChange: (value: string) => void;
  onKindChange: (value: "all" | "group" | "private") => void;
  onReload: () => void;
  onSelect: (target: ConversationTarget) => void;
}) {
  const filtered = useMemo(() => {
    const byKind = items.filter((item) => chatKind === "all" || item.kind === chatKind);
    const keyword = query.trim().toLowerCase();
    if (!keyword) return byKind;
    return byKind.filter(
      (item) => item.name.toLowerCase().includes(keyword) || item.peer.includes(keyword),
    );
  }, [items, query, chatKind]);

  return (
    <aside className="chat-list" aria-label="会话列表">
      <div className="chat-list-head">
        <div className="row-between">
          <h2 ref={listHeadingRef} tabIndex={-1}>
            会话
          </h2>
          <Button
            className="btn-ghost btn-icon btn-sm"
            onClick={onReload}
            aria-label="刷新会话列表"
          >
            <RefreshCw size={15} aria-hidden="true" />
          </Button>
        </div>
        <Tabs<"all" | "group" | "private">
          aria-label="会话类型"
          value={chatKind}
          onValueChange={onKindChange}
          options={[
            { value: "all", label: "全部" },
            { value: "group", label: "群聊" },
            { value: "private", label: "私聊" },
          ]}
        />
        <div className="chat-search-wrap">
          <Search size={14} className="chat-search-icon" aria-hidden="true" />
          <input
            className="ui-input chat-search-input"
            type="search"
            value={query}
            onChange={(event) => onQueryChange(event.target.value)}
            placeholder="搜索名称或号码"
            aria-label="搜索已加载的会话"
          />
          {query && (
            <button
              type="button"
              className="chat-search-clear"
              onClick={() => onQueryChange("")}
              aria-label="清空搜索"
            >
              <X size={13} aria-hidden="true" />
            </button>
          )}
        </div>
      </div>

      <div className="chat-list-scroll">
        {loading && items.length === 0 ? (
          <SkeletonRows rows={5} />
        ) : error ? (
          <ErrorState message={describeError(error)} onRetry={onReload} />
        ) : filtered.length === 0 ? (
          <EmptyState
            title={query ? "没有匹配的会话" : "还没有会话"}
            description={query ? "换一个关键词试试。" : "收到消息或同步历史后，会话会出现在这里。"}
          />
        ) : (
          filtered.map((item) => {
            const active = current?.kind === item.kind && current.peer === item.peer;
            return (
              <button
                key={`${item.kind}:${item.peer}`}
                type="button"
                className="list-row"
                aria-current={active}
                ref={active ? selectedRowRef : undefined}
                onClick={() =>
                  onSelect({ kind: item.kind, peer: item.peer, name: item.name || item.peer })
                }
              >
                <Avatar
                  kind={item.kind === "group" ? "group" : "user"}
                  id={item.peer}
                  label={item.name || item.peer}
                />
                <span className="list-row-main">
                  <span className="chat-conversation-line">
                    <span className="list-row-title truncate">{item.name || item.peer}</span>
                    <span className="list-row-meta">{formatTimeOfDay(item.time)}</span>
                  </span>
                  <span className="list-row-sub">
                    {item.direction === "out" ? "我：" : ""}
                    {messageText(item.message) || "[空消息]"}
                  </span>
                </span>
              </button>
            );
          })
        )}
      </div>
    </aside>
  );
}
