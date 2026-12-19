import { ImagePlus, X } from "lucide-react";
import { Avatar } from "../../components/Avatar";
import { Button, FileButton, Tabs, Textarea } from "../../components/Controls";
import { Panel } from "../../components/Ui";
import { formatBytes } from "../../utils/format";
import { MAX_ZONE_IMAGES, type LocalImage } from "../../utils/images";

export const VISIBILITY_OPTIONS: { value: string; label: string }[] = [
  { value: "public", label: "公开" },
  { value: "friends", label: "好友" },
  { value: "private", label: "私密" },
];

export const visibilityLabel = (value: string) =>
  VISIBILITY_OPTIONS.find((option) => option.value === value)?.label ?? value;

export function ZoneComposer({
  accountId,
  accountName,
  text,
  images,
  visibility,
  offline,
  busy,
  onTextChange,
  onVisibilityChange,
  onAddImages,
  onRemoveImage,
  onSubmit,
}: {
  accountId: string;
  accountName: string;
  text: string;
  images: LocalImage[];
  visibility: string;
  offline: boolean;
  busy: boolean;
  onTextChange: (value: string) => void;
  onVisibilityChange: (value: string) => void;
  onAddImages: (files: FileList | null) => void;
  onRemoveImage: (index: number) => void;
  onSubmit: () => void;
}) {
  const totalBytes = images.reduce((sum, item) => sum + item.size, 0);

  return (
    <Panel title="发表说说">
      <div className="stack">
        <div className="zone-post-head">
          <Avatar kind="user" id={accountId} label={accountName} size="lg" />
          <Textarea
            value={text}
            maxLength={4000}
            rows={3}
            placeholder="分享新鲜事…"
            aria-label="说说内容"
            disabled={offline || busy}
            onChange={(event) => onTextChange(event.target.value)}
          />
        </div>

        {images.length > 0 && (
          <div className="zone-thumbs">
            {images.map((item, index) => (
              <div className="zone-thumb" key={`${item.name}-${index}`}>
                <img src={item.preview} alt={item.name} />
                <button
                  type="button"
                  className="zone-thumb-remove"
                  onClick={() => onRemoveImage(index)}
                  aria-label={`移除图片 ${item.name}`}
                >
                  <X size={12} aria-hidden="true" />
                </button>
              </div>
            ))}
          </div>
        )}

        <div className="inline-actions">
          <FileButton className="btn-secondary btn-sm">
            <ImagePlus size={15} aria-hidden="true" />
            图片
            <input
              className="sr-only"
              type="file"
              multiple
              accept="image/png,image/jpeg,image/gif,image/webp"
              disabled={offline || images.length >= MAX_ZONE_IMAGES}
              onChange={(event) => {
                onAddImages(event.target.files);
                event.target.value = "";
              }}
            />
          </FileButton>
          <Tabs
            aria-label="可见范围"
            value={visibility}
            options={VISIBILITY_OPTIONS}
            disabled={offline || busy}
            onValueChange={onVisibilityChange}
          />
          <span className="faint mr-auto">
            {text.length > 0 ? `${text.length}/4000` : images.length > 0 ? formatBytes(totalBytes) : ""}
          </span>
          <Button
            className="btn-primary btn-sm"
            disabled={offline || busy || (!text.trim() && images.length === 0)}
            onClick={onSubmit}
          >
            {busy && <span className="spinner" aria-hidden="true" />}
            发表
          </Button>
        </div>
      </div>
    </Panel>
  );
}
