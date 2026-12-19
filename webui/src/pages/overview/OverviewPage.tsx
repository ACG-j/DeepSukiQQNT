import { RefreshCw } from "lucide-react";
import { api } from "../../api/endpoints";
import { describeError } from "../../api/client";
import type { ConversationTarget } from "../../api/types";
import { Avatar } from "../../components/Avatar";
import { Button } from "../../components/Controls";
import { EmptyState, ErrorState, SkeletonRows } from "../../components/States";
import { Banner, Panel, Tag } from "../../components/Ui";
import { useResource } from "../../hooks/useResource";
import { useStatus } from "../../app/StatusContext";
import type { PageId } from "../../app/nav";
import { formatClock, formatRelative, messageText, truncate } from "../../utils/format";
import { OverviewHero } from "./OverviewHero";
import { OverviewMetrics } from "./OverviewMetrics";

export function OverviewPage({
  onNavigate,
  onOpenConversation,
}: {
  onNavigate: (page: PageId) => void;
  onOpenConversation: (target: ConversationTarget) => void;
}) {
  const { status: lastStatus, error, loading, updatedAt, reload } = useStatus();
  const status = error ? null : lastStatus;
  const conversations = useResource((signal) => api.conversations(signal), []);
  const logs = useResource((signal) => api.logs(signal), []);

  const recentConversations = conversations.data?.items.slice(0, 6) ?? [];
  const recentEvents = logs.data?.items.slice(0, 8) ?? [];

  return (
    <>
      {error && (
        <Banner
          tone="danger"
          title="无法读取运行状态"
          action={
            <Button className="btn-secondary btn-sm" onClick={reload}>
              <RefreshCw size={14} aria-hidden="true" />
              重试
            </Button>
          }
        >
          {describeError(error)}。下方各项显示为“未知”，不代表服务正常。
        </Banner>
      )}

      {status && status.qq !== "online" && (
        <Banner
          tone="warn"
          title={status.qq === "offline" ? "QQ 会话未在线" : "无法确认 QQ 会话状态"}
          action={
            <Button className="btn-secondary btn-sm" onClick={() => onNavigate("login")}>
              打开 QQ 登录
            </Button>
          }
        >
          {status.qq === "offline"
            ? "消息收发和空间操作在登录前不可用。"
            : "OneBot 不可达，页面不会把未知状态当作正常。"}
        </Banner>
      )}

      <OverviewHero
        status={status}
        loading={loading}
        error={error}
        updatedAt={updatedAt}
        onReload={reload}
        onNavigate={onNavigate}
      />

      <OverviewMetrics status={status} loading={loading} error={error} />

      <div className="overview-grid">
        <Panel
          title="最近会话"
          actions={
            <Button className="btn-link" onClick={() => onNavigate("messages")}>
              查看全部
            </Button>
          }
          bodyClassName="tight"
        >
          {conversations.loading && !conversations.data ? (
            <SkeletonRows rows={4} />
          ) : conversations.error ? (
            <ErrorState message={describeError(conversations.error)} onRetry={conversations.reload} />
          ) : recentConversations.length === 0 ? (
            <EmptyState
              title="还没有会话"
              description="收到消息或同步历史后，会话会出现在这里。"
              action={
                <Button className="btn-secondary btn-sm" onClick={() => onNavigate("contacts")}>
                  从联系人发起会话
                </Button>
              }
            />
          ) : (
            <ul>
              {recentConversations.map((item) => (
                <li key={`${item.kind}:${item.peer}`}>
                  <button
                    type="button"
                    className="list-row"
                    onClick={() =>
                      onOpenConversation({ kind: item.kind, peer: item.peer, name: item.name || item.peer })
                    }
                  >
                    <Avatar
                      kind={item.kind === "group" ? "group" : "user"}
                      id={item.peer}
                      label={item.name || item.peer}
                    />
                    <span className="list-row-main">
                      <span className="list-row-title">
                        <Tag variant={item.kind === "group" ? "group" : "private"}>
                          {item.kind === "group" ? "群聊" : "私聊"}
                        </Tag>
                        <span className="truncate">{item.name || item.peer}</span>
                      </span>
                      <span className="list-row-sub">
                        {item.direction === "out" ? "我：" : ""}
                        {truncate(messageText(item.message) || "[空消息]", 40)}
                      </span>
                    </span>
                    <span className="list-row-meta">{formatRelative(item.time)}</span>
                  </button>
                </li>
              ))}
            </ul>
          )}
        </Panel>

        <div className="stack">
          <Panel
            title="最近事件"
            actions={
              <Button className="btn-link" onClick={() => onNavigate("logs")}>
                全部日志
              </Button>
            }
            bodyClassName="tight"
          >
            {logs.loading && !logs.data ? (
              <SkeletonRows rows={4} size="sm" />
            ) : logs.error ? (
              <ErrorState message={describeError(logs.error)} onRetry={logs.reload} />
            ) : recentEvents.length === 0 ? (
              <EmptyState title="暂无事件" description="只有真实产生并带有来源的事件才会显示在这里。" />
            ) : (
              <ul>
                {recentEvents.map((item, index) => (
                  <li className="event-item" key={`${item.time}-${index}`}>
                    <span className="event-item-time">{formatClock(item.time * 1000)}</span>
                    <span className="event-item-dot" data-level={item.level} aria-hidden="true" />
                    <span className="event-item-body">
                      <strong>{item.message}</strong>
                      <span className="event-item-source">
                        {item.source} · {item.level}
                      </span>
                    </span>
                  </li>
                ))}
              </ul>
            )}
          </Panel>

          <Panel title="运行信息">
            <dl className="kv-list">
              <div className="kv">
                <dt>QQNT 版本</dt>
                <dd>{status?.version?.app_version ?? "未获取"}</dd>
              </div>
              <div className="kv">
                <dt>协议版本</dt>
                <dd>{status?.version?.protocol_version ?? "未获取"}</dd>
              </div>
              <div className="kv">
                <dt>签名管理接口</dt>
                <dd>
                  {status?.qsign_management
                    ? "可用"
                    : status?.qsign_management_error
                      ? "不可用或鉴权失败"
                      : "未配置"}
                </dd>
              </div>
              <div className="kv">
                <dt>事件来源</dt>
                <dd>{logs.data?.qqnt_available ? "WebUI 与 QQNT 管理日志" : "仅 WebUI 事件"}</dd>
              </div>
            </dl>
          </Panel>
        </div>
      </div>
    </>
  );
}
