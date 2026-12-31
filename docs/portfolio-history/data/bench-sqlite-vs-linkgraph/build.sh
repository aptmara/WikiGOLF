#!/bin/bash
# 使い方: build.sh <worktreeのパス> <作業ディレクトリ(extract.sh で展開済み)>
# 旧: g++ -O2 / sqlite3.c は gcc -O2（CMake の追加定義なし＝SQLITE_THREADSAFE 等は既定値）
# 新: g++ -O2 / zstd 展開部は CMake と同じ ZSTD_DISABLE_ASM ZSTD_LEGACY_SUPPORT=0
set -e
REPO="$1"; W="$2"; HERE="$(cd "$(dirname "$0")" && pwd)"
CXX="g++ -std=c++20 -O2 -static -pthread -finput-charset=UTF-8 -w"
SYS=src/game/systems

# --- 旧 ---
cd "$W/old"
[ -f sqlite3.o ] || gcc -O2 -w -c src/thirdparty/sqlite3/sqlite3.c -o sqlite3.o
$CXX -DBENCH_OLD -include unordered_set \
  -I$SYS -Isrc/thirdparty/sqlite3 \
  "$HERE/bench_main.cpp" $SYS/WikiShortestPath.cpp $SYS/WikiShortestPathDistances.cpp \
  $SYS/WikiShortestPathPopular.cpp $SYS/WikiShortestPathSearch.cpp sqlite3.o \
  -o "$W/bench_old.exe" -lpsapi

# --- 旧々(NOCASE版) ---
cd "$W/oldnc"
cp "$W/old/sqlite3.o" sqlite3.o
$CXX -DBENCH_OLD -include unordered_set \
  -I$SYS -Isrc/thirdparty/sqlite3 \
  "$HERE/bench_main.cpp" $SYS/WikiShortestPath.cpp $SYS/WikiShortestPathDistances.cpp \
  $SYS/WikiShortestPathPopular.cpp $SYS/WikiShortestPathSearch.cpp sqlite3.o \
  -o "$W/bench_oldnc.exe" -lpsapi

# --- 新 ---
cd "$W/new"
# shim: MinGW に compressapi(LZMS)が無いので、旧形式(LZMS)の展開部分だけを無効化する。
# 現行の .linkgraph は zstd(codec 3)なので、この分岐は実行されない。他は改変しない。
python -I - <<'PY'
import re
p="src/game/systems/WikiLinkGraph.cpp"
s=open(p,encoding="utf-8").read()
s=s.replace("#include <compressapi.h>\n","").replace('#pragma comment(lib, "Cabinet.lib")\n',"")
a=s.index("    DECOMPRESSOR_HANDLE handle = nullptr;")
b=s.index("    CloseDecompressor(handle);\n")+len("    CloseDecompressor(handle);\n")
s=s[:a]+"    ok = false; // shim: LZMS はこのビルドでは使わない\n"+s[b:]
open(p,"w",encoding="utf-8",newline="\n").write(s)
PY
Z="$REPO/libs/zstd-1.5.7"
if [ ! -f zstd.a ]; then
  for f in common/debug common/entropy_common common/error_private common/fse_decompress common/xxhash \
           common/zstd_common decompress/huf_decompress decompress/zstd_ddict decompress/zstd_decompress \
           decompress/zstd_decompress_block; do
    gcc -O2 -w -DZSTD_DISABLE_ASM -DZSTD_LEGACY_SUPPORT=0 -I$Z -c "$Z/$f.c" -o "$(basename $f).o"
  done
  ar rcs zstd.a *.o
fi
$CXX -DBENCH_NEW -I$SYS -I$Z \
  "$HERE/bench_main.cpp" $SYS/WikiShortestPath.cpp $SYS/WikiShortestPathDistances.cpp \
  $SYS/WikiShortestPathPopular.cpp $SYS/WikiShortestPathSearch.cpp $SYS/WikiLinkGraph.cpp zstd.a \
  -o "$W/bench_new.exe" -lpsapi
echo built
