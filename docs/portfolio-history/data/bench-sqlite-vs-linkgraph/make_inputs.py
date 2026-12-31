"""旧 SQLite から、開始記事ごとの「リンク先タイトル一覧」を書き出す。
使い方: python -I make_inputs.py <旧DB> <出力ディレクトリ>
出力: <dir>/start_<番号>.txt (1行目=開始記事タイトル、2行目以降=リンク先タイトル。空白区切りの表記)、
      <dir>/summary.tsv (番号, タイトル, DB上の出リンク数, 入リンク数, リンク先タイトル数)
旧DBは読み取り専用・immutable で開く。"""
import sqlite3, sys, os
db, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
c = sqlite3.connect('file:' + db + '?mode=ro&immutable=1', uri=True)
STARTS = ['東京都', '織田信長', 'アルベルト・アインシュタイン', '統計学', 'ジャパン']
rows = []
for i, t in enumerate(STARTS):
    r = c.execute("select p.id,l.outgoing_links,l.outgoing_links_count,l.incoming_links_count "
                  "from pages p join links l on l.id=p.id where p.title=?", (t,)).fetchone()
    pid, links, oc, ic = r
    ids = [int(x) for x in links.split('|') if x]
    titles = []
    for k in range(0, len(ids), 500):
        chunk = ids[k:k + 500]
        q = "select id,title from pages where id in (%s)" % ",".join("?" * len(chunk))
        m = dict(c.execute(q, chunk).fetchall())
        titles += [m[x].replace('_', ' ') for x in chunk if x in m]
    with open(os.path.join(out, 'start_%d.txt' % i), 'w', encoding='utf-8', newline='\n') as f:
        f.write(t.replace('_', ' ') + '\n')
        for x in titles: f.write(x + '\n')
    rows.append((i, t, oc, ic, len(ids), len(titles)))
with open(os.path.join(out, 'summary.tsv'), 'w', encoding='utf-8', newline='\n') as f:
    f.write('idx\ttitle\tdb_outgoing_count\tdb_incoming_count\tlink_ids\tlink_titles\n')
    for r in rows: f.write('\t'.join(map(str, r)) + '\n')
print(open(os.path.join(out, 'summary.tsv'), encoding='utf-8').read())
