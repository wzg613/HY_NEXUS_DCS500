import { create } from 'zustand';

interface SessionState {
  base: string;
  username: string;
  role: string;
  token: string;
  setSession: (s: { base: string; username: string; role: string; token: string }) => void;
  clear: () => void;
}

const savedBase = localStorage.getItem('nexus.dcs.base') || 'http://127.0.0.1:8085';
const savedUser = localStorage.getItem('nexus.dcs.user') || 'admin';

export const useSession = create<SessionState>((set) => ({
  base: savedBase,
  username: savedUser,
  role: '',
  token: '',
  setSession: ({ base, username, role, token }) => {
    localStorage.setItem('nexus.dcs.base', base);
    localStorage.setItem('nexus.dcs.user', username);
    set({ base, username, role, token });
  },
  clear: () => set({ token: '', role: '' }),
}));
