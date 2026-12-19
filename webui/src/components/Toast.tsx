import { createContext, useCallback, useContext, useMemo, useRef, useState, type ReactNode } from "react";
import { X } from "lucide-react";
import { Button } from "./Controls";

export type ToastTone = "ok" | "warn" | "danger" | "info";

type ToastItem = { id: number; tone: ToastTone; title: string; detail?: string };

type ToastContextValue = { push: (toast: Omit<ToastItem, "id">) => void };

const ToastContext = createContext<ToastContextValue | null>(null);

export function ToastProvider({ children }: { children: ReactNode }) {
  const [items, setItems] = useState<ToastItem[]>([]);
  const nextId = useRef(1);

  const push = useCallback((toast: Omit<ToastItem, "id">) => {
    const lifetime = toast.tone === "danger" ? 9000 : toast.tone === "warn" ? 7500 : 5200;
    const id = nextId.current++;
    setItems((current) => [...current.slice(-3), { ...toast, id }]);
    window.setTimeout(() => {
      setItems((current) => current.filter((item) => item.id !== id));
    }, lifetime);
  }, []);

  const dismiss = useCallback((id: number) => {
    setItems((current) => current.filter((item) => item.id !== id));
  }, []);

  const value = useMemo(() => ({ push }), [push]);

  return (
    <ToastContext.Provider value={value}>
      {children}
      <div className="toast-region" role="status" aria-live="polite">
        {items.map((item) => (
          <div key={item.id} className={`toast toast-${item.tone}`}>
            <span className="toast-dot" aria-hidden="true" />
            <div className="toast-body">
              <strong className="toast-title">{item.title}</strong>
              {item.detail && <span className="toast-detail">{item.detail}</span>}
            </div>
            <Button
              className="btn-ghost btn-icon btn-sm"
              onClick={() => dismiss(item.id)}
              aria-label="关闭提示"
            >
              <X size={14} aria-hidden="true" />
            </Button>
          </div>
        ))}
      </div>
    </ToastContext.Provider>
  );
}

export function useToast(): (toast: Omit<ToastItem, "id">) => void {
  const context = useContext(ToastContext);
  if (!context) throw new Error("useToast must be used inside ToastProvider");
  return context.push;
}
