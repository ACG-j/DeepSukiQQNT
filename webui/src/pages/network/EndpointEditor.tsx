import { ArrowLeft, Trash2 } from "lucide-react";
import type { Endpoint, EndpointType } from "../../api/types";
import { Button, Checkbox, Input, Select, Switch } from "../../components/Controls";
import { SecretField } from "../../components/SecretField";
import { EmptyState } from "../../components/States";
import { Panel } from "../../components/Ui";
import {
  ENDPOINT_TYPES,
  MAX_INTERVAL_MS,
  defaultPort,
  endpointTarget,
  parseBoundedInt,
  supportsHeartbeat,
  supportsReconnect,
  supportsWebhookSecret,
  typeLabel,
  urlSchemeHint,
  usesListener,
} from "../../utils/endpoints";

export function EndpointEditor({
  endpoint,
  onBack,
  onRemove,
  onUpdate,
  onChangeType,
}: {
  endpoint: Endpoint | null;
  onBack: () => void;
  onRemove: () => void;
  onUpdate: (patch: Partial<Endpoint>) => void;
  onChangeType: (type: EndpointType) => void;
}) {
  return (
    <div className="network-editor-col">
      <Panel
        title={endpoint ? endpoint.name || "未命名端点" : "端点详情"}
        description={
          endpoint ? `${typeLabel(endpoint.type)} · ${endpointTarget(endpoint)}` : "选择左侧端点进行编辑"
        }
        actions={
          <>
            <Button className="btn-ghost btn-sm editor-back" onClick={onBack}>
              <ArrowLeft size={14} aria-hidden="true" />
              返回列表
            </Button>
            {endpoint && (
              <Button className="btn-danger btn-sm" onClick={onRemove}>
                <Trash2 size={14} aria-hidden="true" />
                移除
              </Button>
            )}
          </>
        }
      >
        {!endpoint ? (
          <EmptyState title="未选择端点" description="从列表中选择一个端点，或添加新的端点。" />
        ) : (
          <div className="stack">
            <section className="editor-section">
              <h3 className="editor-section-title">基本信息</h3>
              <div className="form-grid">
                <label className="field">
                  <span className="field-label">名称</span>
                  <Input
                    value={endpoint.name}
                    onChange={(event) => onUpdate({ name: event.target.value })}
                    placeholder="例如 api"
                  />
                  <span className="field-hint">不能为空，同一配置内不能重复。</span>
                </label>
                <div className="field">
                  <Select
                    label="端点类型"
                    value={endpoint.type}
                    options={ENDPOINT_TYPES.map((item) => ({ value: item.value, label: item.label }))}
                    onValueChange={(value) => {
                      const matched = ENDPOINT_TYPES.find((item) => item.value === value)?.value;
                      if (matched) onChangeType(matched);
                    }}
                  />
                  <span className="field-hint">
                    {ENDPOINT_TYPES.find((item) => item.value === endpoint.type)?.summary}
                  </span>
                </div>
                <div className="span-2">
                  <Switch
                    label="启用端点（停用后不参与校验，也不会监听或连接）"
                    checked={endpoint.enabled !== false}
                    onChange={(enabled) => onUpdate({ enabled })}
                  />
                </div>
              </div>
            </section>

            <section className="editor-section">
              <h3 className="editor-section-title">连接</h3>
              {usesListener(endpoint.type) ? (
                <div className="form-grid">
                  <label className="field">
                    <span className="field-label">监听地址</span>
                    <Input
                      value={endpoint.host ?? ""}
                      placeholder="127.0.0.1"
                      onChange={(event) => onUpdate({ host: event.target.value })}
                    />
                    <span className="field-hint">必须是数字 IP；非回环地址必须设置访问令牌。</span>
                  </label>
                  <label className="field">
                    <span className="field-label">端口</span>
                    <Input
                      type="number"
                      min={1}
                      max={65535}
                      value={endpoint.port ?? ""}
                      onChange={(event) => {
                        const port = parseBoundedInt(event.target.value, 65535);
                        onUpdate({ port: port === undefined ? undefined : port });
                      }}
                    />
                    <span className="field-hint">1 到 65535，默认 {defaultPort(endpoint.type)}。</span>
                  </label>
                </div>
              ) : (
                <label className="field">
                  <span className="field-label">目标地址</span>
                  <Input
                    value={endpoint.url ?? ""}
                    placeholder={
                      endpoint.type === "reverse_ws"
                        ? "ws://127.0.0.1:8082/ws"
                        : "http://127.0.0.1:8082/event"
                    }
                    onChange={(event) => onUpdate({ url: event.target.value })}
                  />
                  <span className="field-hint">
                    需要 {urlSchemeHint(endpoint.type)}，不能包含空格或换行。
                    {endpoint.url_secret_hidden && " 原地址中的查询参数已隐藏；不修改地址时会保留原值。"}
                  </span>
                </label>
              )}
            </section>

            <section className="editor-section">
              <h3 className="editor-section-title">事件与心跳</h3>
              {endpoint.type === "http" && (
                <p className="field-hint">HTTP 端点没有事件通道，消息格式与心跳对它没有可见效果。</p>
              )}
              <div className="form-grid">
                <div className="field">
                  <Select
                    label="消息格式"
                    value={endpoint.post_format ?? "array"}
                    options={[
                      { value: "array", label: "数组 array" },
                      { value: "cq", label: "CQ 字符串" },
                      ...(endpoint.post_format === "string"
                        ? [{ value: "string", label: "CQ 字符串（string）" }]
                        : []),
                    ]}
                    onValueChange={(value) => onUpdate({ post_format: value })}
                  />
                  <span className="field-hint">只影响这个端点上报的事件。</span>
                </div>
                <Checkbox
                  label="上报自己发出的消息"
                  description="默认不上报。"
                  checked={endpoint.report_self_message === true}
                  onChange={(report_self_message) => onUpdate({ report_self_message })}
                />
                {supportsHeartbeat(endpoint.type) && (
                  <>
                    <Checkbox
                      label="发送心跳"
                      checked={endpoint.enable_heartbeats !== false}
                      onChange={(enable_heartbeats) => onUpdate({ enable_heartbeats })}
                    />
                    <label className="field">
                      <span className="field-label">心跳间隔（毫秒）</span>
                      <Input
                        type="number"
                        min={0}
                        max={MAX_INTERVAL_MS}
                        value={endpoint.heartbeat_ms ?? 30000}
                        onChange={(event) => {
                          const value = parseBoundedInt(event.target.value, MAX_INTERVAL_MS);
                          if (value !== undefined) onUpdate({ heartbeat_ms: value });
                        }}
                      />
                      <span className="field-hint">0 到 {MAX_INTERVAL_MS}，0 表示不发心跳。</span>
                    </label>
                  </>
                )}
                {supportsReconnect(endpoint.type) && (
                  <label className="field">
                    <span className="field-label">断线重连等待（毫秒）</span>
                    <Input
                      type="number"
                      min={0}
                      max={MAX_INTERVAL_MS}
                      value={endpoint.reconnect_ms ?? 5000}
                      onChange={(event) => {
                        const value = parseBoundedInt(event.target.value, MAX_INTERVAL_MS);
                        if (value !== undefined) onUpdate({ reconnect_ms: value });
                      }}
                    />
                    <span className="field-hint">实际等待不会低于 200 毫秒。</span>
                  </label>
                )}
              </div>
            </section>

            <section className="editor-section">
              <h3 className="editor-section-title">凭据</h3>
              <SecretField
                label="访问令牌"
                isSet={endpoint.access_token_set === true}
                value={endpoint.access_token}
                onChange={(next) => onUpdate({ access_token: next })}
                hint="留空表示不鉴权；非回环监听地址必须设置。原有值不会回显。"
              />
              {supportsWebhookSecret(endpoint.type) && (
                <SecretField
                  label="Webhook 签名密钥"
                  isSet={endpoint.webhook_secret_set === true}
                  value={endpoint.webhook_secret}
                  onChange={(next) => onUpdate({ webhook_secret: next })}
                  hint="用于给反向 HTTP 推送的请求签名；留空表示不签名。"
                />
              )}
            </section>
          </div>
        )}
      </Panel>
    </div>
  );
}
