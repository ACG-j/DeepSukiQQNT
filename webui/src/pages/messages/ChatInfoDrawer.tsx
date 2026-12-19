import { RefreshCw } from "lucide-react";
import type { ConversationTarget } from "../../api/types";
import { Button } from "../../components/Controls";
import { Tag } from "../../components/Ui";

export function ChatInfoDrawer({
  current,
  open,
  loadedCount,
  syncing,
  pageLoading,
  streamDisconnected,
  onSync,
  onReload,
}: {
  current: ConversationTarget;
  open: boolean;
  loadedCount: number;
  syncing: boolean;
  pageLoading: boolean;
  streamDisconnected: boolean;
  onSync: () => void;
  onReload: () => void;
}) {
  return (
    <aside
      id="chat-side-panel"
      className={open ? "chat-side is-open" : "chat-side"}
      aria-label="会话信息"
    >
      <div>
        <h3>会话信息</h3>
        <dl className="kv-list">
          <div className="kv">
            <dt>类型</dt>
            <dd>{current.kind === "group" ? "群聊" : "私聊"}</dd>
          </div>
          <div className="kv">
            <dt>号码</dt>
            <dd>{current.peer}</dd>
          </div>
          <div className="kv">
            <dt>名称</dt>
            <dd>{current.name || "未获取"}</dd>
          </div>
          <div className="kv">
            <dt>已加载</dt>
            <dd>{loadedCount} 条</dd>
          </div>
        </dl>
      </div>
      <div>
        <h3>数据范围</h3>
        <p className="chat-side-note">
          消息来自本服务收到的在线事件和手动同步的历史。断线期间的消息不会自动补齐，页面不会伪造连续的历史记录。
        </p>
      </div>
      <div>
        <h3>历史限制</h3>
        <p className="chat-side-note">
          好友历史按当前时间获取，群历史按序号范围读取，范围由 QQNT 接口决定；不能保证完整，也不能保证双向分页。
        </p>
      </div>
      <div className="stack">
        <Button className="btn-secondary btn-sm" onClick={onSync} disabled={syncing}>
          同步近期消息
        </Button>
        <Button className="btn-secondary btn-sm" onClick={onReload} disabled={pageLoading}>
          <RefreshCw size={14} aria-hidden="true" />
          刷新当前会话
        </Button>
      </div>
      <div className="inline-actions">
        <Tag variant={current.kind === "group" ? "group" : "private"}>
          {current.kind === "group" ? "群聊" : "私聊"}
        </Tag>
        {streamDisconnected && <Tag>事件流未连接</Tag>}
      </div>
    </aside>
  );
}
