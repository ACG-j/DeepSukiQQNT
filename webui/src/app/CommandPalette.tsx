import { useEffect, useMemo, useRef, useState } from "react";
import { Search } from "lucide-react";
import { ALL_PAGES, pageVisibleOffline, type PageId } from "./nav";

export function CommandPalette({
  open,
  online,
  onClose,
  onNavigate,
}: {
  open: boolean;
  online: boolean;
  onClose: () => void;
  onNavigate: (page: PageId) => void;
}) {
  const dialogRef = useRef<HTMLDialogElement>(null);
  const inputRef = useRef<HTMLInputElement>(null);
  const [query, setQuery] = useState("");
  const [activeIndex, setActiveIndex] = useState(0);

  const items = useMemo(() => {
    const keyword = query.trim().toLowerCase();
    return ALL_PAGES.filter((item) => {
      if (!online && !pageVisibleOffline(item.id)) return false;
      if (!keyword) return true;
      return (
        item.label.toLowerCase().includes(keyword) ||
        item.description.toLowerCase().includes(keyword) ||
        item.eyebrow.toLowerCase().includes(keyword) ||
        item.id.includes(keyword)
      );
    });
  }, [online, query]);

  const clampedIndex = Math.min(activeIndex, Math.max(items.length - 1, 0));

  useEffect(() => {
    const dialog = dialogRef.current;
    if (!dialog) return;
    if (open && !dialog.open) {
      setQuery("");
      setActiveIndex(0);
      dialog.showModal();
      requestAnimationFrame(() => inputRef.current?.focus());
    } else if (!open && dialog.open) {
      dialog.close();
    }
    return () => {
      if (dialog.open) dialog.close();
    };
  }, [open]);

  if (!open) return null;

  const choose = (page: PageId) => {
    onNavigate(page);
    onClose();
  };

  return (
    <dialog
      ref={dialogRef}
      className="palette-dialog"
      aria-label="快速跳转页面"
      onCancel={(event) => {
        event.preventDefault();
        onClose();
      }}
      onKeyDown={(event) => {
        if (event.key === "Escape") {
          event.preventDefault();
          event.stopPropagation();
          onClose();
        }
      }}
      onClick={(event) => {
        if (event.target === event.currentTarget) onClose();
      }}
    >
      <div className="palette-input-row">
        <Search size={16} aria-hidden="true" className="muted" />
        <input
          ref={inputRef}
          type="search"
          value={query}
          placeholder="搜索页面或功能…"
          aria-label="搜索页面"
          onChange={(event) => {
            setQuery(event.target.value);
            setActiveIndex(0);
          }}
          onKeyDown={(event) => {
            if (event.key === "ArrowDown") {
              event.preventDefault();
              setActiveIndex((index) => (items.length ? (index + 1) % items.length : 0));
            } else if (event.key === "ArrowUp") {
              event.preventDefault();
              setActiveIndex((index) => (items.length ? (index - 1 + items.length) % items.length : 0));
            } else if (event.key === "Enter" && items[clampedIndex]) {
              event.preventDefault();
              choose(items[clampedIndex].id);
            }
          }}
        />
      </div>
      <div className="palette-list" role="listbox" aria-label="匹配页面">
        {items.length === 0 ? (
          <p className="empty">没有匹配的页面</p>
        ) : (
          items.map((item, index) => {
            const Icon = item.icon;
            return (
              <button
                key={item.id}
                type="button"
                role="option"
                aria-selected={index === clampedIndex}
                className="palette-item"
                onMouseEnter={() => setActiveIndex(index)}
                onClick={() => choose(item.id)}
              >
                <Icon size={17} aria-hidden="true" />
                <span>
                  <strong>{item.label}</strong>
                  <span className="palette-item-desc">{item.description}</span>
                </span>
              </button>
            );
          })
        )}
      </div>
      <div className="palette-foot" aria-hidden="true">
        <span><kbd>↑</kbd><kbd>↓</kbd> 选择</span>
        <span><kbd>Enter</kbd> 跳转</span>
        <span><kbd>Esc</kbd> 关闭</span>
      </div>
    </dialog>
  );
}
