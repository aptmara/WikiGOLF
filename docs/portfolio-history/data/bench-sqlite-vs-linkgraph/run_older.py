"""bench_<版>.exe を条件ごとに別プロセスで走らせ、結果を results_older/*.jsonl に書く（run_all.py の古い版向け）。

使い方:
  python -I run_older.py <作業ディレクトリ(bw_older)> <purge.exeのあるディレクトリ(bw)> <旧DB> <inputs> <group>...
  group: A_init A_resolve A_dist A_seq A_path A_count B_resolve B_dist B_seq E_dist6 F_eval
コールド: 各プロセスの直前に purge.exe で DB の OS キャッシュを捨てる。1 回目の反復=コールド、2 回目以降=ウォーム。
1 プロセスの実時間が CAP 秒(既定 1800 = 30 分)を超えたら殺し、「打ち切り」として記録する。
--count 付きの条件は、PROG 行（10 秒ごとのカウンタ）の最後の値も記録する。
反復の途中打ち切りは bench 側にある（合計 300 s 超なら次の反復に入らない）。
"""
import json, os, subprocess, sys, threading, time

W, PURGE_DIR, DB, IN = sys.argv[1:5]
GROUPS = sys.argv[5:]
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, os.environ.get('BENCH_OUT', 'results_older'))
os.makedirs(OUT, exist_ok=True)
CAP = 1800
env = dict(os.environ)
env['BENCH_TITLES'] = os.path.join(IN, 'titles.txt')

GOALS = {'日本': 0, '東京都': 1, '富士山': 2}   # titles.txt のインデックス
STARTS = {0: '東京都', 1: '織田信長', 2: 'アルベルト・アインシュタイン', 3: '統計学', 4: 'ジャパン'}


def run(exe, args):
    p = subprocess.Popen([os.path.join(W, exe)] + args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         env=env, text=True, encoding='utf-8', errors='replace')
    lines = []

    def rd():
        for l in p.stdout:
            lines.append(l.rstrip('\n'))
    t = threading.Thread(target=rd, daemon=True)
    t.start()
    t0 = time.time()
    killed = False
    while t.is_alive():
        t.join(1.0)
        if time.time() - t0 > CAP and t.is_alive():
            p.kill()
            killed = True
            break
    t.join(5)
    p.wait()
    return lines, killed, time.time() - t0


def parse(lines):
    reps, mem, init, stop, prog, prog2 = [], None, None, None, None, None
    for l in lines:
        f = l.split('\t')
        if f[0] == 'REP':
            kv = {}
            for x in f[6:]:
                if '=' in x:
                    k, v = x.split('=', 1)
                    kv[k] = v
            reps.append({'i': int(f[3]), 'ms': float(f[4]), 'kv': kv})
        elif f[0] == 'MEM':
            mem = {'peak_ws_mb': float(f[1]), 'peak_pf_mb': float(f[2])}
        elif f[0] == 'INIT':
            init = float(f[1])
        elif f[0] == 'STOP':
            stop = f[1]
        elif f[0] == 'PROG':
            prog = {'elapsed_ms': float(f[1]), 'counters': f[2:]}
        elif f[0] == 'PROG2':
            prog2 = {'done': int(f[1]), 'elapsed_ms': float(f[2]), 'ok': int(f[3])}
    return reps, mem, init, stop, prog, prog2


def purge():
    subprocess.run([os.path.join(PURGE_DIR, 'purge.exe'), DB], capture_output=True)
    time.sleep(1)


def case(group, name, exe, mode_args, ncold, extra=None, reps=4):
    runs = []
    for c in range(ncold):
        purge()
        lines, killed, wall = run(exe, [mode_args[0], DB] + mode_args[1:] + [str(reps)] + (extra or []))
        r, mem, init, stop, prog, prog2 = parse(lines)
        runs.append({'cold_run': c, 'reps': r, 'mem': mem, 'init_ms': init, 'killed': killed, 'stop': stop,
                     'last_prog': prog, 'last_prog2': prog2, 'wall_s': wall, 'raw_tail': lines[-3:]})
        if killed:
            break
    rec = {'case': name, 'exe': exe, 'runs': runs}
    with open(os.path.join(OUT, group + '.jsonl'), 'a', encoding='utf-8') as f:
        f.write(json.dumps(rec, ensure_ascii=False) + '\n')
    s = ' | '.join('run%d: %s%s wall=%.0fs' % (r['cold_run'], ','.join('%.1f' % x['ms'] for x in r['reps']),
                                            ' KILLED' if r['killed'] else '', r['wall_s']) for r in runs)
    print(group, name, s, flush=True)


def sf(i):
    return os.path.join(IN, 'start_%d.txt' % i)


def goals_of_start0():
    return [('日本', 0), ('東京都', 1), ('富士山', 2)]


for G in GROUPS:
    if G == 'A_init':   # 5ab1892: 初期化
        for pop in ('0', '1'):
            runs = []
            for c in range(3):
                purge()
                lines, killed, wall = run('bench_v5ab.exe', ['init', DB, pop, '4'])
                r, mem, init, stop, prog, prog2 = parse(lines)
                runs.append({'cold_run': c, 'reps': r, 'mem': mem, 'killed': killed, 'wall_s': wall})
            with open(os.path.join(OUT, G + '.jsonl'), 'a', encoding='utf-8') as f:
                f.write(json.dumps({'case': 'init popular=%s' % pop, 'exe': 'bench_v5ab.exe', 'runs': runs}, ensure_ascii=False) + '\n')
            print(G, pop, [[round(x['ms'], 1) for x in r['reps']] for r in runs], flush=True)
    elif G == 'A_resolve':
        for i in STARTS:
            case(G, 'resolve start_%d %s' % (i, STARTS[i]), 'bench_v5ab.exe', ['resolve', sf(i)], 3, reps=4)
    elif G == 'A_dist':
        for gname, gi in goals_of_start0():
            for d in (2, 4):
                case(G, 'dist start_0 東京都 -> %s d%d' % (gname, d), 'bench_v5ab.exe',
                     ['dist', sf(0), '#%d' % gi, str(d)], 1, reps=(3 if d == 2 else 3))
    elif G == 'A_seq':
        for i, gi in ((0, 0), (0, 1), (0, 2)):
            case(G, 'seq start_%d %s -> %s' % (i, STARTS[i], list(GOALS)[gi]), 'bench_v5ab.exe',
                 ['seq', sf(i), '#%d' % gi], 1, reps=3)
    elif G == 'A_path':
        for si, gi in ((0, 0), (0, 2), (1, 1)):
            case(G, 'path %s -> %s' % (STARTS[si], list(GOALS)[gi]), 'bench_v5ab.exe',
                 ['path', '#%d' % (3 + si), '#%d' % gi], 1, reps=4)
    elif G == 'A_count':
        for gname, gi in goals_of_start0():
            for d in (2, 4):
                case(G, 'count dist start_0 東京都 -> %s d%d' % (gname, d), 'bench_v5ab.exe',
                     ['dist', sf(0), '#%d' % gi, str(d)], 1, extra=['--count'], reps=1)
    elif G == 'B_resolve':   # b2ae29d: 1 件ずつの NOCASE 検索
        for i in (0, 4):
            case(G, 'resolve start_%d %s' % (i, STARTS[i]), 'bench_vb2ae.exe', ['resolve', sf(i)], 1, reps=2)
    elif G == 'B_dist':
        for gname, gi in goals_of_start0():
            for d in (2, 4):
                case(G, 'dist start_0 東京都 -> %s d%d' % (gname, d), 'bench_vb2ae.exe',
                     ['dist', sf(0), '#%d' % gi, str(d)], 1, reps=2)
    elif G == 'B_seq':
        case(G, 'seq start_0 東京都 -> 日本', 'bench_vb2ae.exe', ['seq', sf(0), '#0'], 1, reps=2)
    elif G == 'E_dist6':     # e9862f2: maxDepth=6 を 1 回
        for gname, gi in goals_of_start0():
            case(G, 'dist start_0 東京都 -> %s d6' % gname, 'bench_ve986.exe',
                 ['dist', sf(0), '#%d' % gi, '6'], 1, reps=2)
    elif G == 'F_eval':      # e68dbb7: リンク先 1 件ごとに FindShortestPath(maxDepth=6)
        for gname, gi in goals_of_start0():
            case(G, 'eval start_0 東京都 -> %s d6' % gname, 'bench_ve68.exe',
                 ['eval', sf(0), '#%d' % gi, '6'], 1, reps=1)
