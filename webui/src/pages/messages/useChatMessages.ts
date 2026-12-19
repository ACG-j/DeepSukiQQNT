import { useCallback, useEffect, useMemo, useRef, useState } from "react";
import { api } from "../../api/endpoints";
import { ApiError, describeError, isAbort, toApiError } from "../../api/client";
import type { ConversationTarget, Cursor, Message } from "../../api/types";
import { useToast } from "../../components/Toast";
import { useVisibleInterval } from "../../hooks/useVisibleInterval";
import type { DraftPart } from "../../utils/draft";
import type { LocalImage } from "../../utils/images";
import { classifySendError } from "../../utils/send";
import { keyOf, mergeMessages, type PendingSend, type ReplyDraft } from "./types";

const POLL_MS = 10_000;

type PageState = { key: string; items: Message[]; next: Cursor | null };
type OlderState = { key: string; items: Message[]; more: boolean };

export function useChatMessages({
  current,
  account,
  onReloadConversations,
}: {
  current: ConversationTarget | null;
  account: string | number | null;
  onReloadConversations: () => void;
}) {
  const toast = useToast();
  const [page, setPage] = useState<PageState | null>(null);
  const [pageError, setPageError] = useState<{ key: string; error: ApiError } | null>(null);
  const [pageLoading, setPageLoading] = useState(false);
  const [pageToken, setPageToken] = useState(0);
  const [older, setOlder] = useState<OlderState | null>(null);
  const [loadingOlder, setLoadingOlder] = useState(false);
  const [pendingSends, setPendingSends] = useState<PendingSend[]>([]);
  const [syncing, setSyncing] = useState(false);

  const listRef = useRef<HTMLDivElement>(null);
  const stickToBottom = useRef(true);
  const restoreScroll = useRef<number | null>(null);
  const olderRequest = useRef<AbortController | null>(null);

  const key = current ? keyOf(current) : "";
  const keyRef = useRef(key);
  keyRef.current = key;

  const reloadPage = useCallback(() => setPageToken((value) => value + 1), []);

  useEffect(() => {
    restoreScroll.current = null;
    stickToBottom.current = true;
    setLoadingOlder(false);
    setOlder(null);
    return () => {
      olderRequest.current?.abort();
      olderRequest.current = null;
    };
  }, [account, key]);

  useEffect(() => {
    if (!current) return;
    const controller = new AbortController();
    let active = true;
    setPageLoading(true);
    api
      .messages(current.kind, current.peer, null, controller.signal)
      .then((result) => {
        if (!active) return;
        setPage({ key, items: result.items, next: result.next_cursor });
        setPageError(null);
        setPageLoading(false);
      })
      .catch((error: unknown) => {
        if (!active || isAbort(error)) return;
        setPageError({ key, error: toApiError(error) });
        setPageLoading(false);
      });
    return () => {
      active = false;
      controller.abort();
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [account, key, pageToken]);

  useVisibleInterval(() => {
    onReloadConversations();
    if (keyRef.current) reloadPage();
  }, POLL_MS);

  const activePage = page && page.key === key ? page : null;
  const activeError = pageError && pageError.key === key ? pageError.error : null;
  const activeOlder = older && older.key === key ? older : null;

  const messages = useMemo(
    () => mergeMessages(activeOlder?.items ?? [], activePage?.items ?? []),
    [activeOlder, activePage],
  );
  const hasMoreOlder = activeOlder ? activeOlder.more : activePage !== null && activePage.next !== null;
  const visiblePending = useMemo(
    () => pendingSends.filter((item) => item.key === key),
    [pendingSends, key],
  );

  useEffect(() => {
    const element = listRef.current;
    if (!element) return;
    if (restoreScroll.current !== null) {
      element.scrollTop += element.scrollHeight - restoreScroll.current;
      restoreScroll.current = null;
      return;
    }
    if (stickToBottom.current) element.scrollTop = element.scrollHeight;
  }, [messages, visiblePending.length, key]);

  const loadOlder = useCallback(async () => {
    if (!current || olderRequest.current || messages.length === 0) return;
    const oldest = messages[0];
    const previousHeight = listRef.current?.scrollHeight ?? 0;
    const controller = new AbortController();
    olderRequest.current = controller;
    setLoadingOlder(true);
    const active = () => olderRequest.current === controller && keyRef.current === key;
    try {
      const result = await api.messages(
        current.kind,
        current.peer,
        { time: oldest.time, id: oldest.id },
        controller.signal,
      );
      if (!active()) return;
      restoreScroll.current = previousHeight;
      setOlder({
        key,
        items: mergeMessages(activeOlder?.items ?? [], result.items),
        more: result.next_cursor !== null,
      });
    } catch (caught) {
      if (active() && !isAbort(caught)) {
        toast({ tone: "danger", title: "加载更早消息失败", detail: describeError(caught) });
      }
    } finally {
      if (active()) {
        olderRequest.current = null;
        setLoadingOlder(false);
      }
    }
  }, [activeOlder?.items, current, key, messages, toast]);

  const syncHistory = useCallback(async () => {
    if (!current || syncing) return;
    setSyncing(true);
    try {
      const result = await api.syncHistory(current.kind, current.peer);
      toast({
        tone: "ok",
        title: `已同步 ${result.added} 条近期消息`,
        detail: "可获取的历史范围取决于 QQNT 接口，断线期间的消息不会自动补齐。",
      });
      reloadPage();
      onReloadConversations();
    } catch (caught) {
      toast({ tone: "danger", title: "同步历史失败", detail: describeError(caught) });
    } finally {
      setSyncing(false);
    }
  }, [current, onReloadConversations, reloadPage, syncing, toast]);

  const send = useCallback(
    async (
      target: ConversationTarget,
      payload: { parts: DraftPart[]; reply: ReplyDraft | null; image: LocalImage | null },
      existingId?: number,
    ) => {
      const targetKey = keyOf(target);
      const id = existingId ?? Date.now();
      setPendingSends((items) => [
        ...items.filter((item) => item.id !== id),
        {
          id,
          key: targetKey,
          target,
          parts: payload.parts,
          reply: payload.reply,
          image: payload.image,
          state: "sending",
        },
      ]);
      try {
        const result = await api.sendMessage(target.kind, target.peer, {
          reply_to: payload.reply?.sourceId,
          parts: payload.parts,
          image: payload.image?.base64,
        });
        setPendingSends((items) => items.filter((item) => item.id !== id));
        if (targetKey === keyRef.current) reloadPage();
        onReloadConversations();
        toast(
          result.saved === false
            ? { tone: "warn", title: "消息已发送，但本地记录保存失败" }
            : { tone: "ok", title: "消息已发送" },
        );
      } catch (caught) {
        const outcome = classifySendError(caught);
        const message = describeError(caught);
        setPendingSends((items) =>
          items.map((item) => (item.id === id ? { ...item, state: outcome, error: message } : item)),
        );
        toast({
          tone: outcome === "failed" ? "danger" : "warn",
          title: outcome === "failed" ? "发送失败" : "发送结果未知",
          detail:
            outcome === "failed"
              ? message
              : `${message}。消息可能已经送达，页面不会自动重发；确认后可手动再次发送。`,
        });
      }
    },
    [onReloadConversations, reloadPage, toast],
  );

  const removePending = useCallback((id: number) => {
    setPendingSends((items) => items.filter((entry) => entry.id !== id));
  }, []);

  const markScrollPosition = useCallback((element: HTMLDivElement) => {
    stickToBottom.current = element.scrollHeight - element.scrollTop - element.clientHeight < 96;
  }, []);

  const resetStick = useCallback(() => {
    stickToBottom.current = true;
  }, []);

  return {
    key,
    keyRef,
    listRef,
    messages,
    hasMoreOlder,
    loadingOlder,
    activePage,
    activeError,
    pageLoading,
    visiblePending,
    syncing,
    reloadPage,
    loadOlder,
    syncHistory,
    send,
    removePending,
    markScrollPosition,
    resetStick,
  };
}
