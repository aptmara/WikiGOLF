#!/bin/bash
# さらに古い版の WikiShortestPath.{h,cpp} を git から取り出す（ソースは改変しない。Logger.h だけ shim）。
# 使い方: extract_older.sh <リポジトリ(worktree)のパス> <作業ディレクトリ>
# 取り出す版:  v5ab = 5ab1892 (= 7e0d3dd^)   vb2ae = b2ae29d   ve986 = e9862f2   ve68 = e68dbb7
set -e
REPO="$1"; W="$2"; HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$REPO"
SYS=src/game/systems
ex() { # <rev> <dir名>
  local out="$W/$2"
  mkdir -p "$out/$SYS" "$out/src/core" "$out/src/thirdparty/sqlite3"
  git show "$1:$SYS/WikiShortestPath.h"   > "$out/$SYS/WikiShortestPath.h"
  git show "$1:$SYS/WikiShortestPath.cpp" > "$out/$SYS/WikiShortestPath.cpp"
  git show "$1:src/thirdparty/sqlite3/sqlite3.c" > "$out/src/thirdparty/sqlite3/sqlite3.c"
  git show "$1:src/thirdparty/sqlite3/sqlite3.h" > "$out/src/thirdparty/sqlite3/sqlite3.h"
  cp "$HERE/shim/core/Logger.h" "$out/src/core/Logger.h"
}
ex 5ab1892 v5ab
ex b2ae29d vb2ae
ex e9862f2 ve986
ex e68dbb7 ve68
echo "extracted into $W"
