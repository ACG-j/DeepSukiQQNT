import { useCallback, useEffect, useRef, useState } from "react";
import { ArrowLeft, Info, RefreshCw } from "lucide-react";
import { api } from "../../api/endpoints";
import type { ConversationTarget, Message } from "../../api/types";
import { Avatar } from "../../components/Avatar";
import { Button } from "../../components/Controls";
import { EmptyState } from "../../components/States";
import { Banner } from "../../components/Ui";
import { useToast } from "../../components/Toast";
import { useMediaQuery } from "../../hooks/useMediaQuery";
import { useResource } from "../../hooks/useResource";
import { useStatus } from "../../app/StatusContext";
import { messageText } from "../../utils/format";
import { ChatComposer } from "./ChatComposer";
import { ChatInfoDrawer } from "./ChatInfoDrawer";
import { ConversationList } from "./ConversationList";
import { MessageThread } from "./MessageThread";
import { type ReplyDraft } from "./types";
import { useChatMessages } from "./useChatMessages";

export function MessagesPage({
  pending,
  onPendingConsumed,
}: {
  pending: ConversationTarget | null;
  onPendingConsumed: () => void;
}) {
  const { status } = useStatus();
  const toast = useToast();
  const conversations = useResource((signal) => api.conversations(signal), []);

  const [current, setCurrent] = useState<ConversationTarget | null>(null);
  const [view, setView] = useState<"list" | "chat">("list");
  const [infoOpen, setInfoOpen] = useState(false);
  const [query, setQuery] = useState("");
  const [chatKind, setChatKind] = useState<"all" | "group" | "private">("all");
  const [reply, setReply] = useState<ReplyDraft | null>(null);
  const [flashId, setFlashId] = useState<number | null>(null);

  const compact = useMediaQuery("(max-width: 760px)");
  const chatHeading = useRef<HTMLElement>(null);
  const listHeading = useRef<HTMLHeadingElement>(null);
  const selectedRow = useRef<HTMLButtonElement>(null);
  const composerRef = useRef<HTMLTextAreaElement>(null);
  const flashTimer = useRef<number | null>(null);
  const previousView = useRef(view);

  const account = status?.account?.user_id ?? null;
  const accountId = account ? String(account) : "";
  const offline = status !== null && status.qq === "offline";
  const unknownStatus = status === null || status.qq === "unknown";

  const chat = useChatMessages({
    current,
    account,
    onReloadConversations: conversations.reload,
  });

  useEffect(() => {
    if (view === previousView.current) return;
    previousView.current = view;
    if (!compact) return;
    const target = view === "chat" ? chatHeading.current : selectedRow.current || listHeading.current;
    target?.focus({ preventScroll: true });
  }, [compact, view]);

  useEffect(() => {
    setReply(null);
  }, [account, chat.key]);

  useEffect(() => () => {
    if (flashTimer.current) window.clearTimeout(flashTimer.current);
  }, []);

  useEffect(() => {
    if (!pending) return;
    setCurrent(pending);
    setView("chat");
    onPendingConsumed();
  }, [pending, onPendingConsumed]);

  const openConversation = useCallback(
    (target: ConversationTarget) => {
      setCurrent(target);
      setView("chat");
      setInfoOpen(false);
      chat.resetStick();
    },
    [chat],
  );

  const startReply = (message: Message) => {
    if (!message.source_id) return;
    const preview =
      messageText(message.message.filter((segment) => segment.type !== "reply")) || "空消息";
    setReply({
      sourceId: message.source_id,
      name: message.name || message.sender,
      text: preview.slice(0, 80),
    });
    composerRef.current?.focus();
  };

  const showQuote = (localId: number) => {
    const node = chat.listRef.current?.querySelector(
      `[data-message-id="${CSS.escape(String(localId))}"]`,
    );
    if (!(node instanceof HTMLElement)) {
      toast({ tone: "info", title: "这条消息不在当前已加载的记录里" });
      return;
    }
    node.scrollIntoView({ block: "center" });
    setFlashId(localId);
    if (flashTimer.current) window.clearTimeout(flashTimer.current);
    flashTimer.current = window.setTimeout(() => {
      setFlashId((currentId) => (currentId === localId ? null : currentId));
    }, 1600);
  };

  return (
    <>
      {offline && (
        <Banner tone="warn" title="QQ 会话未在线">
          现在无法发送消息。登录 QQ 后再试。
        </Banner>
      )}
      {unknownStatus && !offline && (
        <Banner tone="info" title="无法确认 QQ 在线状态">
          仍可尝试发送；若 QQ 未在线，服务会拒绝并提示。
        </Banner>
      )}

      <div className="chat" data-view={view}>
        <ConversationList
          items={conversations.data?.items ?? []}
          loading={conversations.loading}
          error={conversations.error}
          query={query}
          chatKind={chatKind}
          current={current}
          listHeadingRef={listHeading}
          selectedRowRef={selectedRow}
          onQueryChange={setQuery}
          onKindChange={setChatKind}
          onReload={conversations.reload}
          onSelect={openConversation}
        />

        <section className="chat-stream" aria-label="消息">
          {current ? (
            <>
              <header className="chat-head">
                <Button
                  className="btn-ghost btn-icon chat-back"
                  onClick={() => setView("list")}
                  aria-label="返回会话列表"
                >
                  <ArrowLeft size={18} aria-hidden="true" />
                </Button>
                <Avatar
                  kind={current.kind === "group" ? "group" : "user"}
                  id={current.peer}
                  label={current.name}
                />
                <div className="chat-head-text">
                  <strong ref={chatHeading} tabIndex={-1}>
                    {current.name || current.peer}
                  </strong>
                  <span>
                    {current.kind === "group" ? "群聊" : "私聊"} · {current.peer}
                  </span>
                </div>
                <div className="inline-actions">
                  <Button
                    className="btn-ghost btn-icon btn-sm"
                    disabled={chat.syncing}
                    onClick={() => void chat.syncHistory()}
                    aria-label="同步近期消息"
                    title="同步近期消息"
                  >
                    {chat.syncing ? (
                      <span className="spinner" aria-hidden="true" />
                    ) : (
                      <RefreshCw size={16} aria-hidden="true" />
                    )}
                  </Button>
                  <Button
                    className={infoOpen ? "btn-secondary btn-icon btn-sm is-active" : "btn-ghost btn-icon btn-sm"}
                    onClick={() => setInfoOpen((open) => !open)}
                    aria-label="会话信息"
                    title="会话信息"
                    aria-expanded={infoOpen}
                    aria-controls="chat-side-panel"
                  >
                    <Info size={16} aria-hidden="true" />
                  </Button>
                </div>
              </header>

              <div className="chat-stage">
                <MessageThread
                  current={current}
                  accountId={accountId}
                  messages={chat.messages}
                  visiblePending={chat.visiblePending}
                  hasMoreOlder={chat.hasMoreOlder}
                  loadingOlder={chat.loadingOlder}
                  pageLoading={chat.pageLoading}
                  hasPage={chat.activePage !== null}
                  activeError={chat.activeError}
                  flashId={flashId}
                  listRef={chat.listRef}
                  onScroll={chat.markScrollPosition}
                  onLoadOlder={() => void chat.loadOlder()}
                  onReloadPage={chat.reloadPage}
                  onStartReply={startReply}
                  onShowQuote={showQuote}
                  onRetryPending={(item) =>
                    void chat.send(
                      item.target,
                      { parts: item.parts, reply: item.reply, image: item.image },
                      item.id,
                    )
                  }
                  onRemovePending={chat.removePending}
                />

                <ChatComposer
                  current={current}
                  keyRef={chat.keyRef}
                  offline={offline}
                  reply={reply}
                  composerRef={composerRef}
                  onClearReply={() => setReply(null)}
                  onSend={(payload) => void chat.send(current, payload)}
                />

                <ChatInfoDrawer
                  current={current}
                  open={infoOpen}
                  loadedCount={chat.messages.length}
                  syncing={chat.syncing}
                  pageLoading={chat.pageLoading}
                  streamDisconnected={status?.event_stream === false}
                  onSync={() => void chat.syncHistory()}
                  onReload={chat.reloadPage}
                />
              </div>
            </>
          ) : (
            <EmptyState
              title="选择一个会话"
              description="从左侧选择好友或群聊，查看消息并回复。"
            />
          )}
        </section>
      </div>
    </>
  );
}
