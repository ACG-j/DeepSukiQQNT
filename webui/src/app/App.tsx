import { useCallback, useEffect, useMemo, useRef, useState } from "react";
import { api } from "../api/endpoints";
import { onUnauthorized, setCsrfToken } from "../api/client";
import type { ConversationTarget } from "../api/types";
import { SakuraPetals } from "../components/SakuraPetals";
import { ToastProvider } from "../components/Toast";
import { useMediaQuery } from "../hooks/useMediaQuery";
import { usePreference } from "../hooks/usePreference";
import { AuthScreen } from "./AuthScreen";
import { CommandPalette } from "./CommandPalette";
import { pageVisibleOffline, parseHash, type PageId } from "./nav";
import { StatusProvider, useStatus } from "./StatusContext";
import { Topbar, WorkspaceNavigation } from "./WorkspaceChrome";
import { OverviewPage } from "../pages/overview/OverviewPage";
import { LoginPage } from "../pages/LoginPage";
import { MessagesPage } from "../pages/messages/MessagesPage";
import { ContactsPage } from "../pages/ContactsPage";
import { NetworkPage } from "../pages/network/NetworkPage";
import { QSignPage } from "../pages/qsign/QSignPage";
import { QZonePage } from "../pages/qzone/QZonePage";
import { LogsPage } from "../pages/LogsPage";
import { SettingsPage } from "../pages/SettingsPage";
import { AboutPage } from "../pages/AboutPage";

function useHashPage(): [PageId, (page: PageId) => void] {
  const [page, setPage] = useState<PageId>(() => parseHash(window.location.hash));
  useEffect(() => {
    const listener = () => setPage(parseHash(window.location.hash));
    window.addEventListener("hashchange", listener);
    return () => window.removeEventListener("hashchange", listener);
  }, []);
  const navigate = useCallback((next: PageId) => {
    window.location.hash = next;
    setPage(next);
  }, []);
  return [page, navigate];
}

function useAppearance() {
  const [theme, setTheme] = usePreference<"light" | "night">("deepsuki-qqnt-theme", "light");
  const [motion, setMotion] = usePreference<"auto" | "reduce">("deepsuki-qqnt-motion", "auto");

  useEffect(() => {
    const root = document.documentElement;
    root.dataset.theme = theme;
    root.classList.toggle("dark", theme === "night");
    if (motion === "reduce") root.dataset.motion = "reduce";
    else delete root.dataset.motion;
  }, [theme, motion]);

  return { theme, setTheme, motion, setMotion };
}

function Shell({
  theme,
  onToggleTheme,
  onThemeChange,
  motion,
  onMotionChange,
}: {
  theme: "light" | "night";
  onToggleTheme: () => void;
  onThemeChange: (theme: "light" | "night") => void;
  motion: "auto" | "reduce";
  onMotionChange: (value: "auto" | "reduce") => void;
}) {
  const { status } = useStatus();
  const online = status?.qq === "online";
  const [page, navigate] = useHashPage();
  const [menuOpen, setMenuOpen] = useState(false);
  const [paletteOpen, setPaletteOpen] = useState(false);
  const [pendingConversation, setPendingConversation] = useState<ConversationTarget | null>(null);
  const compact = useMediaQuery("(max-width: 900px)");

  const pageRef = useRef<HTMLElement>(null);
  const closeMenu = useCallback(() => setMenuOpen(false), []);

  useEffect(() => {
    if (!compact) setMenuOpen(false);
  }, [compact]);

  useEffect(() => {
    if (status && !online && !pageVisibleOffline(page)) navigate("login");
  }, [status, online, page, navigate]);

  useEffect(() => {
    const onKeyDown = (event: KeyboardEvent) => {
      if ((event.ctrlKey || event.metaKey) && event.key.toLowerCase() === "k") {
        event.preventDefault();
        setPaletteOpen((open) => !open);
      }
    };
    window.addEventListener("keydown", onKeyDown);
    return () => window.removeEventListener("keydown", onKeyDown);
  }, []);

  const go = useCallback(
    (next: PageId) => {
      navigate(next);
      setMenuOpen(false);
      if (compact) requestAnimationFrame(() => pageRef.current?.focus({ preventScroll: true }));
    },
    [compact, navigate],
  );

  const openConversation = useCallback(
    (target: ConversationTarget) => {
      setPendingConversation(target);
      go("messages");
    },
    [go],
  );

  const clearPendingConversation = useCallback(() => setPendingConversation(null), []);

  const activePage = !online && !pageVisibleOffline(page) ? "login" : page;

  useEffect(() => {
    if (pageRef.current) pageRef.current.scrollTop = 0;
  }, [activePage]);

  const content = useMemo(() => {
    switch (page) {
      case "overview":
        return <OverviewPage onNavigate={go} onOpenConversation={openConversation} />;
      case "login":
        return <LoginPage onOpenQSign={() => go("qsign")} />;
      case "messages":
        return <MessagesPage pending={pendingConversation} onPendingConsumed={clearPendingConversation} />;
      case "contacts":
        return <ContactsPage onNavigate={go} onOpenConversation={openConversation} />;
      case "network":
        return <NetworkPage />;
      case "qsign":
        return <QSignPage />;
      case "qzone":
        return <QZonePage />;
      case "logs":
        return <LogsPage />;
      case "about":
        return <AboutPage />;
      case "settings":
        return (
          <SettingsPage
            theme={theme}
            onThemeChange={onThemeChange}
            motion={motion}
            onMotionChange={onMotionChange}
          />
        );
      default:
        return <OverviewPage onNavigate={go} onOpenConversation={openConversation} />;
    }
  }, [page, go, openConversation, pendingConversation, clearPendingConversation, theme, onThemeChange, motion, onMotionChange]);

  return (
    <div className="workspace">
      <a
        className="skip-link"
        href="#main"
        onClick={(event) => {
          event.preventDefault();
          pageRef.current?.focus();
        }}
      >
        跳到主要内容
      </a>
      {!compact && (
        <WorkspaceNavigation
          page={activePage}
          compact={compact}
          open={menuOpen}
          onOpen={() => setMenuOpen(true)}
          onDismiss={closeMenu}
          onNavigate={go}
          onLogout={() => void logout()}
        />
      )}
      <div className="main">
        <Topbar
          page={activePage}
          theme={theme}
          onToggleTheme={onToggleTheme}
          onOpenPalette={() => setPaletteOpen(true)}
        />
        <main id="main" ref={pageRef} className="page" tabIndex={-1}>
          <div key={activePage} className={`page-content page-content--${activePage}`}>
            {!online && !pageVisibleOffline(page) ? (
              status === null ? (
                <p className="muted" role="status">
                  正在确认登录状态…
                </p>
              ) : (
                <LoginPage onOpenQSign={() => go("qsign")} />
              )
            ) : (
              content
            )}
          </div>
        </main>
      </div>
      {compact && (
        <WorkspaceNavigation
          page={activePage}
          compact={compact}
          open={menuOpen}
          onOpen={() => setMenuOpen(true)}
          onDismiss={closeMenu}
          onNavigate={go}
          onLogout={() => void logout()}
        />
      )}
      <CommandPalette
        open={paletteOpen}
        online={online}
        onClose={() => setPaletteOpen(false)}
        onNavigate={go}
      />
    </div>
  );
}

async function logout(): Promise<void> {
  try {
    await api.logout();
  } catch {
    /* local session is dropped either way */
  }
  setCsrfToken("");
  window.location.reload();
}

export function App() {
  const [authenticated, setAuthenticated] = useState<boolean | null>(null);
  const { theme, setTheme, motion, setMotion } = useAppearance();

  useEffect(() => {
    let active = true;
    api
      .session()
      .then((session) => {
        if (!active) return;
        setCsrfToken(session.csrf ?? "");
        setAuthenticated(session.authenticated);
      })
      .catch(() => {
        if (active) setAuthenticated(false);
      });
    return () => {
      active = false;
    };
  }, []);

  useEffect(() => {
    onUnauthorized(() => setAuthenticated(false));
    return () => onUnauthorized(null);
  }, []);

  const toggleTheme = useCallback(() => setTheme(theme === "night" ? "light" : "night"), [theme, setTheme]);

  if (authenticated === null) {
    return (
      <div className="auth">
        <p className="muted" role="status">
          正在检查登录状态…
        </p>
      </div>
    );
  }

  return (
    <ToastProvider>
      <SakuraPetals />
      {authenticated ? (
        <StatusProvider>
          <Shell
            theme={theme}
            onToggleTheme={toggleTheme}
            onThemeChange={setTheme}
            motion={motion}
            onMotionChange={setMotion}
          />
        </StatusProvider>
      ) : (
        <AuthScreen onAuthenticated={() => setAuthenticated(true)} />
      )}
    </ToastProvider>
  );
}
