import { useCallback, useEffect, useMemo, useState } from "react";
import { api } from "../../api/endpoints";
import { ApiError, describeError } from "../../api/client";
import type { Endpoint, EndpointConfig, EndpointType } from "../../api/types";
import { useToast } from "../../components/Toast";
import { useResource } from "../../hooks/useResource";
import {
  defaultPort,
  describeChanges,
  isReverse,
  normalizeConfig,
  supportsReconnect,
  supportsWebhookSecret,
  validateEndpoints,
} from "../../utils/endpoints";

const isConflict = (error: unknown) =>
  error instanceof ApiError && error.status === 400 && /revision/i.test(error.message);

export function useNetworkConfig() {
  const toast = useToast();
  const config = useResource((signal) => api.managementConfig(signal), []);
  const [draft, setDraft] = useState<EndpointConfig | null>(null);
  const [selected, setSelected] = useState(0);
  const [problems, setProblems] = useState<string[]>([]);
  const [validated, setValidated] = useState(false);
  const [busy, setBusy] = useState(false);
  const [conflict, setConflict] = useState(false);
  const [saved, setSaved] = useState(false);

  useEffect(() => {
    if (!config.data) return;
    setDraft(structuredClone(config.data));
    setSelected(0);
    setProblems([]);
    setValidated(false);
    setConflict(false);
  }, [config.data]);

  const dirty = useMemo(() => {
    if (!draft || !config.data) return false;
    return JSON.stringify(normalizeConfig(draft)) !== JSON.stringify(normalizeConfig(config.data));
  }, [draft, config.data]);

  const changes = useMemo(() => {
    if (!draft || !config.data) return [];
    return describeChanges(normalizeConfig(config.data), normalizeConfig(draft));
  }, [draft, config.data]);

  const update = useCallback(
    (patch: Partial<Endpoint>) => {
      setDraft((current) => {
        if (!current) return current;
        const endpoints = current.endpoints.map((item, index) =>
          index === selected ? { ...item, ...patch } : item,
        );
        return { ...current, endpoints };
      });
      setValidated(false);
      setSaved(false);
    },
    [selected],
  );

  const changeType = useCallback(
    (type: EndpointType) => {
      setDraft((current) => {
        if (!current) return current;
        const endpoints = current.endpoints.map((item, index) => {
          if (index !== selected) return item;
          const next: Endpoint = { ...item, type };
          if (isReverse(type)) {
            delete next.host;
            delete next.port;
            if (!next.url) next.url = "";
          } else {
            delete next.url;
            next.host = next.host || "127.0.0.1";
            next.port = next.port ?? defaultPort(type);
          }
          if (!supportsReconnect(type)) delete next.reconnect_ms;
          if (!supportsWebhookSecret(type)) delete next.webhook_secret;
          return next;
        });
        return { ...current, endpoints };
      });
      setValidated(false);
      setSaved(false);
    },
    [selected],
  );

  const addEndpoint = useCallback(() => {
    const nextIndex = draft ? draft.endpoints.length : 0;
    setDraft((current) => {
      if (!current) return current;
      const used = new Set(current.endpoints.map((item) => item.name));
      let index = current.endpoints.length + 1;
      while (used.has(`endpoint-${index}`)) index += 1;
      const next: Endpoint = {
        name: `endpoint-${index}`,
        type: "http",
        enabled: true,
        host: "127.0.0.1",
        port: 5700,
      };
      return { ...current, endpoints: [...current.endpoints, next] };
    });
    setSelected(nextIndex);
    setValidated(false);
    setSaved(false);
  }, [draft]);

  const removeEndpoint = useCallback(
    (index: number) => {
      setDraft((current) => {
        if (!current) return current;
        return { ...current, endpoints: current.endpoints.filter((_, position) => position !== index) };
      });
      setSelected((current) => Math.max(0, Math.min(current, (draft?.endpoints.length ?? 1) - 2)));
      setValidated(false);
      setSaved(false);
    },
    [draft?.endpoints.length],
  );

  const runValidation = useCallback(async (): Promise<EndpointConfig | null> => {
    if (!draft) return null;
    const local = validateEndpoints(draft.endpoints);
    if (local.length > 0) {
      setProblems(local);
      setValidated(false);
      return null;
    }
    setProblems([]);
    const payload = normalizeConfig(draft);
    try {
      await api.managementValidate(payload);
      setValidated(true);
      return payload;
    } catch (caught) {
      setValidated(false);
      if (isConflict(caught)) setConflict(true);
      setProblems([describeError(caught)]);
      return null;
    }
  }, [draft]);

  const validateOnly = useCallback(async () => {
    setBusy(true);
    try {
      const payload = await runValidation();
      if (payload) toast({ tone: "ok", title: "校验通过", detail: "保存后需要重启 QQNT 才会生效。" });
    } finally {
      setBusy(false);
    }
  }, [runValidation, toast]);

  const saveConfig = useCallback(async (): Promise<boolean> => {
    if (!draft) return false;
    setBusy(true);
    try {
      const updated = await api.managementSave(normalizeConfig(draft));
      setDraft(structuredClone(updated));
      config.reload();
      setValidated(false);
      setProblems([]);
      setConflict(false);
      setSaved(true);
      toast({ tone: "ok", title: "配置已保存", detail: "重启 QQNT 后生效。" });
      return true;
    } catch (caught) {
      if (isConflict(caught)) setConflict(true);
      setProblems([describeError(caught)]);
      toast({ tone: "danger", title: "配置未保存", detail: describeError(caught) });
      return false;
    } finally {
      setBusy(false);
    }
  }, [config, draft, toast]);

  return {
    config,
    draft,
    selected,
    setSelected,
    problems,
    validated,
    busy,
    setBusy,
    conflict,
    saved,
    dirty,
    changes,
    update,
    changeType,
    addEndpoint,
    removeEndpoint,
    runValidation,
    validateOnly,
    saveConfig,
  };
}
