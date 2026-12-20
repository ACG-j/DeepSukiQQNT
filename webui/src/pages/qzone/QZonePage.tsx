import { useState } from "react";
import { RefreshCw } from "lucide-react";
import { describeError } from "../../api/client";
import type { ZonePost } from "../../api/types";
import { Button } from "../../components/Controls";
import { ConfirmDialog } from "../../components/Modal";
import { EmptyState, ErrorState, SkeletonRows } from "../../components/States";
import { Banner, Panel } from "../../components/Ui";
import { useStatus } from "../../app/StatusContext";
import { formatBytes, truncate } from "../../utils/format";
import { useZoneFeed } from "./useZoneFeed";
import { ZoneComposer, visibilityLabel } from "./ZoneComposer";
import { ZonePostCard } from "./ZonePostCard";

export function QZonePage() {
  const { status } = useStatus();
  const feed = useZoneFeed();
  const offline = status?.qq === "offline";
  const accountId = status?.account?.user_id ? String(status.account.user_id) : "";
  const accountName = status?.account?.nickname || "我";

  const [publishConfirm, setPublishConfirm] = useState(false);
  const [openComment, setOpenComment] = useState<string | null>(null);
  const [commentText, setCommentText] = useState("");
  const [commentTarget, setCommentTarget] = useState<ZonePost | null>(null);
  const [deleteTarget, setDeleteTarget] = useState<ZonePost | null>(null);

  const totalImageBytes = feed.images.reduce((sum, item) => sum + item.size, 0);

  const confirmPublish = async () => {
    await feed.publish();
    setPublishConfirm(false);
  };

  const confirmComment = async () => {
    if (!commentTarget) return;
    if (await feed.sendComment(commentTarget, commentText)) {
      setCommentText("");
      setOpenComment(null);
      setCommentTarget(null);
    }
  };

  const confirmDelete = async () => {
    if (!deleteTarget) return;
    if (await feed.removePost(deleteTarget)) {
      setDeleteTarget(null);
    }
  };

  return (
    <>
      {offline && (
        <Banner tone="danger" title="QQ 会话未在线">
          空间操作需要在线会话，当前已禁用写入按钮。
        </Banner>
      )}

      <div className="zone-layout">
        <ZoneComposer
          accountId={accountId}
          accountName={accountName}
          text={feed.text}
          images={feed.images}
          visibility={feed.visibility}
          offline={offline}
          busy={feed.publishBusy}
          onTextChange={feed.setText}
          onVisibilityChange={feed.setVisibility}
          onAddImages={(files) => void feed.addImages(files)}
          onRemoveImage={feed.removeImage}
          onSubmit={() => setPublishConfirm(true)}
        />

        <Panel
          title="动态"
          actions={
            <Button
              className="btn-ghost btn-sm"
              onClick={() => void feed.loadFeed(0, true)}
              disabled={feed.feedLoading}
            >
              <RefreshCw size={14} aria-hidden="true" />
              刷新
            </Button>
          }
        >
          {feed.feedLoading && feed.items.length === 0 ? (
            <SkeletonRows rows={4} />
          ) : feed.feedError && feed.items.length === 0 ? (
            <ErrorState message={describeError(feed.feedError)} onRetry={() => void feed.loadFeed(0, true)} />
          ) : feed.items.length === 0 ? (
            <EmptyState title="还没有说说" description="发表后会出现在这里。" />
          ) : (
            <div className="stack">
              <ul className="zone-feed-list">
                {feed.items.map((post) => (
                  <ZonePostCard
                    key={post.tid}
                    post={post}
                    accountId={accountId}
                    accountName={accountName}
                    offline={offline}
                    busy={feed.postBusy}
                    commentOpen={openComment === post.tid}
                    commentText={commentText}
                    onToggleComment={() => {
                      setOpenComment((current) => (current === post.tid ? null : post.tid));
                      setCommentText("");
                    }}
                    onCommentTextChange={setCommentText}
                    onSubmitComment={() => setCommentTarget(post)}
                    onRequestDelete={() => setDeleteTarget(post)}
                  />
                ))}
              </ul>
              {feed.hasMore && (
                <Button
                  className="btn-secondary self-center"
                  disabled={feed.loadingMore}
                  onClick={() => void feed.loadFeed(feed.nextPos, false)}
                >
                  {feed.loadingMore && <span className="spinner" aria-hidden="true" />}
                  更多说说
                </Button>
              )}
            </div>
          )}
        </Panel>
      </div>

      <ConfirmDialog
        open={publishConfirm}
        title="发表说说"
        description="发表后会出现在动态里。"
        confirmLabel="发表"
        busy={feed.publishBusy}
        onConfirm={() => void confirmPublish()}
        onClose={() => setPublishConfirm(false)}
      >
        <dl className="kv-list">
          <div className="kv">
            <dt>可见范围</dt>
            <dd>{visibilityLabel(feed.visibility)}</dd>
          </div>
          <div className="kv">
            <dt>图片</dt>
            <dd>
              {feed.images.length} 张{feed.images.length > 0 ? `（${formatBytes(totalImageBytes)}）` : ""}
            </dd>
          </div>
        </dl>
        <p className="muted">{feed.text.trim() ? truncate(feed.text, 200) : "（无文字，仅图片）"}</p>
      </ConfirmDialog>

      <ConfirmDialog
        open={commentTarget !== null}
        title="发表评论"
        confirmLabel="发表"
        busy={feed.postBusy}
        onConfirm={() => void confirmComment()}
        onClose={() => setCommentTarget(null)}
      >
        <p className="muted">{truncate(commentTarget?.content || "这条说说", 80)}</p>
        <p>{truncate(commentText, 200)}</p>
      </ConfirmDialog>

      <ConfirmDialog
        open={deleteTarget !== null}
        title="删除说说"
        description="删除后无法在这里恢复。"
        confirmLabel="删除"
        tone="danger"
        busy={feed.postBusy}
        onConfirm={() => void confirmDelete()}
        onClose={() => setDeleteTarget(null)}
      >
        <p className="muted">{truncate(deleteTarget?.content || "这条说说", 200)}</p>
      </ConfirmDialog>
    </>
  );
}
