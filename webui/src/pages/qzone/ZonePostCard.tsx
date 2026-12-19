import { useState } from "react";
import { MessageCircle, Trash2 } from "lucide-react";
import { zoneThumbnailPath } from "../../api/endpoints";
import type { ZonePost } from "../../api/types";
import { Avatar } from "../../components/Avatar";
import { Button, Textarea } from "../../components/Controls";
import { formatRelative } from "../../utils/format";

function FeedPhoto({ handle }: { handle: string }) {
  const [failed, setFailed] = useState(false);
  if (failed) return <div className="zone-photo-fallback">图片不可用</div>;
  return <img src={zoneThumbnailPath(handle)} alt="" loading="lazy" onError={() => setFailed(true)} />;
}

export function ZonePostCard({
  post,
  accountId,
  accountName,
  offline,
  busy,
  commentOpen,
  commentText,
  onToggleComment,
  onCommentTextChange,
  onSubmitComment,
  onRequestDelete,
}: {
  post: ZonePost;
  accountId: string;
  accountName: string;
  offline: boolean;
  busy: boolean;
  commentOpen: boolean;
  commentText: string;
  onToggleComment: () => void;
  onCommentTextChange: (value: string) => void;
  onSubmitComment: () => void;
  onRequestDelete: () => void;
}) {
  const name = post.name || (post.user_id === accountId ? accountName : "好友");
  const count = post.images.length;
  const layout = count === 1 ? "1" : count === 2 || count === 4 ? String(count) : "3";

  return (
    <li className="zone-post">
      <header className="zone-post-head">
        <Avatar kind="user" id={post.user_id} label={name} />
        <div className="zone-post-head-text">
          <strong>{name}</strong>
          <time>
            {post.time ? formatRelative(post.time) : "时间不明"}
            {post.source ? ` · ${post.source}` : ""}
          </time>
        </div>
      </header>

      {post.content && <p className="zone-post-content">{post.content}</p>}

      {post.images.length > 0 && (
        <div className="zone-photos" data-count={layout}>
          {post.images.map((handle) => (
            <FeedPhoto key={handle} handle={handle} />
          ))}
        </div>
      )}

      <div className="zone-post-actions">
        <Button
          className="btn-ghost btn-sm"
          aria-expanded={commentOpen}
          onClick={onToggleComment}
        >
          <MessageCircle size={14} aria-hidden="true" />
          评论{post.comments.length > 0 ? ` ${post.comments.length}` : ""}
        </Button>
        <Button
          className="btn-ghost btn-sm"
          disabled={offline || busy}
          onClick={onRequestDelete}
        >
          <Trash2 size={14} aria-hidden="true" />
          删除
        </Button>
      </div>

      {(post.comments.length > 0 || commentOpen) && (
        <div className="zone-comments">
          {post.comments.map((comment, index) => {
            const commentName = comment.name || "好友";
            return (
              <div className="zone-comment" key={comment.id || `${post.tid}-${index}`}>
                <Avatar kind="user" id={comment.user_id} label={commentName} size="sm" />
                <p>
                  <strong>{commentName}</strong> {comment.content}
                  {comment.time ? <time>{formatRelative(comment.time)}</time> : null}
                </p>
              </div>
            );
          })}
          {commentOpen && (
            <form
              className="zone-comment-form"
              onSubmit={(event) => {
                event.preventDefault();
                if (!commentText.trim() || offline) return;
                onSubmitComment();
              }}
            >
              <Textarea
                value={commentText}
                maxLength={4000}
                rows={1}
                placeholder="写评论…"
                aria-label="评论内容"
                disabled={offline || busy}
                onChange={(event) => onCommentTextChange(event.target.value)}
              />
              <Button
                type="submit"
                className="btn-primary btn-sm"
                disabled={offline || busy || !commentText.trim()}
              >
                发表
              </Button>
            </form>
          )}
        </div>
      )}
    </li>
  );
}
