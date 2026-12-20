import { api } from "../../api/endpoints";
import { describeError } from "../../api/client";
import { Banner, Pill, type Tone } from "../../components/Ui";
import { useResource } from "../../hooks/useResource";
import { useVisibleInterval } from "../../hooks/useVisibleInterval";
import { useStatus } from "../../app/StatusContext";
import { QSignConnection } from "./QSignConnection";
import { QSignInstallPanel } from "./QSignInstallPanel";
import { QSignParamsPanel } from "./QSignParamsPanel";

const POLL_MS = 15_000;

export function QSignPage() {
  const { status, reload: reloadStatus } = useStatus();
  const config = useResource((signal) => api.qsignConfig(signal), []);
  const health = useResource((signal) => api.qsignStatus(signal), []);
  const capabilities = useResource((signal) => api.qsignCapabilities(signal), []);

  useVisibleInterval(() => health.reload(), POLL_MS);

  const reloadAll = () => {
    config.reload();
    health.reload();
    capabilities.reload();
  };

  const healthTone: Tone =
    status === null ? "unknown" : status.qsign === "healthy" ? "ok" : status.qsign === "unhealthy" ? "warn" : "danger";
  const healthLabel =
    status === null ? "未知" : status.qsign === "healthy" ? "健康" : status.qsign === "unhealthy" ? "响应异常" : "不可达";

  return (
    <>
      <QSignInstallPanel
        healthy={status?.qsign === "healthy"}
        onReady={() => {
          reloadStatus();
          reloadAll();
        }}
      />

      <QSignConnection />

      {config.error && (
        <Banner tone="danger" title="无法读取签名服务配置">
          {describeError(config.error)}
        </Banner>
      )}

      <section className="stat-grid" aria-label="签名服务状态">
        <div className="stat">
          <span>WebUI 连接的签名服务</span>
          <strong>
            <Pill tone={healthTone}>{healthLabel}</Pill>
          </strong>
        </div>
        <div className="stat">
          <span>活跃 worker</span>
          <strong>{health.data ? health.data.worker_count : "未知"}</strong>
        </div>
        <div className="stat">
          <span>签名运行时</span>
          <strong>{health.data ? (health.data.runtime_ready ? "已就绪" : "未就绪") : "未知"}</strong>
        </div>
        <div className="stat">
          <span>管理接口版本</span>
          <strong>{health.data?.api_version ?? capabilities.data?.api_version ?? "未知"}</strong>
        </div>
      </section>

      {health.error && (
        <Banner tone="warn" title="无法读取签名服务管理状态">
          {describeError(health.error)}
        </Banner>
      )}

      <QSignParamsPanel
        data={config.data}
        loading={config.loading}
        error={config.error}
        onReload={config.reload}
        onReloadAll={reloadAll}
      />
    </>
  );
}
