import { useSession } from './stores/session';
import Login from './components/Login';
import Workspace from './components/Workspace';

export default function App() {
  const token = useSession((s) => s.token);
  return token ? <Workspace /> : <Login />;
}
