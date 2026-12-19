import { useState } from "react";
import { RefreshCw, Save, ShieldAlert } from "lucide-react";
import { describeError } from "../../api/client";
import { Button } from "../../components/Controls";
import { ConfirmDialog } from "../../components/Modal";
import { EmptyState, ErrorState, SkeletonRows } from "../../components/States";
import { Banner, Panel } from "../../components/Ui";
import { EndpointEditor } from "./EndpointEditor";
import { EndpointList } from "./EndpointList";
import { useNetworkConfig } from "./useNetworkConfig";

export function NetworkPage() {
  const net = useNetworkConfig();
  const [view, setView] = useState<"list" | "editor">("list");
  const [confirmSave, setConfirmSave] = useState(false);
  const [removeIndex, setRemoveIndex] = useState<number | null>(null);
  const [discardOpen, setDiscardOpen] = useState(false);

  const reload = () => {
    setDiscardOpen(false);
    net.config.reload();
  };

  const requestSave = async () => {
    net.setBusy(true);
    try {
      const payload = await net.runValidation();
      if (payload) setConfirmSave(true);
    } finally {
      net.setBusy(false);
    }
  };

  const confirmAndSave = async () => {
    await net.saveConfig();
    setConfirmSave(false);
  };

  if (net.config.loading && !net.config.data && !net.draft) {
    return (
      <Panel title="OneBot 端点" description="正在读取受保护的配置视图">
        <SkeletonRows rows={5} />
      </Panel>
    );
  }

  if (net.config.error && !net.draft) {
    return (
      <>
        <Banner tone="warn" title="无法读取 QQNT 配置">
          {describeError(net.config.error)}。需要为 WebUI 配置 QQNT 管理地址与独立管理令牌
          （DEEPSUKI_QQNT_MANAGEMENT_URL 与 DEEPSUKI_QQNT_MANAGEMENT_TOKEN）后，才能在这里读取和编辑端点。
        </Banner>
        <Panel title="OneBot 端点">
          <ErrorState
            message={describeError(net.config.error)}
            onRetry={net.config.reload}
            retryLabel="重新读取"
          />
        </Panel>
      </>
    );
  }

  if (!net.draft) {
    return (
      <Panel title="OneBot 端点">
        <EmptyState title="没有可显示的配置" description="QQNT 管理接口没有返回端点配置。" />
      </Panel>
    );
  }

  const endpoint = net.draft.endpoints[net.selected] ?? null;

  return (
    <>
      <Banner tone="info" title="配置来源与覆盖">
        这里编辑的是 QQNT 配置文件中的 OneBot 端点。保存后需要重启 QQNT，设备标识和未修改的令牌会保留；端点类启动参数
        （<code className="code-chip">--host</code>、<code className="code-chip">--http-port</code> 等）不能与含 onebot 段的配置文件同时使用。
      </Banner>

      {net.saved && (
        <Banner tone="warn" title="已保存，等待重启">
          配置已写入文件，当前运行的 QQNT 仍在使用旧配置。重启 QQNT 后生效。
        </Banner>
      )}

      {net.conflict && (
        <Banner
          tone="danger"
          title="配置文件已被其他操作修改"
          action={
            <Button className="btn-secondary btn-sm" onClick={reload}>
              重新加载
            </Button>
          }
        >
          当前版本号已失效，保存被拒绝。重新加载后再修改，避免覆盖别人的改动。
        </Banner>
      )}

      {net.problems.length > 0 && (
        <Banner tone="danger" title="校验未通过">
          <ul>
            {net.problems.map((item) => (
              <li key={item}>{item}</li>
            ))}
          </ul>
        </Banner>
      )}

      {net.validated && net.problems.length === 0 && (
        <Banner tone="ok" title="服务端校验通过">
          尚未保存。确认变更后点击“保存配置”。
        </Banner>
      )}

      <div className="network-layout" data-view={view}>
        <EndpointList
          endpoints={net.draft.endpoints}
          selected={net.selected}
          onSelect={(index) => {
            net.setSelected(index);
            setView("editor");
          }}
          onAdd={() => {
            net.addEndpoint();
            setView("editor");
          }}
        />
        <EndpointEditor
          endpoint={endpoint}
          onBack={() => setView("list")}
          onRemove={() => setRemoveIndex(net.selected)}
          onUpdate={net.update}
          onChangeType={net.changeType}
        />
      </div>

      <Panel
        footer={
          <>
            <span className="muted mr-auto">{net.dirty ? "有未保存的修改" : "没有未保存的修改"}</span>
            <Button className="btn-secondary" onClick={() => (net.dirty ? setDiscardOpen(true) : reload())}>
              <RefreshCw size={14} aria-hidden="true" />
              重新加载
            </Button>
            <Button className="btn-secondary" onClick={() => void net.validateOnly()} disabled={net.busy}>
              校验
            </Button>
            <Button
              className="btn-primary"
              onClick={() => void requestSave()}
              disabled={net.busy || !net.dirty}
            >
              {net.busy && <span className="spinner" aria-hidden="true" />}
              <Save size={14} aria-hidden="true" />
              保存配置
            </Button>
          </>
        }
      >
        <span className="field-hint">修改保存前会先通过服务端校验。</span>
      </Panel>

      <ConfirmDialog
        open={confirmSave}
        title="确认保存端点配置"
        description="保存后需要重启 QQNT 才会生效。未修改的令牌与设备标识会保留。"
        confirmLabel="保存并等待重启"
        busy={net.busy}
        onConfirm={() => void confirmAndSave()}
        onClose={() => setConfirmSave(false)}
      >
        <div className="change-summary">
          <strong>将要写入的变更</strong>
          {net.changes.length === 0 ? (
            <span className="muted">没有检测到字段变化。</span>
          ) : (
            <ul>
              {net.changes.map((item) => (
                <li key={item}>{item}</li>
              ))}
            </ul>
          )}
        </div>
        <p className="field-hint">
          <ShieldAlert size={14} aria-hidden="true" className="v-mid" /> 非回环监听端点必须设置访问令牌；令牌留空表示任何人都能调用接口。
        </p>
      </ConfirmDialog>

      <ConfirmDialog
        open={removeIndex !== null}
        title="移除端点"
        description={
          removeIndex !== null
            ? `将从配置中移除「${net.draft.endpoints[removeIndex]?.name || "未命名"}」。`
            : undefined
        }
        confirmLabel="移除"
        tone="danger"
        onConfirm={() => {
          if (removeIndex !== null) net.removeEndpoint(removeIndex);
          setRemoveIndex(null);
        }}
        onClose={() => setRemoveIndex(null)}
      />

      <ConfirmDialog
        open={discardOpen}
        title="放弃未保存的修改"
        description="重新加载会丢弃当前编辑的内容，并使用 QQNT 配置文件中的最新值。"
        confirmLabel="放弃并重新加载"
        tone="danger"
        onConfirm={reload}
        onClose={() => setDiscardOpen(false)}
      />
    </>
  );
}
