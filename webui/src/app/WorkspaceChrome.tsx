import { useEffect, useRef, type MouseEvent } from "react";
import { Ellipsis, Info, LogOut, Moon, RefreshCw, Search, Sun } from "lucide-react";
import { Avatar } from "../components/Avatar";
import { SakuraEmblem } from "../components/SakuraPetals";
import { NAV_GROUPS, findPage, pageVisibleOffline, type PageId } from "./nav";
import { useStatus } from "./StatusContext";

export function Topbar({
  page,
  theme,
  onToggleTheme,
  onOpenPalette,
}: {
  page: PageId;
  theme: "light" | "night";
  onToggleTheme: () => void;
  onOpenPalette: () => void;
}) {
  const { status: lastStatus, error, reload, loading } = useStatus();
  const status = error ? null : lastStatus;
  const meta = findPage(page);
  const themeLabel = theme === "night" ? "切换到樱昼主题" : "切换到星夜主题";
  const streamLabel = status === null ? "事件流未知" : status.event_stream ? "事件流已连接" : "事件流未连接";

  return (
    <header className="topbar">
      <div className="topbar-leading">
        <span className="topbar-bar" aria-hidden="true" />
        <div className="topbar-title">
          <h1>{meta.label}</h1>
          <span className="topbar-eyebrow">{meta.eyebrow}</span>
        </div>
      </div>
      <div className="topbar-actions">
        <button
          type="button"
          className="topbar-palette-btn"
          onClick={onOpenPalette}
          aria-label="快速跳转页面"
        >
          <Search size={14} aria-hidden="true" />
          <span>跳转</span>
          <kbd>Ctrl K</kbd>
        </button>
        <span className="stream-chip hide-mobile" data-connected={status?.event_stream === true}>
          {streamLabel}
        </span>
        <button
          type="button"
          className="toolbar-icon-btn"
          onClick={reload}
          disabled={loading}
          aria-label="刷新运行状态"
          title="刷新运行状态"
        >
          <RefreshCw size={16} aria-hidden="true" />
        </button>
        <button
          type="button"
          className="toolbar-icon-btn"
          onClick={onToggleTheme}
          aria-label={themeLabel}
          title={themeLabel}
        >
          {theme === "night" ? <Sun size={16} aria-hidden="true" /> : <Moon size={16} aria-hidden="true" />}
        </button>
      </div>
    </header>
  );
}

type NavigationProps = {
  page: PageId;
  compact: boolean;
  open: boolean;
  onOpen: () => void;
  onDismiss: () => void;
  onNavigate: (page: PageId) => void;
  onLogout: () => void;
};

export function WorkspaceNavigation({
  page,
  compact,
  open,
  onOpen,
  onDismiss,
  onNavigate,
  onLogout,
}: NavigationProps) {
  const { status } = useStatus();
  const dialogRef = useRef<HTMLDialogElement>(null);
  const accountId = status?.account?.user_id ? String(status.account.user_id) : "";
  const nickname = status?.account?.nickname ?? "";
  const online = status?.qq === "online";
  const primary: PageId[] = ["overview", online ? "messages" : "login", "logs"];

  useEffect(() => {
    const drawer = dialogRef.current;
    if (!drawer) return;
    if (open && !drawer.open) {
      drawer.showModal();
      drawer.querySelector<HTMLElement>(".rail-link")?.focus();
    } else if (!open && drawer.open) {
      drawer.close();
    }
    return () => {
      if (drawer.open) drawer.close();
    };
  }, [compact, open]);

  function follow(event: MouseEvent<HTMLAnchorElement>, id: PageId) {
    if (event.button !== 0 || event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
    event.preventDefault();
    dialogRef.current?.close();
    onNavigate(id);
  }

  const contents = (
    <>
      {!compact && (
        <div className="rail-brand">
          <div className="rail-brand-mark">
            <SakuraEmblem size={28} />
          </div>
          <strong>DeepSuki QQNT</strong>
          <span>SAKURA CONSOLE</span>
        </div>
      )}
      <nav className="rail-nav" aria-label="主导航">
        {NAV_GROUPS.map((group) => {
          const items = group.items.filter(
            ({ id }) => (online || pageVisibleOffline(id)) && (!compact || !primary.includes(id)),
          );
          if (items.length === 0) return null;
          return (
            <div className="rail-group" key={group.label}>
              <div className="rail-label">{group.label}</div>
              {items.map(({ id, icon: Icon, label }) => (
                <a
                  key={id}
                  className="rail-link"
                  href={`#${id}`}
                  aria-current={page === id ? "page" : undefined}
                  onClick={(event) => follow(event, id)}
                >
                  <Icon size={16} aria-hidden="true" />
                  <span>{label}</span>
                </a>
              ))}
            </div>
          );
        })}
        <a
          className="rail-link rail-about"
          href="#about"
          aria-current={page === "about" ? "page" : undefined}
          onClick={(event) => follow(event, "about")}
        >
          <Info size={16} aria-hidden="true" />
          <span>关于</span>
        </a>
      </nav>
      <div className="rail-account">
        <Avatar kind="user" id={accountId} label={nickname || "管"} size="sm" />
        <div className="rail-account-detail">
          <strong title={nickname || "管理员"}>{nickname || "管理员"}</strong>
          <span>{accountId ? `QQ ${accountId}` : "未获取账号"}</span>
        </div>
        <button
          type="button"
          className="rail-close"
          onClick={onLogout}
          aria-label="退出登录"
          title="退出登录"
        >
          <LogOut size={15} aria-hidden="true" />
        </button>
      </div>
    </>
  );

  if (compact) {
    return (
      <>
        <div className="dock-slot">
          <nav className="dock" aria-label="底部导航">
            {primary.map((id) => {
              const { icon: Icon } = findPage(id);
              const label =
                id === "overview" ? "概览" : id === "messages" ? "消息" : id === "login" ? "登录" : "日志";
              return (
                <a
                  key={id}
                  href={`#${id}`}
                  aria-current={page === id ? "page" : undefined}
                  className="dock-item"
                  onClick={(event) => follow(event, id)}
                >
                  <Icon size={18} aria-hidden="true" />
                  <span>{label}</span>
                </a>
              );
            })}
            <button
              type="button"
              className="dock-item"
              onClick={onOpen}
              aria-haspopup="dialog"
              aria-expanded={open}
              aria-controls="workspace-navigation"
              aria-current={!primary.includes(page) ? "true" : undefined}
            >
              <Ellipsis size={18} aria-hidden="true" />
              <span>更多</span>
            </button>
          </nav>
        </div>
        <dialog
          ref={dialogRef}
          id="workspace-navigation"
          className="drawer-dialog"
          aria-label="更多页面"
          onCancel={(event) => {
            event.preventDefault();
            onDismiss();
          }}
          onKeyDown={(event) => {
            if (event.key === "Escape") {
              event.preventDefault();
              event.stopPropagation();
              onDismiss();
            }
          }}
          onClick={(event) => {
            if (event.target === event.currentTarget) onDismiss();
          }}
        >
          <div className="rail">{contents}</div>
        </dialog>
      </>
    );
  }

  return <aside className="rail">{contents}</aside>;
}
