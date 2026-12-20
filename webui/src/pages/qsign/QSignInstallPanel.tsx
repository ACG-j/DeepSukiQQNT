import { useEffect, useRef, useState } from "react";
import { Download, ExternalLink } from "lucide-react";
import { api } from "../../api/endpoints";
import { describeError } from "../../api/client";
import { Button } from "../../components/Controls";
import { ErrorState, SkeletonRows } from "../../components/States";
import { useToast } from "../../components/Toast";
import { Panel } from "../../components/Ui";
import { useResource } from "../../hooks/useResource";
import { useVisibleInterval } from "../../hooks/useVisibleInterval";
import { formatBytes } from "../../utils/format";

export function QSignInstallPanel({
  healthy,
  onReady,
}: {
  healthy: boolean;
  onReady: () => void;
}) {
  const toast = useToast();
  const installation = useResource((signal) => api.qsignInstall(signal), []);
  const [installBusy, setInstallBusy] = useState(false);
  const onReadyRef = useRef(onReady);
  onReadyRef.current = onReady;

  const installActive =
    installation.data != null && ["downloading", "installing", "starting"].includes(installation.data.state);
  useVisibleInterval(installation.reload, installActive ? 2000 : null);

  useEffect(() => {
    if (installation.data?.state === "ready") {
      onReadyRef.current();
    }
  }, [installation.data?.state]);

  const install = async () => {
    setInstallBusy(true);
    try {
      await api.qsignInstallStart();
      installation.reload();
    } catch (error) {
      toast({ tone: "danger", title: "无法开始部署", detail: describeError(error) });
      installation.reload();
    } finally {
      setInstallBusy(false);
    }
  };

  return (
    <Panel title="部署签名服务" description="DeepSuki-QSign · 原生 Windows 与 Linux 签名服务">
      {installation.loading && !installation.data ? (
        <SkeletonRows rows={1} />
      ) : installation.error && !installation.data ? (
        <ErrorState message={describeError(installation.error)} onRetry={installation.reload} />
      ) : (
        installation.data && (
          <div className="stack">
            <div className="theme-row">
              <div>
                <strong>{installation.data.supported ? "本机自动部署" : "查看适合当前环境的部署方式"}</strong>
                <p className="field-hint">{installation.data.reason}</p>
              </div>
              {installation.data.supported ? (
                <Button
                  className="btn-primary"
                  onClick={() => void install()}
                  disabled={installBusy || installActive || healthy}
                >
                  <Download size={15} aria-hidden="true" />
                  {installActive ? "部署中…" : healthy ? "服务已运行" : "一键下载并启动"}
                </Button>
              ) : (
                <a
                  className="btn btn-secondary"
                  href="https://github.com/xiaojiang233/DeepSuki-QSign#readme"
                  target="_blank"
                  rel="noreferrer"
                >
                  <ExternalLink size={15} aria-hidden="true" />
                  部署指南
                </a>
              )}
            </div>
            {installation.data.message && (
              <p className="field-hint" role="status">
                {installation.data.message}
              </p>
            )}
            {installActive && (
              <div className="install-progress">
                {installation.data.total_bytes ? (
                  <>
                    <progress
                      aria-label="下载进度"
                      max={installation.data.total_bytes}
                      value={installation.data.downloaded_bytes ?? 0}
                    />
                    <span className="field-hint">
                      {formatBytes(installation.data.downloaded_bytes ?? 0)} /{" "}
                      {formatBytes(installation.data.total_bytes)}
                      {` · ${Math.min(100, Math.floor((100 * (installation.data.downloaded_bytes ?? 0)) / installation.data.total_bytes))}%`}
                      {installation.data.source ? ` · ${installation.data.source}` : ""}
                    </span>
                  </>
                ) : (
                  <span className="field-hint">
                    <span className="spinner" aria-hidden="true" /> 正在处理，请稍候
                  </span>
                )}
              </div>
            )}
            <p className="field-hint">
              QSign 下载会测速 GitHub 和第三方镜像并校验文件；首次启动还会下载官方 QQ 运行时，约 319 MiB。签名请求包含 QQ 号、设备标识和协议内容，使用他人服务时这些数据会到达对方机器。
            </p>
          </div>
        )
      )}
    </Panel>
  );
}
