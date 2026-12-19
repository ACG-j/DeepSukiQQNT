import { useEffect, useState, type RefObject } from "react";
import { AtSign, ImagePlus, Send, Sticker, X } from "lucide-react";
import { api } from "../../api/endpoints";
import { describeError, isAbort } from "../../api/client";
import type { ConversationTarget } from "../../api/types";
import { Button, FileButton, Input, Textarea } from "../../components/Controls";
import { useToast } from "../../components/Toast";
import { searchFaces } from "../../data/faces";
import {
  buildParts,
  faceToken,
  hasDraftContent,
  insertFaceToken,
  type DraftPart,
  type MentionDraft,
} from "../../utils/draft";
import { atLabel } from "../../utils/format";
import { MAX_IMAGE_BYTES, readImage, validateImageFile, type LocalImage } from "../../utils/images";
import type { MemberState, ReplyDraft } from "./types";

export function ChatComposer({
  current,
  keyRef,
  offline,
  reply,
  composerRef,
  onClearReply,
  onSend,
}: {
  current: ConversationTarget;
  keyRef: RefObject<string>;
  offline: boolean;
  reply: ReplyDraft | null;
  composerRef: RefObject<HTMLTextAreaElement | null>;
  onClearReply: () => void;
  onSend: (payload: { parts: DraftPart[]; reply: ReplyDraft | null; image: LocalImage | null }) => void;
}) {
  const toast = useToast();
  const [text, setText] = useState("");
  const [image, setImage] = useState<LocalImage | null>(null);
  const [mentions, setMentions] = useState<MentionDraft[]>([]);
  const [picker, setPicker] = useState<"face" | "at" | null>(null);
  const [faceQuery, setFaceQuery] = useState("");
  const [memberQuery, setMemberQuery] = useState("");
  const [memberState, setMemberState] = useState<MemberState | null>(null);
  const [cursor, setCursor] = useState(0);
  const [closedSlash, setClosedSlash] = useState("");
  const [suggestionIndex, setSuggestionIndex] = useState(0);
  const [imageSeq, setImageSeq] = useState(0);

  const conversationKey = `${current.kind}:${current.peer}`;

  useEffect(() => {
    setText("");
    setImage(null);
    setMentions([]);
    setPicker(null);
    setFaceQuery("");
    setMemberQuery("");
    setCursor(0);
    setImageSeq((n) => n + 1);
  }, [conversationKey]);

  const slash = faceToken(text, cursor);
  const slashKey = slash ? `${slash.start}:${slash.query}` : "";
  const suggestions = slash && closedSlash !== slashKey ? searchFaces(slash.query).slice(0, 8) : [];
  const activeSuggestion = Math.min(suggestionIndex, Math.max(suggestions.length - 1, 0));

  useEffect(() => {
    setSuggestionIndex(0);
  }, [slashKey]);

  useEffect(() => {
    if (picker !== "at" || current.kind !== "group") return;
    const peer = current.peer;
    const controller = new AbortController();
    setMemberState({ peer, items: [], error: null, loading: true });
    api
      .groupMembers(peer, controller.signal)
      .then((result) =>
        setMemberState((state) =>
          state?.peer === peer ? { peer, items: result.members, error: null, loading: false } : state,
        ),
      )
      .catch((error: unknown) => {
        if (isAbort(error)) return;
        setMemberState({ peer, items: [], error: describeError(error), loading: false });
      });
    return () => controller.abort();
  }, [picker, current.kind, current.peer]);

  const applyFace = (name: string) => {
    const field = composerRef.current;
    const end = field?.selectionStart ?? cursor;
    const replacing = slash && closedSlash !== slashKey;
    const start = replacing && slash ? slash.start : end;
    const replaceEnd = replacing ? end : (field?.selectionEnd ?? end);
    const next = insertFaceToken(text, start, replaceEnd, name);
    setText(next.text);
    setClosedSlash("");
    requestAnimationFrame(() => {
      field?.focus();
      field?.setSelectionRange(next.cursor, next.cursor);
      setCursor(next.cursor);
    });
  };

  const addMention = (qq: string, name: string) => {
    if (mentions.some((item) => item.qq === qq)) return;
    if (mentions.length >= 20) {
      toast({ tone: "warn", title: "一次最多 @ 20 人" });
      return;
    }
    setMentions((items) => [...items, { qq, name }]);
    setPicker(null);
  };

  const pickImage = async (file: File | undefined) => {
    if (!file) return;
    const expectedKey = keyRef.current;
    const currentSeq = imageSeq + 1;
    setImageSeq(currentSeq);
    const problem = validateImageFile(file);
    if (problem) {
      toast({ tone: "danger", title: "无法添加图片", detail: problem });
      return;
    }
    try {
      const selected = await readImage(file);
      if (keyRef.current === expectedKey) setImage(selected);
    } catch (caught) {
      if (keyRef.current === expectedKey) {
        toast({ tone: "danger", title: "读取图片失败", detail: describeError(caught) });
      }
    }
  };

  const submit = () => {
    const parts = buildParts(text, mentions);
    if (!image && !hasDraftContent(parts)) return;
    onSend({ parts, reply, image });
    setText("");
    setImage(null);
    setMentions([]);
    setPicker(null);
    onClearReply();
  };

  const draftReady = Boolean(image) || hasDraftContent(buildParts(text, mentions));
  const panelFaces = searchFaces(faceQuery).slice(0, 80);
  const memberKeyword = memberQuery.trim().toLowerCase();
  const knownMembers = memberState && memberState.peer === current.peer ? memberState.items : [];
  const visibleMembers = knownMembers.filter(
    (member) =>
      !memberKeyword ||
      member.name.toLowerCase().includes(memberKeyword) ||
      member.user_id.includes(memberKeyword),
  );
  const showEveryone = current.kind === "group" && (!memberKeyword || "全体成员".includes(memberKeyword));

  return (
    <form
      className="chat-composer"
      onSubmit={(event) => {
        event.preventDefault();
        submit();
      }}
    >
      {(reply || mentions.length > 0 || image) && (
        <div className="composer-chips">
          {reply && (
            <span className="composer-chip">
              <span className="truncate">
                回复 {reply.name}：{reply.text}
              </span>
              <Button className="btn-ghost btn-icon btn-sm" onClick={onClearReply} aria-label="取消回复">
                <X size={13} aria-hidden="true" />
              </Button>
            </span>
          )}
          {mentions.map((mention) => (
            <span className="composer-chip" key={mention.qq}>
              <span className="truncate">{atLabel(mention.qq, mention.name)}</span>
              <Button
                className="btn-ghost btn-icon btn-sm"
                onClick={() => setMentions((items) => items.filter((item) => item.qq !== mention.qq))}
                aria-label={`移除${atLabel(mention.qq, mention.name)}`}
              >
                <X size={13} aria-hidden="true" />
              </Button>
            </span>
          ))}
          {image && (
            <span className="chat-attachment">
              <img src={image.preview} alt="待发送图片预览" />
              <span className="truncate">{image.name}</span>
              <Button className="btn-ghost btn-icon btn-sm" onClick={() => setImage(null)} aria-label="移除图片">
                <X size={13} aria-hidden="true" />
              </Button>
            </span>
          )}
        </div>
      )}

      {picker === "face" && (
        <div className="picker-panel" id="face-picker">
          <Input
            type="search"
            value={faceQuery}
            onChange={(event) => setFaceQuery(event.target.value)}
            onKeyDown={(event) => {
              if (event.key === "Enter") event.preventDefault();
            }}
            placeholder="搜索表情"
            aria-label="搜索表情"
          />
          {panelFaces.length === 0 ? (
            <span className="faint">没有这个表情</span>
          ) : (
            <div className="face-grid">
              {panelFaces.map((face) => (
                <button
                  type="button"
                  className="face-option"
                  key={face.id}
                  aria-label={face.name}
                  onClick={() => applyFace(face.name)}
                >
                  {face.mark && <span aria-hidden="true">{face.mark}</span>}
                  <span>{face.name}</span>
                </button>
              ))}
            </div>
          )}
        </div>
      )}

      {picker === "at" && current.kind === "group" && (
        <div className="picker-panel" id="mention-picker">
          <Input
            type="search"
            value={memberQuery}
            onChange={(event) => setMemberQuery(event.target.value)}
            onKeyDown={(event) => {
              if (event.key === "Enter") event.preventDefault();
            }}
            placeholder="搜索成员"
            aria-label="搜索成员"
          />
          <div className="mention-list">
            {showEveryone && (
              <button type="button" className="mention-option" onClick={() => addMention("all", "全体成员")}>
                @全体成员
              </button>
            )}
            {memberState?.loading && memberState.peer === current.peer && (
              <span className="faint">正在加载成员</span>
            )}
            {memberState?.error && memberState.peer === current.peer && (
              <span className="faint">{memberState.error}</span>
            )}
            {visibleMembers.map((member) => (
              <button
                type="button"
                className="mention-option"
                key={member.user_id}
                onClick={() => addMention(member.user_id, member.name)}
              >
                <span>{atLabel(member.user_id, member.name)}</span>
                <span className="faint">{member.user_id}</span>
              </button>
            ))}
            {!memberState?.loading && visibleMembers.length === 0 && !showEveryone && (
              <span className="faint">没有匹配的成员</span>
            )}
          </div>
        </div>
      )}

      {suggestions.length > 0 && (
        <div className="slash-suggest" id="slash-suggest" role="listbox" aria-label="表情候选">
          {suggestions.map((face, index) => (
            <button
              type="button"
              role="option"
              aria-selected={index === activeSuggestion}
              className={index === activeSuggestion ? "mention-option is-active" : "mention-option"}
              key={face.id}
              onMouseDown={(event) => event.preventDefault()}
              onClick={() => applyFace(face.name)}
            >
              {face.mark && <span aria-hidden="true">{face.mark}</span>}
              <span>/{face.name}</span>
            </button>
          ))}
        </div>
      )}

      <label className="sr-only" htmlFor="composer">
        消息内容
      </label>
      <Textarea
        id="composer"
        ref={composerRef}
        value={text}
        maxLength={4000}
        rows={2}
        placeholder={offline ? "QQ 未在线，暂时无法发送" : "输入消息，/ 后接表情名，Ctrl + Enter 发送"}
        aria-expanded={suggestions.length > 0}
        aria-controls={suggestions.length > 0 ? "slash-suggest" : undefined}
        onChange={(event) => {
          setText(event.target.value);
          setCursor(event.target.selectionStart);
        }}
        onSelect={(event) => setCursor(event.currentTarget.selectionStart)}
        onKeyDown={(event) => {
          if (suggestions.length > 0 && slash) {
            if (event.key === "ArrowDown" || event.key === "ArrowUp") {
              event.preventDefault();
              setSuggestionIndex((index) => {
                const next = event.key === "ArrowDown" ? index + 1 : index - 1;
                return (next + suggestions.length) % suggestions.length;
              });
              return;
            }
            if (event.key === "Escape") {
              event.preventDefault();
              setClosedSlash(slashKey);
              return;
            }
            if ((event.key === "Enter" && !event.ctrlKey && !event.metaKey) || event.key === "Tab") {
              event.preventDefault();
              const face = suggestions[activeSuggestion];
              if (face) applyFace(face.name);
              return;
            }
          }
          if (event.key === "Enter" && (event.ctrlKey || event.metaKey)) {
            event.preventDefault();
            submit();
          }
        }}
      />

      <div className="chat-composer-bar">
        <div className="chat-composer-tools">
          <FileButton className="btn-secondary btn-sm">
            <ImagePlus size={14} aria-hidden="true" />
            添加图片
            <input
              className="sr-only"
              type="file"
              accept="image/png,image/jpeg,image/gif,image/webp"
              onChange={(event) => {
                const file = event.target.files?.[0];
                event.target.value = "";
                void pickImage(file);
              }}
            />
          </FileButton>
          <Button
            className={picker === "face" ? "btn-secondary btn-sm is-active" : "btn-secondary btn-sm"}
            aria-expanded={picker === "face"}
            aria-controls="face-picker"
            onClick={() => setPicker((value) => (value === "face" ? null : "face"))}
          >
            <Sticker size={14} aria-hidden="true" />
            表情
          </Button>
          {current.kind === "group" && (
            <Button
              className={picker === "at" ? "btn-secondary btn-sm is-active" : "btn-secondary btn-sm"}
              aria-expanded={picker === "at"}
              aria-controls="mention-picker"
              onClick={() => setPicker((value) => (value === "at" ? null : "at"))}
            >
              <AtSign size={14} aria-hidden="true" />
              提及
            </Button>
          )}
        </div>
        <div className="inline-actions">
          <span className="faint hide-mobile">
            {text.length}/4000 · 图片 ≤ {Math.round(MAX_IMAGE_BYTES / 1024 / 1024)} MB
          </span>
          <Button type="submit" className="btn-primary btn-sm" disabled={offline || !draftReady}>
            <Send size={14} aria-hidden="true" />
            发送
          </Button>
        </div>
      </div>
    </form>
  );
}
