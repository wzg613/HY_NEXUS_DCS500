#!/usr/bin/env python3
"""控制器 72h soak：轮询 state/tasks/vars，记录延迟/任务执行/故障。"""
import argparse, csv, json, time, urllib.request, urllib.error, datetime

def get(base, path):
    t0 = time.time()
    with urllib.request.urlopen(base + path, timeout=5) as r:
        data = json.loads(r.read().decode())
    return data, (time.time() - t0) * 1000

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--base', default='http://192.168.1.5:8099')
    ap.add_argument('--duration-hours', type=float, default=72)
    ap.add_argument('--interval', type=float, default=1.0)
    ap.add_argument('--out', default='soak-controller.csv')
    args = ap.parse_args()
    end = time.time() + args.duration_hours * 3600
    errors = 0
    with open(args.out, 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['ts', 'latency_ms', 'active', 'tasks', 'executions', 'faults', 'paused', 'error'])
        while time.time() < end:
            ts = datetime.datetime.now().isoformat(timespec='seconds')
            try:
                state, lat = get(args.base, '/ctrl/program/state')
                tasks, _ = get(args.base, '/ctrl/tasks')
                rows = tasks.get('tasks', [])
                ex = sum(t.get('executions', 0) for t in rows)
                faults = sum(1 for t in rows if t.get('fault'))
                paused = sum(1 for t in rows if t.get('paused'))
                w.writerow([ts, f'{lat:.1f}', state.get('active'), len(rows), ex, faults, paused, ''])
                errors = 0
            except Exception as e:
                errors += 1
                w.writerow([ts, '', '', '', '', '', '', str(e)])
                if errors >= 30:
                    raise SystemExit('soak aborted: 30 consecutive errors')
            f.flush()
            time.sleep(args.interval)

if __name__ == '__main__':
    main()
