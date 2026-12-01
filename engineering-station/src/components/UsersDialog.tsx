import { useEffect, useState } from 'react';
import { PlatformApi } from '../services/platform';

const api = new PlatformApi();

interface User { id: string; username: string; role: string; }

export default function UsersDialog(props: { onClose: () => void }) {
  const [users, setUsers] = useState<User[]>([]);
  const [name, setName] = useState('');
  const [pass, setPass] = useState('');
  const [role, setRole] = useState('engineer');
  const [error, setError] = useState('');

  async function load() { try { setUsers((await api.listUsers()).users ?? []); } catch (e) { setError((e as Error).message); } }
  useEffect(() => { load(); }, []);

  async function add() {
    if (!name.trim() || !pass) { setError('用户名/密码不能为空'); return; }
    try { await api.createUser({ username: name.trim(), password: pass, role }); setName(''); setPass(''); await load(); }
    catch (e) { setError((e as Error).message); }
  }

  async function remove(u: User) {
    if (!window.confirm(`删除用户 ${u.username}？`)) return;
    try { await api.deleteUser(u.id); await load(); } catch (e) { setError((e as Error).message); }
  }

  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 480 }}>
        <div className="modal-title">用户管理</div>
        {error && <div className="error">{error}</div>}
        <table className="table">
          <thead><tr><th>用户名</th><th>角色</th><th></th></tr></thead>
          <tbody>
            {users.map((u) => (
              <tr key={u.id}><td>{u.username}</td><td>{u.role}</td>
                <td><button className="mini" onClick={() => remove(u)}>×</button></td></tr>
            ))}
            {users.length === 0 && <tr><td colSpan={3} className="empty">暂无用户</td></tr>}
          </tbody>
        </table>
        <div className="add-row">
          <input className="input" style={{ width: 100 }} placeholder="用户名" value={name} onChange={(e) => setName(e.target.value)} />
          <input className="input" style={{ width: 100 }} type="password" placeholder="密码" value={pass} onChange={(e) => setPass(e.target.value)} />
          <select className="input" value={role} onChange={(e) => setRole(e.target.value)}>
            <option value="admin">admin</option><option value="engineer">engineer</option><option value="viewer">viewer</option>
          </select>
          <button className="btn primary" onClick={add}>添加</button>
        </div>
        <div className="modal-actions"><button className="btn" onClick={props.onClose}>关闭</button></div>
      </div>
    </div>
  );
}
