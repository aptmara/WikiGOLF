#!/bin/bash
# 旧版(3366763^)と現行版(HEAD)の該当ソースを git から取り出して作業ディレクトリに展開する。
# 使い方: extract.sh <リポジトリ(worktree)のパス> <作業ディレクトリ>
# 旧ソースは改変しない。Logger.h だけは shim/core/Logger.h(何もしないマクロ)に差し替える。
set -e
REPO="$1"; W="$2"; HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$REPO"
SYS=src/game/systems
extract() { # <rev> <dir名>
  local rev="$1" out="$W/$2"
  mkdir -p "$out/$SYS" "$out/src/core" "$out/src/thirdparty/sqlite3"
  for f in WikiShortestPath.h WikiShortestPath.cpp WikiShortestPathDistances.cpp \
           WikiShortestPathInternals.h WikiShortestPathPopular.cpp \
           WikiShortestPathSearch.cpp WikiTitleLookup.h ContentFilter.h DailyChallengeRules.h; do
    # WikiTitleLookup.h は 5fdcbe6 で追加されたので、それ以前の版には無い
    git show "$rev:$SYS/$f" > "$out/$SYS/$f" 2>/dev/null || { [ "$f" = WikiTitleLookup.h ] && rm -f "$out/$SYS/$f" || exit 1; }
  done
  cp "$HERE/shim/core/Logger.h" "$out/src/core/Logger.h"
}
extract 3366763^ old
git show '3366763^:src/thirdparty/sqlite3/sqlite3.c' > "$W/old/src/thirdparty/sqlite3/sqlite3.c"
git show '3366763^:src/thirdparty/sqlite3/sqlite3.h' > "$W/old/src/thirdparty/sqlite3/sqlite3.h"
# 参考: 5fdcbe6(2026-11-06, タイトル検索を COLLATE NOCASE から完全一致に変えた)の1つ前。旧々版
extract '5fdcbe6^' oldnc
cp "$W/old/src/thirdparty/sqlite3/"* "$W/oldnc/src/thirdparty/sqlite3/"
extract HEAD new
git show HEAD:$SYS/WikiLinkGraph.h   > "$W/new/$SYS/WikiLinkGraph.h"
git show HEAD:$SYS/WikiLinkGraph.cpp > "$W/new/$SYS/WikiLinkGraph.cpp"
echo "extracted into $W (HEAD=$(git rev-parse --short HEAD))"
