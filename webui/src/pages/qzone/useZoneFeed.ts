import { useCallback, useEffect, useRef, useState } from "react";
import { api } from "../../api/endpoints";
import { describeError, isAbort, toApiError, type ApiError } from "../../api/client";
import type { ZoneFeed, ZonePost } from "../../api/types";
import { useToast } from "../../components/Toast";
import { MAX_IMAGE_BYTES, MAX_ZONE_IMAGES, readImage, validateImageFile, type LocalImage } from "../../utils/images";

export function useZoneFeed() {
  const toast = useToast();
  const [text, setText] = useState("");
  const [images, setImages] = useState<LocalImage[]>([]);
  const [visibility, setVisibility] = useState("public");
  const [publishBusy, setPublishBusy] = useState(false);

  const [items, setItems] = useState<ZonePost[]>([]);
  const [nextPos, setNextPos] = useState(0);
  const [hasMore, setHasMore] = useState(false);
  const [feedError, setFeedError] = useState<ApiError | null>(null);
  const [feedLoading, setFeedLoading] = useState(true);
  const [loadingMore, setLoadingMore] = useState(false);
  const feedToken = useRef(0);
  const feedAbort = useRef<AbortController | null>(null);
  const [postBusy, setPostBusy] = useState(false);

  const loadFeed = useCallback(
    async (pos: number, replace: boolean) => {
      const token = feedToken.current + 1;
      feedToken.current = token;
      feedAbort.current?.abort();
      const controller = new AbortController();
      feedAbort.current = controller;
      if (replace) setFeedLoading(true);
      else setLoadingMore(true);
      try {
        const page: ZoneFeed = await api.feeds(pos, controller.signal);
        if (feedToken.current !== token) return;
        setItems((current) => {
          const merged = replace ? page.items : [...current, ...page.items];
          const seen = new Set<string>();
          return merged.filter((item) => {
            if (seen.has(item.tid)) return false;
            seen.add(item.tid);
            return true;
          });
        });
        setNextPos(page.next_pos);
        setHasMore(page.has_more);
        setFeedError(null);
      } catch (caught) {
        if (feedToken.current !== token || isAbort(caught)) return;
        if (replace) setFeedError(toApiError(caught));
        else toast({ tone: "danger", title: "没有加载到更多说说", detail: describeError(caught) });
      } finally {
        if (feedToken.current === token) {
          setFeedLoading(false);
          setLoadingMore(false);
        }
      }
    },
    [toast],
  );

  useEffect(() => {
    void loadFeed(0, true);
    return () => feedAbort.current?.abort();
  }, [loadFeed]);

  const addImages = async (files: FileList | null) => {
    if (!files || files.length === 0) return;
    const next = [...images];
    for (const file of Array.from(files)) {
      if (next.length >= MAX_ZONE_IMAGES) {
        toast({ tone: "warn", title: `最多选择 ${MAX_ZONE_IMAGES} 张图片` });
        break;
      }
      const problem = validateImageFile(file);
      if (problem) {
        toast({ tone: "danger", title: `无法添加 ${file.name}`, detail: problem });
        continue;
      }
      if (next.reduce((sum, item) => sum + item.size, 0) + file.size > MAX_IMAGE_BYTES) {
        toast({ tone: "danger", title: "图片总大小超过 4 MB", detail: "请减少图片或压缩后重试。" });
        break;
      }
      try {
        next.push(await readImage(file));
      } catch (caught) {
        toast({ tone: "danger", title: `读取 ${file.name} 失败`, detail: describeError(caught) });
      }
    }
    setImages(next);
  };

  const publish = async (): Promise<boolean> => {
    setPublishBusy(true);
    try {
      await api.publish({ text, images: images.map((item) => item.base64), visibility });
      setText("");
      setImages([]);
      toast({ tone: "ok", title: "说说已发表" });
      void loadFeed(0, true);
      return true;
    } catch (caught) {
      toast({ tone: "danger", title: "发表失败", detail: describeError(caught) });
      return false;
    } finally {
      setPublishBusy(false);
    }
  };

  const sendComment = async (target: ZonePost, content: string): Promise<boolean> => {
    setPostBusy(true);
    try {
      await api.zoneAction("comment", {
        tid: target.tid,
        content,
        ...(target.user_id ? { user_id: Number(target.user_id) } : {}),
      });
      toast({ tone: "ok", title: "评论已发表" });
      void loadFeed(0, true);
      return true;
    } catch (caught) {
      toast({ tone: "danger", title: "评论失败", detail: describeError(caught) });
      return false;
    } finally {
      setPostBusy(false);
    }
  };

  const removePost = async (target: ZonePost): Promise<boolean> => {
    setPostBusy(true);
    try {
      await api.zoneAction("delete_post", { tid: target.tid });
      setItems((current) => current.filter((item) => item.tid !== target.tid));
      toast({ tone: "ok", title: "说说已删除" });
      return true;
    } catch (caught) {
      toast({ tone: "danger", title: "删除失败", detail: describeError(caught) });
      return false;
    } finally {
      setPostBusy(false);
    }
  };

  return {
    text,
    images,
    visibility,
    publishBusy,
    items,
    nextPos,
    hasMore,
    feedError,
    feedLoading,
    loadingMore,
    postBusy,
    setText,
    setVisibility,
    removeImage: (index: number) => setImages((current) => current.filter((_, position) => position !== index)),
    addImages,
    loadFeed,
    publish,
    sendComment,
    removePost,
  };
}
