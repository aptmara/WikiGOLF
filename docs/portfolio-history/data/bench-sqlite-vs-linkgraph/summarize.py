"""results/*.jsonl を集計して results/tables.md に表を書く。
使い方: python -I summarize.py
各条件: コールド = 各プロセスの 1 回目(OS キャッシュ破棄直後)、ウォーム = 同プロセスの 2 回目以降。
"""
import json, os, statistics, glob

HERE = os.path.dirname(os.path.abspath(__file__))
R = os.path.join(HERE, 'results')


def load(name):
    p = os.path.join(R, name + '.jsonl')
    if not os.path.exists(p):
        return []
    return [json.loads(l) for l in open(p, encoding='utf-8')]


def split(rec):
    cold, warm, kill, cut, mem = [], [], False, False, 0.0
    for run in rec['runs']:
        reps = run['reps']
        if reps:
            cold.append(reps[0]['ms'])
            warm += [x['ms'] for x in reps[1:]]
        if run.get('killed'):
            kill = True
        if run.get('stop'):
            cut = True
        if run.get('mem'):
            mem = max(mem, run['mem']['peak_ws_mb'])
    return cold, warm, kill, cut, mem


def st(v):
    if not v:
        return '-'
    return '%s / %s / %s' % (f(min(v)), f(statistics.median(v)), f(max(v)))


def f(x):
    if x >= 1000:
        return '%.2f s' % (x / 1000)
    if x >= 100:
        return '%.0f ms' % x
    if x >= 10:
        return '%.1f ms' % x
    return '%.2f ms' % x


def med(v):
    return statistics.median(v) if v else None


def ratio(a, b):
    if a is None or b is None or b == 0:
        return '-'
    r = a / b
    if r < 1:  # 新のほうが遅い
        r = 1 / r
        return '新が%.0f倍遅い' % r if r >= 10 else '新が%.1f倍遅い' % r
    return '%.0f倍' % r if r >= 10 else '%.1f倍' % r


def pair_table(group, title_fn=None):
    recs = load(group)
    cases = {}
    for r in recs:
        cases.setdefault(r['case'], {})[r['side']] = r
    rows = []
    for c, d in cases.items():
        o = split(d['old']) if 'old' in d else ([], [], False, False, 0)
        n = split(d['new']) if 'new' in d else ([], [], False, False, 0)
        flag = ''
        if o[2]:
            flag += ' (旧: 打ち切り)'
        if o[3]:
            flag += ' (旧: 反復を途中で打ち切り n=%d)' % len(o[1])
        rows.append((c, o, n, flag))
    out = ['| 条件 | 旧 コールド | 旧 ウォーム | 新 コールド | 新 ウォーム | 倍率(コールド) | 倍率(ウォーム) |',
           '|---|---|---|---|---|---|---|']
    for c, o, n, flag in rows:
        out.append('| %s%s | %s | %s | %s | %s | %s | %s |' % (
            c, flag, st(o[0]), st(o[1]), st(n[0]), st(n[1]),
            ratio(med(o[0]), med(n[0])), ratio(med(o[1]), med(n[1]))))
    return '\n'.join(out), rows


def main():
    parts = []
    # init
    recs = load('init')
    out = ['| 条件 | 旧 コールド | 旧 ウォーム | 新 コールド | 新 ウォーム | 倍率(コールド) | 倍率(ウォーム) | 作業セット(ピーク) 旧 / 新 |',
           '|---|---|---|---|---|---|---|---|']
    cases = {}
    for r in recs:
        cases.setdefault(r['case'], {})[r['side']] = r
    for c, d in cases.items():
        o, n = split(d['old']), split(d['new'])
        out.append('| %s | %s | %s | %s | %s | %s | %s | %.0f MB / %.0f MB |' % (
            c, st(o[0]), st(o[1]), st(n[0]), st(n[1]), ratio(med(o[0]), med(n[0])), ratio(med(o[1]), med(n[1])),
            o[4], n[4]))
    parts.append('## init\n(min / 中央値 / max)\n\n' + '\n'.join(out))
    for g in ('resolve', 'dist', 'seq', 'path', 'pathc'):
        if g == 'pathc':
            continue
        t, rows = pair_table(g)
        parts.append('## %s\n(min / 中央値 / max)\n\n%s' % (g, t))
    # pathc (新のみ)
    recs = load('path')
    out = ['| 条件 | 新 手数表キャッシュ済み コールド | 新 キャッシュ済み ウォーム |', '|---|---|---|']
    for r in recs:
        if r['case'].startswith('pathc'):
            c, w, _, _, _ = split(r)
            out.append('| %s | %s | %s |' % (r['case'], st(c), st(w)))
    parts.append('## pathc (新のみ)\n\n' + '\n'.join(out))
    # nocase (参考: 5fdcbe6^ の COLLATE NOCASE 版)
    nc = load('nocase')
    base = {}
    for g in ('resolve', 'dist'):
        for r in load(g):
            base[(r['case'], r['side'])] = split(r)
    out = ['| 条件 | 旧々(NOCASE) コールド | 旧々 ウォーム | 旧(完全一致) コールド | 旧 ウォーム | 新 コールド | 新 ウォーム | 旧々/旧(ウォーム) | 旧々/新(ウォーム) |',
           '|---|---|---|---|---|---|---|---|---|']
    for r in nc:
        a = split(r)
        o = base.get((r['case'], 'old'), ([], [], 0, 0, 0))
        n = base.get((r['case'], 'new'), ([], [], 0, 0, 0))
        out.append('| %s | %s | %s | %s | %s | %s | %s | %s | %s |' % (
            r['case'], st(a[0]), st(a[1]), st(o[0]), st(o[1]), st(n[0]), st(n[1]),
            ratio(med(a[1]), med(o[1])), ratio(med(a[1]), med(n[1]))))
    parts.append('## nocase (参考: 5fdcbe6^)\n\n' + '\n'.join(out))
    # count
    recs = load('count')
    out = ['| 条件 | statement数 | 行数 | 読んだ辺の数(フィルタ前) | SQL時間(trace) | 計測時の経過時間 |', '|---|---|---|---|---|---|']
    for r in recs:
        run = r['runs'][0]
        if not run['reps']:
            out.append('| %s | (測れず: %s) | | | | |' % (r['case'], 'killed' if run['killed'] else '-'))
            continue
        x = run['reps'][-1]
        kv = x['kv']
        if 'd2_ms' in kv:
            continue
        out.append('| %s | %s | %s | %s | %s ms | %s |' % (
            r['case'], kv.get('stmts'), kv.get('rows'), kv.get('edges'), kv.get('sql_ms'), f(x['ms'])))
    parts.append('## count (旧のみ)\n\n' + '\n'.join(out))
    with open(os.path.join(R, 'tables.md'), 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n\n'.join(parts) + '\n')
    print('written', os.path.join(R, 'tables.md'))


main()
