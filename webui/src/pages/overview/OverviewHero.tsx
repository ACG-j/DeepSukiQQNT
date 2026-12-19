import { KeyRound, MessageSquare, RefreshCw } from "lucide-react";
import mascotAvatar from "../../assets/mascot-avatar.webp";
import sakuraMascot from "../../assets/sakura-mascot.webp";
import type { Status } from "../../api/types";
import { Button } from "../../components/Controls";
import { Pill } from "../../components/Ui";
import type { PageId } from "../../app/nav";
import { formatClock } from "../../utils/format";

export function OverviewHero({
  status,
  loading,
  error,
  updatedAt,
  onReload,
  onNavigate,
}: {
  status: Status | null;
  loading: boolean;
  error: Error | null;
  updatedAt: number | null;
  onReload: () => void;
  onNavigate: (page: PageId) => void;
}) {
  const online = status?.qq === "online";
  const botAccount = online ? status.account : null;
  const botId = botAccount?.user_id ? String(botAccount.user_id) : "";
  const title = botAccount?.nickname?.trim() || "DeepSuki QQNT";
  const observed = updatedAt ? formatClock(updatedAt) : "尚未获取";

  const subText = online
    ? `${botId ? `QQ ${botId} · ` : ""}最近检查 ${observed}`
    : status?.qq === "offline"
      ? "QQ 会话未登录 · 扫码后即可收发消息"
      : loading && !error
        ? "正在读取运行状态…"
        : `状态未确认 · 最近检查 ${observed}`;

  return (
    <section className="overview-hero" aria-label="控制台欢迎区">
      <div className="overview-hero-decor" aria-hidden="true">
        <div className="overview-hero-orbit" />
        <div className="overview-hero-petals" />
      </div>

      <div className="overview-hero-body">
        <div className="hero-avatar-wrap">
          <img
            className="hero-avatar"
            src={botId ? `/api/avatars/user/${botId}` : mascotAvatar}
            alt={title}
            onError={(event) => {
              event.currentTarget.src = mascotAvatar;
            }}
          />
          <span className="hero-avatar-badge" data-online={online} aria-hidden="true" />
        </div>

        <div className="hero-copy">
          <div className="hero-title-row">
            <h2>{title}</h2>
            <Pill tone={online ? "ok" : status?.qq === "offline" ? "warn" : "unknown"}>
              {online ? "在线" : status?.qq === "offline" ? "未登录" : "未知"}
            </Pill>
          </div>
          <p className="hero-sub">{subText}</p>
          <div className="hero-actions">
            <Button
              className="btn-primary btn-sm"
              onClick={() => onNavigate(online ? "messages" : "login")}
            >
              <MessageSquare size={14} aria-hidden="true" />
              {online ? "进入消息" : "QQ 登录"}
            </Button>
            <Button className="btn-secondary btn-sm" onClick={onReload} disabled={loading}>
              <RefreshCw size={14} aria-hidden="true" />
              刷新状态
            </Button>
            <Button className="btn-secondary btn-sm" onClick={() => onNavigate("qsign")}>
              <KeyRound size={14} aria-hidden="true" />
              签名服务
            </Button>
          </div>
        </div>
      </div>

      <img className="overview-hero-mascot" src={sakuraMascot} alt="" aria-hidden="true" />
    </section>
  );
}
