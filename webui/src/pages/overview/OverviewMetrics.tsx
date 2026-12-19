import { useMemo } from "react";
import type { LucideIcon } from "lucide-react";
import { Activity, KeyRound, Radio, Server } from "lucide-react";
import { describeError } from "../../api/client";
import type { Status } from "../../api/types";
import type { Tone } from "../../components/Ui";

type MetricTile = {
  id: string;
  label: string;
  icon: LucideIcon;
  tone: Tone;
  value: string;
  detail: string;
};

export function OverviewMetrics({
  status,
  loading,
  error,
}: {
  status: Status | null;
  loading: boolean;
  error: Error | null;
}) {
  const tiles = useMemo<MetricTile[]>(() => {
    const account = status?.account;
    const accountText = account?.nickname
      ? `${account.nickname}${account.user_id ? ` · QQ ${account.user_id}` : ""}`
      : account?.user_id
        ? `QQ ${account.user_id}`
        : "";

    const qq: MetricTile =
      status === null
        ? {
            id: "qq",
            label: "QQ 会话",
            icon: Activity,
            tone: "unknown",
            value: loading ? "读取中" : "未知",
            detail: error ? describeError(error) : "正在读取会话状态",
          }
        : status.qq === "online"
          ? {
              id: "qq",
              label: "QQ 会话",
              icon: Activity,
              tone: "ok",
              value: "在线",
              detail: accountText || "账号已登录",
            }
          : status.qq === "offline"
            ? {
                id: "qq",
                label: "QQ 会话",
                icon: Activity,
                tone: "warn",
                value: "未在线",
                detail: "OneBot 可达，但 QQ 会话未登录",
              }
            : {
                id: "qq",
                label: "QQ 会话",
                icon: Activity,
                tone: "unknown",
                value: "未知",
                detail: "OneBot 不可达，无法判断会话",
              };

    const onebot: MetricTile =
      status === null
        ? {
            id: "onebot",
            label: "OneBot 端点",
            icon: Server,
            tone: "unknown",
            value: loading ? "读取中" : "未知",
            detail: error ? describeError(error) : "正在探测端点",
          }
        : status.onebot === "available"
          ? {
              id: "onebot",
              label: "OneBot 端点",
              icon: Server,
              tone: "ok",
              value: "可连接",
              detail: "WebUI 可调用 OneBot 动作",
            }
          : {
              id: "onebot",
              label: "OneBot 端点",
              icon: Server,
              tone: "danger",
              value: "不可达",
              detail: "端点未监听、地址错误或令牌不匹配",
            };

    const stream: MetricTile =
      status === null
        ? {
            id: "stream",
            label: "事件流",
            icon: Radio,
            tone: "unknown",
            value: loading ? "读取中" : "未知",
            detail: error ? describeError(error) : "正在读取订阅状态",
          }
        : status.event_stream
          ? {
              id: "stream",
              label: "事件流",
              icon: Radio,
              tone: "ok",
              value: "已连接",
              detail: "正在接收 OneBot 事件",
            }
          : {
              id: "stream",
              label: "事件流",
              icon: Radio,
              tone: "warn",
              value: "未连接",
              detail: "断线期间的消息不会自动补齐",
            };

    const management = status?.qsign_management;
    const qsign: MetricTile =
      status === null
        ? {
            id: "qsign",
            label: "签名服务",
            icon: KeyRound,
            tone: "unknown",
            value: loading ? "读取中" : "未知",
            detail: error ? describeError(error) : "正在检查健康状态",
          }
        : status.qsign === "healthy"
          ? {
              id: "qsign",
              label: "签名服务",
              icon: KeyRound,
              tone: management && !management.runtime_ready ? "warn" : "ok",
              value: management && !management.runtime_ready ? "未就绪" : "健康",
              detail: management
                ? `worker ${management.worker_count} 个 · 运行时${management.runtime_ready ? "已就绪" : "未就绪"}`
                : "健康检查通过 · 未配置管理令牌",
            }
          : status.qsign === "unhealthy"
            ? {
                id: "qsign",
                label: "签名服务",
                icon: KeyRound,
                tone: "warn",
                value: "响应异常",
                detail: "健康检查返回了非 200 状态",
              }
            : {
                id: "qsign",
                label: "签名服务",
                icon: KeyRound,
                tone: "unknown",
                value: "不可达",
                detail: "无法连接签名服务",
              };

    return [qq, onebot, stream, qsign];
  }, [status, loading, error]);

  return (
    <section className="metrics-grid" aria-label="核心服务状态">
      {tiles.map((tile) => {
        const Icon = tile.icon;
        return (
          <article className="metric-card" key={tile.id}>
            <div className="metric-icon" data-tone={tile.tone} aria-hidden="true">
              <Icon size={20} />
            </div>
            <div className="metric-body">
              <span className="metric-label">{tile.label}</span>
              <span className="metric-value">
                <span>{tile.value}</span>
                <span className="metric-dot" data-tone={tile.tone} aria-hidden="true" />
              </span>
              <span className="metric-detail" title={tile.detail}>
                {tile.detail}
              </span>
            </div>
          </article>
        );
      })}
    </section>
  );
}
