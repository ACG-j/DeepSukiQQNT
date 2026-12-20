import { useEffect, useMemo, useState } from "react";
import { api } from "../../api/endpoints";
import { ApiError, describeError } from "../../api/client";
import type { QsignConfig, QsignSettings } from "../../api/types";
import { useToast } from "../../components/Toast";
import { parseBoundedInt } from "../../utils/endpoints";

function isConflict(error: unknown): boolean {
  return error instanceof ApiError && error.status === 409;
}

export function useQSignConfig(data: QsignConfig | null, reload: () => void) {
  const toast = useToast();
  const [workersText, setWorkersText] = useState("");
  const [idleText, setIdleText] = useState("");
  const [problems, setProblems] = useState<string[]>([]);
  const [validated, setValidated] = useState(false);
  const [busy, setBusy] = useState(false);
  const [conflict, setConflict] = useState(false);
  const [saved, setSaved] = useState(false);
  const [confirmOpen, setConfirmOpen] = useState(false);

  useEffect(() => {
    if (!data) return;
    setWorkersText(String(data.settings.max_workers));
    setIdleText(String(data.settings.worker_idle_seconds));
    setProblems([]);
    setValidated(false);
    setConflict(false);
  }, [data]);

  const parsed = useMemo(() => {
    const next: string[] = [];
    const maxWorkers = parseBoundedInt(workersText, 64);
    if (maxWorkers === undefined || maxWorkers < 1) next.push("worker 数量必须是 1 到 64 之间的整数。");
    const idleSeconds = parseBoundedInt(idleText, 86400);
    if (idleSeconds === undefined || idleSeconds < 60) next.push("空闲回收时间必须是 60 到 86400 秒之间的整数。");
    const settings: QsignSettings | null =
      next.length === 0 && maxWorkers !== undefined && idleSeconds !== undefined
        ? { max_workers: maxWorkers, worker_idle_seconds: idleSeconds }
        : null;
    return { problems: next, settings };
  }, [workersText, idleText]);

  const dirty = useMemo(() => {
    if (!data || !parsed.settings) return false;
    return (
      data.settings.max_workers !== parsed.settings.max_workers ||
      data.settings.worker_idle_seconds !== parsed.settings.worker_idle_seconds
    );
  }, [data, parsed.settings]);

  const runValidate = async (): Promise<boolean> => {
    setProblems(parsed.problems);
    setValidated(false);
    if (!data || !parsed.settings) return false;
    setBusy(true);
    try {
      await api.qsignValidate({ revision: data.revision, settings: parsed.settings });
      setValidated(true);
      setConflict(false);
      return true;
    } catch (caught) {
      if (isConflict(caught)) setConflict(true);
      else setProblems([describeError(caught)]);
      return false;
    } finally {
      setBusy(false);
    }
  };

  const requestSave = async () => {
    if (await runValidate()) setConfirmOpen(true);
  };

  const save = async () => {
    if (!data || !parsed.settings) return;
    setBusy(true);
    try {
      await api.qsignSave({ revision: data.revision, settings: parsed.settings });
      setSaved(true);
      setValidated(false);
      setConfirmOpen(false);
      reload();
      toast({ tone: "ok", title: "签名服务配置已保存", detail: "重启签名服务后生效。" });
    } catch (caught) {
      if (isConflict(caught)) setConflict(true);
      else setProblems([describeError(caught)]);
      setConfirmOpen(false);
    } finally {
      setBusy(false);
    }
  };

  return {
    workersText,
    idleText,
    problems,
    validated,
    busy,
    conflict,
    saved,
    confirmOpen,
    parsed,
    dirty,
    setWorkersText: (value: string) => {
      setWorkersText(value);
      setValidated(false);
      setSaved(false);
    },
    setIdleText: (value: string) => {
      setIdleText(value);
      setValidated(false);
      setSaved(false);
    },
    setConfirmOpen,
    runValidate,
    requestSave,
    save,
  };
}
