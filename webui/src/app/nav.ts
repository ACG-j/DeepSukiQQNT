import type { LucideIcon } from "lucide-react";
import {
  Images,
  Info,
  KeyRound,
  LayoutDashboard,
  MessageSquare,
  Network,
  QrCode,
  ScrollText,
  Settings,
  Users,
} from "lucide-react";

export type PageId =
  | "overview"
  | "login"
  | "messages"
  | "contacts"
  | "network"
  | "qsign"
  | "qzone"
  | "logs"
  | "settings"
  | "about";

export type NavItem = {
  id: PageId;
  label: string;
  eyebrow: string;
  description: string;
  icon: LucideIcon;
};

export const NAV_GROUPS: { label: string; items: NavItem[] }[] = [
  {
    label: "日常",
    items: [
      { id: "overview", label: "运行概览", eyebrow: "01 / OVERVIEW", description: "QQ 会话、OneBot、事件流与签名服务", icon: LayoutDashboard },
      { id: "messages", label: "消息中心", eyebrow: "02 / MESSAGES", description: "与好友和群聊收发文字与图片", icon: MessageSquare },
      { id: "contacts", label: "好友与群", eyebrow: "03 / CONTACTS", description: "从联系人列表发起会话", icon: Users },
      { id: "login", label: "QQ 登录", eyebrow: "04 / LOGIN", description: "查看登录阶段并完成扫码", icon: QrCode },
    ],
  },
  {
    label: "服务",
    items: [
      { id: "network", label: "网络配置", eyebrow: "05 / NETWORK", description: "管理 OneBot 端点", icon: Network },
      { id: "qsign", label: "签名服务", eyebrow: "06 / QSIGN", description: "健康状态、worker 与可配置参数", icon: KeyRound },
      { id: "qzone", label: "QQ 空间", eyebrow: "07 / QZONE", description: "发表说说，并查看自己的动态", icon: Images },
    ],
  },
  {
    label: "系统",
    items: [
      { id: "logs", label: "运行日志", eyebrow: "08 / LOGS", description: "WebUI 与 QQNT 的脱敏事件", icon: ScrollText },
      { id: "settings", label: "系统设置", eyebrow: "09 / SETTINGS", description: "外观与运行环境", icon: Settings },
    ],
  },
];

export const ABOUT_PAGE: NavItem = {
  id: "about",
  label: "关于",
  eyebrow: "10 / ABOUT",
  description: "版本、构建信息与项目地址",
  icon: Info,
};

export const ALL_PAGES: NavItem[] = [...NAV_GROUPS.flatMap((group) => group.items), ABOUT_PAGE];

const OFFLINE_PAGES = new Set<PageId>(["overview", "login", "network", "qsign", "logs", "about"]);

export function pageVisibleOffline(id: PageId): boolean {
  return OFFLINE_PAGES.has(id);
}

export function findPage(id: string): NavItem {
  return ALL_PAGES.find((item) => item.id === id) ?? ALL_PAGES[0];
}

export function parseHash(hash: string): PageId {
  const value = hash.replace(/^#\/?/, "").trim();
  const match = ALL_PAGES.find((item) => item.id === value);
  return match ? match.id : "overview";
}
