"""bench_old.exe / bench_new.exe を条件ごとに別プロセスで走らせ、生の結果を results/*.jsonl に書く。

使い方:
  python -I run_all.py <作業ディレクトリ(bw)> <旧DB> <リンクグラフ> <inputs> <worktree> <group>...
  group: init resolve dist seq path count
コールド: 各条件の前に purge.exe(対象ファイルの OS キャッシュを捨てる)を実行し、新しいプロセスの 1 回目を「コールド」とする。
ウォーム: 同じプロセスの 2 回目以降（その時点で OS キャッシュに載っている）。
コールドの繰り返し数は NCOLD で指定（遅い条件は 1 回だけ）。
1 回の反復が IDLE 秒(既定 600)出力しなければプロセスを殺し、「打ち切り」として記録する。
"""
import json, os, subprocess, sys, threading, time

W, DB, GR, IN, REPO = sys.argv[1:6]
GROUPS = sys.argv[6:]
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'results')
os.makedirs(OUT, exist_ok=True)
IDLE = 600
REPS = 6  # 1 回目=コールド(evict直後) + ウォーム5回
env = dict(os.environ)
env['BENCH_CONTENT_FILTER'] = os.path.join(REPO, 'Assets', 'data', 'content_filter.tsv')
env['BENCH_TITLES'] = os.path.join(IN, 'titles.txt')

# titles.txt のインデックス: 0 日本, 1 東京都, 2 富士山 (ゴール) / 3.. 開始記事 (start_0..4 と対応)
GOALS = {'日本': 0, '東京都': 1, '富士山': 2}
STARTS = {0: '東京都', 1: '織田信長', 2: 'アルベルト・アインシュタイン', 3: '統計学', 4: 'ジャパン'}
PATH_PAIRS = [(0, 0), (0, 2), (1, 0), (1, 1), (2, 1), (2, 2), (3, 0), (3, 1), (4, 2), (4, 1)]  # (start idx, goal idx)


def run(exe, args, timeout_idle=IDLE):
    """プロセスを走らせ、出力行を集める。IDLE 秒出力が無ければ殺す。"""
    p = subprocess.Popen([os.path.join(W, exe)] + args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         env=env, text=True, encoding='utf-8', errors='replace')
    lines, last = [], [time.time()]

    def rd():
        for l in p.stdout:
            lines.append(l.rstrip('\n'))
            last[0] = time.time()
    t = threading.Thread(target=rd, daemon=True)
    t.start()
    killed = False
    while t.is_alive():
        t.join(1.0)
        if time.time() - last[0] > timeout_idle and t.is_alive():
            p.kill()
            killed = True
            break
    t.join(5)
    p.wait()
    return lines, killed


def parse(lines):
    reps, mem, init, stop = [], None, None, None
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
    return reps, mem, init, stop


def evict(path):
    # 対象ファイルを FILE_FLAG_NO_BUFFERING で開き直して OS のキャッシュを捨てる（purge.cpp）。
    # 全体のメモリ圧迫で押し出す方式(evict.cpp)は、何度も触ったページが残って冷えなかったので使わない。
    subprocess.run([os.path.join(W, 'purge.exe'), path], capture_output=True)
    time.sleep(1)


def case(name, side, exe, mode_args, ncold, extra=None, reps=REPS):
    path = DB if side == 'old' else GR
    runs = []
    for c in range(ncold):
        evict(path)
        t0 = time.time()
        lines, killed = run(exe, [mode_args[0], path] + mode_args[1:] + [str(reps)] + (extra or []))
        r, mem, init, stop = parse(lines)
        runs.append({'cold_run': c, 'reps': r, 'mem': mem, 'init_ms': init, 'killed': killed, 'stop': stop,
                     'wall_s': time.time() - t0, 'raw_tail': lines[-3:]})
        if killed:
            break
    rec = {'case': name, 'side': side, 'runs': runs}
    with open(os.path.join(OUT, GROUP_NAME + '.jsonl'), 'a', encoding='utf-8') as f:
        f.write(json.dumps(rec, ensure_ascii=False) + '\n')
    s = ' | '.join('run%d: %s%s' % (r['cold_run'], ','.join('%.1f' % x['ms'] for x in r['reps']),
                                  ' KILLED' if r['killed'] else '') for r in runs)
    print(name, side, s, flush=True)


def start_file(i):
    return os.path.join(IN, 'start_%d.txt' % i)


for GROUP_NAME in GROUPS:
    if GROUP_NAME == 'init':
        for pop in ('0', '1'):
            for side, exe, nc in (('new', 'bench_new.exe', 5), ('old', 'bench_old.exe', 5)):
                path = DB if side == 'old' else GR
                runs = []
                for c in range(nc):
                    evict(path)
                    lines, killed = run(exe, ['init', path, pop, '6'])
                    r, mem, init, stop = parse(lines)
                    runs.append({'cold_run': c, 'reps': r, 'mem': mem, 'killed': killed, 'stop': stop})
                rec = {'case': 'init popular=%s' % pop, 'side': side, 'runs': runs}
                with open(os.path.join(OUT, 'init.jsonl'), 'a', encoding='utf-8') as f:
                    f.write(json.dumps(rec, ensure_ascii=False) + '\n')
                print('init', pop, side, [[round(x['ms'], 1) for x in r['reps']] for r in runs], flush=True)
    elif GROUP_NAME == 'resolve':
        for i in STARTS:
            for side, exe in (('new', 'bench_new.exe'), ('old', 'bench_old.exe')):
                case('resolve start_%d %s' % (i, STARTS[i]), side, exe, ['resolve', start_file(i)], 3)
    elif GROUP_NAME == 'dist':
        for i in STARTS:
            for gname, gi in GOALS.items():
                for d in (2, 4):
                    # 新は速いのでコールド3回、旧は遅いので1回
                    case('dist start_%d %s -> %s d%d' % (i, STARTS[i], gname, d), 'new', 'bench_new.exe',
                         ['dist', start_file(i), '#%d' % gi, str(d)], 3)
                    case('dist start_%d %s -> %s d%d' % (i, STARTS[i], gname, d), 'old', 'bench_old.exe',
                         ['dist', start_file(i), '#%d' % gi, str(d)], 1)
    elif GROUP_NAME == 'seq':
        for i, gi in ((0, 0), (1, 1), (3, 2), (4, 0)):
            case('seq start_%d %s -> %s' % (i, STARTS[i], list(GOALS)[gi]), 'new', 'bench_new.exe',
                 ['seq', start_file(i), '#%d' % gi], 3)
            case('seq start_%d %s -> %s' % (i, STARTS[i], list(GOALS)[gi]), 'old', 'bench_old.exe',
                 ['seq', start_file(i), '#%d' % gi], 1)
    elif GROUP_NAME == 'path':
        for si, gi in PATH_PAIRS:
            for side, exe, nc in (('new', 'bench_new.exe', 3), ('old', 'bench_old.exe', 1)):
                case('path %s -> %s' % (STARTS[si], list(GOALS)[gi]), side, exe,
                     ['path', '#%d' % (3 + si), '#%d' % gi], nc)
            # 新: 手数表がキャッシュ済みのとき(同じゴールで2回目以降)の FindShortestPath
            case('pathc %s -> %s' % (STARTS[si], list(GOALS)[gi]), 'new', 'bench_new.exe',
                 ['pathc', '#%d' % (3 + si), '#%d' % gi], 3)
    elif GROUP_NAME == 'nocase':
        # 参考: 5fdcbe6^ (COLLATE NOCASE 版のタイトル解決)。DB は同じ。旧(3366763^)との差はタイトル解決だけ
        for i in STARTS:
            case('resolve start_%d %s' % (i, STARTS[i]), 'old', 'bench_oldnc.exe', ['resolve', start_file(i)], 1)
        for i, gi in ((0, 0), (3, 2), (4, 0)):
            case('dist start_%d %s -> %s d4' % (i, STARTS[i], list(GOALS)[gi]), 'old', 'bench_oldnc.exe',
                 ['dist', start_file(i), '#%d' % gi, '4'], 1)
    elif GROUP_NAME == 'count':
        # 旧版のみ。statement 数・行数・読んだ辺の数を数える（時間は参考値: 計測フックが入るため）
        for i in STARTS:
            for gname, gi in GOALS.items():
                for d in (2, 4):
                    case('count dist start_%d %s -> %s d%d' % (i, STARTS[i], gname, d), 'old', 'bench_old.exe',
                         ['dist', start_file(i), '#%d' % gi, str(d)], 1, extra=['--count'], reps=2)
        for si, gi in PATH_PAIRS:
            case('count path %s -> %s' % (STARTS[si], list(GOALS)[gi]), 'old', 'bench_old.exe',
                 ['path', '#%d' % (3 + si), '#%d' % gi], 1, extra=['--count'], reps=2)
        for i in STARTS:
            case('count resolve start_%d %s' % (i, STARTS[i]), 'old', 'bench_old.exe',
                 ['resolve', start_file(i)], 1, extra=['--count'], reps=2)
