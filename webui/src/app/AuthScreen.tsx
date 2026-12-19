import { useState, type FormEvent } from "react";
import qqntIcon from "../assets/qqnt-icon.png";
import sakuraMascot from "../assets/sakura-mascot.webp";
import { api } from "../api/endpoints";
import { describeError, setCsrfToken } from "../api/client";
import { Button, Input } from "../components/Controls";

export function AuthScreen({ onAuthenticated }: { onAuthenticated: () => void }) {
  const [password, setPassword] = useState("");
  const [error, setError] = useState("");
  const [busy, setBusy] = useState(false);

  async function submit(event: FormEvent) {
    event.preventDefault();
    setBusy(true);
    setError("");
    try {
      const result = await api.login(password);
      setCsrfToken(result.csrf);
      setPassword("");
      onAuthenticated();
    } catch (caught) {
      setError(describeError(caught));
    } finally {
      setBusy(false);
    }
  }

  return (
    <main className="auth">
      <section className="auth-shell" aria-label="控制台登录">
        <div className="auth-visual">
          <img className="auth-mascot" src={sakuraMascot} alt="" aria-hidden="true" />
          <div className="auth-visual-caption">
            <strong>DeepSuki QQNT</strong>
            <span>樱昼与星夜间的轻盈控制台</span>
          </div>
        </div>
        <div className="auth-card">
          <div className="auth-brand">
            <img className="auth-brand-icon" src={qqntIcon} alt="" />
            <div>
              <h1>进入控制台</h1>
              <p>使用管理员密码登录（单管理员）</p>
            </div>
          </div>
          <form className="stack" onSubmit={submit}>
            <label className="field">
              <span className="field-label">管理员密码</span>
              <Input
                type="password"
                name="password"
                autoComplete="current-password"
                required
                value={password}
                onChange={(event) => setPassword(event.target.value)}
                placeholder="请输入管理员密码"
              />
            </label>
            {error && (
              <p className="field-error" role="alert">
                {error}
              </p>
            )}
            <Button type="submit" className="btn-primary btn-block" disabled={busy || !password}>
              {busy && <span className="spinner" aria-hidden="true" />}
              进入控制台
            </Button>
          </form>
          <p className="auth-foot">密码仅保存在 WebUI 服务运行环境 · 默认监听本机回环</p>
        </div>
      </section>
    </main>
  );
}
