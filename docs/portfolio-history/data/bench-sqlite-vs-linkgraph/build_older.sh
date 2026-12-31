#!/bin/bash
# 使い方: build_older.sh <作業ディレクトリ(extract_older.sh 済み)>
# g++ -std=c++20 -O2 -static -pthread（先行調査 build.sh と同じ）。sqlite3.c は gcc -O2・追加定義なし。
# sqlite3.c は 4 版とも同一（git blob 6e6dc8a）なので 1 回だけビルドして使い回す。
set -e
W="$1"; HERE="$(cd "$(dirname "$0")" && pwd)"
CXX="g++ -std=c++20 -O2 -static -pthread -finput-charset=UTF-8 -w"
SYS=src/game/systems
[ -f "$W/sqlite3.o" ] || gcc -O2 -w -c "$W/v5ab/src/thirdparty/sqlite3/sqlite3.c" -o "$W/sqlite3.o"
build() { # <dir> <追加マクロ...>
  local d="$1"; shift
  ( cd "$W/$d" && $CXX -DBENCH_OLD -DNO_CONTENT_FILTER -DNO_CLEAR_CACHES "$@" -include unordered_set \
      -I$SYS -Isrc/thirdparty/sqlite3 "$HERE/bench_older.cpp" $SYS/WikiShortestPath.cpp "$W/sqlite3.o" \
      -o "$W/bench_$d.exe" -lpsapi )
}
build v5ab                  # FetchPageIdsBatch あり（NOCASE の IN 句）
build vb2ae -DNO_BATCH      # 1 件ずつ FetchPageId
build ve986 -DNO_BATCH
build ve68  -DNO_BATCH
echo built
