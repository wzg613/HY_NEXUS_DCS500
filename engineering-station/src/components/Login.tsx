import { FormEvent, useState } from 'react';
import { api } from '../services/api';
import { useSession } from '../stores/session';

export default function Login() {
  const { base, username, setSession } = useSession();
  const [url, setUrl] = useState(base);
  const [user, setUser] = useState(username);
  const [pass, setPass] = useState('');
  const [error, setError] = useState('');
  const [busy, setBusy] = useState(false);

  async function submit(ev: FormEvent) {
    ev.preventDefault();
    setBusy(true);
    setError('');
    try {
      api.setBase(url);
      const r = await api.login(user, pass);
      api.setToken(r.token);
      setSession({ base: url, username: user, role: r.role, token: r.token });
    } catch (e) {
      setError((e as Error).message);
    } finally {
      setBusy(false);
    }
  }

  return (
    <div className="login-page">
      <form className="login-card" onSubmit={submit}>
        <h1>Nexus DCS 工程站</h1>
        <p className="muted">连接管理器，编辑并下载控制器程序</p>
        <label>管理器地址
          <input value={url} onChange={(e) => setUrl(e.target.value)} placeholder="http://127.0.0.1:8085" />
        </label>
        <label>用户名
          <input value={user} onChange={(e) => setUser(e.target.value)} autoComplete="username" />
        </label>
        <label>密码
          <input type="password" value={pass} onChange={(e) => setPass(e.target.value)} autoComplete="current-password" />
        </label>
        {error && <div className="error">{error}</div>}
        <button className="btn primary" disabled={busy}>{busy ? '登录中…' : '登录'}</button>
        <p className="hint">MVP：登录 → 程序树 → ST 编辑 → 编译/下载 → 在线监视</p>
      </form>
    </div>
  );
}
