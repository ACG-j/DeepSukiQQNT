import { X } from "lucide-react";
import { Button } from "../../components/Controls";
import type { MentionDraft } from "../../utils/draft";
import { atLabel } from "../../utils/format";
import type { LocalImage } from "../../utils/images";
import type { ReplyDraft } from "./types";

export function ComposerChips({
  reply,
  mentions,
  image,
  onClearReply,
  onRemoveMention,
  onClearImage,
}: {
  reply: ReplyDraft | null;
  mentions: MentionDraft[];
  image: LocalImage | null;
  onClearReply: () => void;
  onRemoveMention: (qq: string) => void;
  onClearImage: () => void;
}) {
  if (!reply && mentions.length === 0 && !image) return null;

  return (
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
            onClick={() => onRemoveMention(mention.qq)}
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
          <Button className="btn-ghost btn-icon btn-sm" onClick={onClearImage} aria-label="移除图片">
            <X size={13} aria-hidden="true" />
          </Button>
        </span>
      )}
    </div>
  );
}
