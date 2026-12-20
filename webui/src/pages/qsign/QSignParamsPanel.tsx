import { RefreshCw, Save } from "lucide-react";
import { describeError, type ApiError } from "../../api/client";
import type { QsignConfig } from "../../api/types";
import { Button, Input } from "../../components/Controls";
import { ConfirmDialog } from "../../components/Modal";
import { ErrorState, SkeletonRows } from "../../components/States";
import { Banner, Panel } from "../../components/Ui";
import { useQSignConfig } from "./useQSignConfig";

export function QSignParamsPanel({
  data,
  loading,
  error,
  onReload,
  onReloadAll,
}: {
  data: QsignConfig | null;
  loading: boolean;
  error: ApiError | null;
  onReload: () => void;
  onReloadAll: () => void;
}) {
  const form = useQSignConfig(data, onReload);

  return (
    <>
      <Panel
        title="可配置参数"
        actions={
          <Button className="btn-secondary btn-sm" onClick={onReloadAll} disabled={loading}>
            <RefreshCw size={14} aria-hidden="true" />
            重新加载
          </Button>
        }
      >
        {loading && !data ? (
          <SkeletonRows rows={3} />
        ) : !data ? (
          <ErrorState message={describeError(error)} onRetry={onReload} />
        ) : (
          <div className="stack">
            {data.restart_required && (
              <Banner tone="warn" title="当前配置需要重启签名服务">
                已保存的参数与签名服务启动时读取的不一致，重启后才会生效。
              </Banner>
            )}
            {form.saved && (
              <Banner tone="ok" title="配置已保存">
                重启签名服务后生效。
              </Banner>
            )}
            {form.conflict && (
              <Banner
                tone="danger"
                title="配置已被其他操作修改"
                action={
                  <Button className="btn-secondary btn-sm" onClick={onReload}>
                    重新加载
                  </Button>
                }
              >
                重新加载后再保存，避免覆盖别人的修改。
              </Banner>
            )}
            {form.problems.length > 0 && (
              <Banner tone="danger" title="参数未通过校验">
                <ul>
                  {form.problems.map((item) => (
                    <li key={item}>{item}</li>
                  ))}
                </ul>
              </Banner>
            )}
            {form.validated && form.problems.length === 0 && (
              <Banner tone="ok" title="校验通过">
                签名服务接受了当前参数，可以保存。
              </Banner>
            )}

            <div className="form-grid">
              <label className="field">
                <span className="field-label">worker 数量上限</span>
                <Input
                  value={form.workersText}
                  inputMode="numeric"
                  onChange={(event) => form.setWorkersText(event.target.value)}
                />
              </label>
              <label className="field">
                <span className="field-label">空闲回收时间（秒）</span>
                <Input
                  value={form.idleText}
                  inputMode="numeric"
                  onChange={(event) => form.setIdleText(event.target.value)}
                />
              </label>
            </div>

            <div className="inline-actions">
              <Button className="btn-secondary" onClick={() => void form.runValidate()} disabled={form.busy}>
                校验
              </Button>
              <Button
                className="btn-primary"
                onClick={() => void form.requestSave()}
                disabled={form.busy || !form.dirty}
              >
                <Save size={14} aria-hidden="true" />
                保存配置
              </Button>
              {form.dirty && <span className="faint">有未保存的修改</span>}
            </div>
          </div>
        )}
      </Panel>

      <ConfirmDialog
        open={form.confirmOpen}
        title="保存签名服务配置"
        description="保存后需要重启签名服务才会生效。"
        confirmLabel="保存"
        busy={form.busy}
        onConfirm={() => void form.save()}
        onClose={() => form.setConfirmOpen(false)}
      >
        <dl className="kv-list">
          <div className="kv">
            <dt>worker 数量上限</dt>
            <dd>{form.parsed.settings?.max_workers ?? "未填写"}</dd>
          </div>
          <div className="kv">
            <dt>空闲回收时间</dt>
            <dd>{form.parsed.settings?.worker_idle_seconds ?? "未填写"} 秒</dd>
          </div>
        </dl>
      </ConfirmDialog>
    </>
  );
}
