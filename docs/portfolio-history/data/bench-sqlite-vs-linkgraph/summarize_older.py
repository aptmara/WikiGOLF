"""results_older/*.jsonl を表にする（results_older/tables.md に書く）。min / 中央値 / max は実測値そのまま。"""
import json, os, statistics, glob
HERE = os.path.dirname(os.path.abspath(__file__))
D = os.path.join(HERE, os.environ.get('BENCH_OUT', 'results_older'))


def fmt(ms):
    return '%.2f s' % (ms / 1000) if ms >= 1000 else '%.1f ms' % ms


def mmm(v):
    if not v:
        return '-'
    if len(v) == 1:
        return fmt(v[0])
    return '%s / %s / %s' % (fmt(min(v)), fmt(statistics.median(v)), fmt(max(v)))


out = []
order = ['A_init', 'A_resolve', 'A_dist', 'A_seq', 'A_path', 'A_count', 'B_resolve', 'B_dist', 'B_seq', 'E_dist6', 'F_eval']
for g in order:
    p = os.path.join(D, g + '.jsonl')
    if not os.path.exists(p):
        continue
    out.append('### %s\n' % g)
    out.append('| 条件 | コールド(各回) | ウォーム (min / 中央値 / max, n) | 解決数 / 追加情報 | 打ち切り | 実時間 | ピーク作業セット |')
    out.append('|---|---|---|---|---|---|---|')
    for l in open(p, encoding='utf-8'):
        r = json.loads(l)
        cold = [run['reps'][0]['ms'] for run in r['runs'] if run['reps']]
        warm = [x['ms'] for run in r['runs'] for x in run['reps'][1:]]
        info = set()
        for run in r['runs']:
            for x in run['reps'][:1]:
                kv = x['kv']
                bits = [k + '=' + kv[k] for k in ('sources', 'resolved', 'found', 'titles', 'success', 'degrees', 'd2_resolved', 'd4_resolved', 'd2_ms', 'd4_ms', 'stmts', 'rows', 'edges', 'sql_ms', 'popular_count') if k in kv and not (k in ('stmts', 'rows', 'edges', 'sql_ms') and kv[k] in ('0', '0.0'))]
                info.add(' '.join(bits))
        killed = any(run.get('killed') for run in r['runs'])
        kinfo = ''
        if killed:
            run = [x for x in r['runs'] if x.get('killed')][0]
            kinfo = '30 分超で打ち切り'
            if run.get('last_prog2'):
                kinfo += '（%d 件目まで %.0f s、成功 %d）' % (run['last_prog2']['done'], run['last_prog2']['elapsed_ms'] / 1000, run['last_prog2']['ok'])
            if run.get('last_prog'):
                kinfo += ' カウンタ=' + ' '.join(run['last_prog']['counters'])
        wall = ', '.join('%.0f s' % run['wall_s'] for run in r['runs'] if 'wall_s' in run)
        mems = [run['mem']['peak_ws_mb'] for run in r['runs'] if run.get('mem')]
        out.append('| %s | %s | %s (n=%d) | %s | %s | %s | %s |' % (
            r['case'], ', '.join(fmt(c) for c in cold) or '-', mmm(warm), len(warm), '; '.join(sorted(info)) or '-',
            kinfo or 'なし', wall or '-', ('%.0f MB' % max(mems)) if mems else '-'))
    out.append('')
open(os.path.join(D, 'tables.md'), 'w', encoding='utf-8', newline='\n').write('\n'.join(out) + '\n')
print('\n'.join(out))
