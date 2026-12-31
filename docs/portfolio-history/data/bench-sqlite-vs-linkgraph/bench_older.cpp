// bench_main.cpp を、さらに古い版（5ab1892 = 7e0d3dd^ 以前）に合わせて最小限に調整したもの。
// 変更点（bench_main.cpp との差）:
//   1. ContentFilter が無い版では -DNO_CONTENT_FILTER で include / 読み込みを外す
//   2. ClearProcessCaches() が無い版では -DNO_CLEAR_CACHES で呼ばない（その版にはプロセス内キャッシュ自体が無い）
//   3. FetchPageIdsBatch が無い版(b5759cb より前)では -DNO_BATCH で、resolve を 1 件ずつの FetchPageId にする
//      （その版の ComputeDistancesToTarget が実際にやっていることと同じ）
//   4. mode eval を追加: 開始記事のリンク先 1 件ごとに FindShortestPath(title, goal, maxDepth) を呼ぶ
//      （e68dbb7 の WikiPageLoader が candidates に対してやっていたループ）。進捗を PROG2 行で出す
//   5. --count のとき 10 秒ごとに PROG 行でカウンタを出す（打ち切りで殺されても、その時点の値が残る）
//   6. ゴールの解決は ResolvePageId ではなく非公開の FetchPageId を直接呼ぶ（ResolvePageId は FetchPageId を呼ぶだけ。版によっては ResolvePageId 自体が無い）
// ソース本体(WikiShortestPath*)は改変しない。
//
//   bench <mode> <DBまたはリンクグラフのパス> [引数...] [--count]
//   mode:
//     init     <popular 0|1> <reps>                 Initialize() の時間（毎回開き直す）
//     resolve  <startファイル> <reps>               開始記事のリンク先タイトル全部をIDに解決する時間
//     dist     <startファイル> <ゴールtitle> <maxDepth> <reps>  ComputeDistancesToTarget（毎回キャッシュ破棄）
//     seq      <startファイル> <ゴールtitle> <reps> ゲームと同じ順で maxDepth=2 → 4 を続けて呼ぶ（キャッシュ破棄は毎rep頭だけ）
//     path     <開始title> <ゴールtitle> <reps>      FindShortestPath(maxDepth=4)。毎回キャッシュ破棄
//     pathc    同上。キャッシュを消さない
//   --count: 旧版のみ。SQLite の statement 数・行数・読んだ辺の数を外側(sqlite3_trace_v2)から数える。
//            計測時間に影響するので時間の本計測には付けない。
//
// 出力(TSV, 1行1rep, 即flush):  REP <mode> <args> <rep番号> <ms> <追加情報...>
// 終了時: MEM peak_working_set_MB peak_pagefile_MB
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifdef BENCH_OLD
#include <sqlite3.h>
#endif
#include <thread>

#include <windows.h>
#include <psapi.h>

// 非公開メンバ(旧: FetchPageIdsBatch、新: FindArticle)を直接測るためだけの措置
#define private public
#include "WikiShortestPath.h"
#undef private
#ifdef BENCH_NEW
#include "WikiLinkGraph.h"
#endif
#ifndef NO_CONTENT_FILTER
#include "ContentFilter.h"
#endif

using namespace game::systems;
using Clock = std::chrono::steady_clock;
static double msSince(Clock::time_point s) {
  return std::chrono::duration<double, std::milli>(Clock::now() - s).count();
}

static bool g_count = false;
#ifdef BENCH_OLD
static std::atomic<unsigned long long> g_stmts{0}, g_rows{0}, g_edges{0}, g_sqlNs{0};
static void ResetCounters() { g_stmts = g_rows = g_edges = g_sqlNs = 0; }
static int TraceCb(unsigned type, void *, void *p, void *x) {
  if (type == SQLITE_TRACE_STMT) {
    ++g_stmts;
  } else if (type == SQLITE_TRACE_ROW) {
    ++g_rows;
    sqlite3_stmt *s = static_cast<sqlite3_stmt *>(p);
    if (sqlite3_column_count(s) == 2 && sqlite3_column_type(s, 1) == SQLITE_TEXT) {
      const char *t = reinterpret_cast<const char *>(sqlite3_column_text(s, 1));
      if (t && *t) {
        unsigned long long n = 1;
        for (; *t; ++t) n += (*t == '|');
        g_edges += n; // links テーブルの outgoing/incoming_links 1行ぶんのリンク数(フィルタ前)
      }
    }
  } else if (type == SQLITE_TRACE_PROFILE) {
    g_sqlNs += static_cast<unsigned long long>(*static_cast<sqlite3_int64 *>(x));
  }
  return 0;
}
static int HookInit(sqlite3 *db, char **, const sqlite3_api_routines *) {
  sqlite3_trace_v2(db, SQLITE_TRACE_STMT | SQLITE_TRACE_ROW | SQLITE_TRACE_PROFILE, TraceCb, nullptr);
  return SQLITE_OK;
}
static std::string CounterStr() {
  char b[200];
  std::snprintf(b, sizeof b, "\tstmts=%llu\trows=%llu\tedges=%llu\tsql_ms=%.1f", g_stmts.load(), g_rows.load(),
                g_edges.load(), g_sqlNs.load() / 1e6);
  return b;
}
#else
static void ResetCounters() {}
static std::string CounterStr() { return ""; }
#endif

static std::vector<std::string> ReadLines(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::vector<std::string> v;
  std::string l;
  while (std::getline(f, l)) {
    if (!l.empty() && l.back() == '\r') l.pop_back();
    v.push_back(l);
  }
  return v;
}

// Windows の argv は ANSI なので、日本語タイトルは "#番号" で BENCH_TITLES(UTF-8, 1行1タイトル)から引く
static std::string T(const std::string &s) {
  if (s.empty() || s[0] != '#') return s;
  const char *p = std::getenv("BENCH_TITLES");
  auto v = ReadLines(p ? p : "titles.txt");
  return v.at(static_cast<size_t>(std::atoi(s.c_str() + 1)));
}

static void Rep(const char *mode, const std::string &args, int i, double ms, const std::string &extra) {
  std::printf("REP\t%s\t%s\t%d\t%.2f\t%s\n", mode, args.c_str(), i, ms, extra.c_str());
  std::fflush(stdout);
}

static void PrintMem() {
  PROCESS_MEMORY_COUNTERS_EX m{};
  m.cb = sizeof m;
  GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&m), sizeof m);
  std::printf("MEM\t%.1f\t%.1f\n", m.PeakWorkingSetSize / 1048576.0, m.PeakPagefileUsage / 1048576.0);
  std::fflush(stdout);
}

int main(int argc, char **argv) {
  std::vector<std::string> a;
  for (int i = 1; i < argc; ++i) {
    if (std::string(argv[i]) == "--count") g_count = true;
    else a.push_back(argv[i]);
  }
  if (a.size() < 3) { std::fprintf(stderr, "usage\n"); return 2; }
#ifdef BENCH_OLD
  if (g_count) {
    sqlite3_auto_extension(reinterpret_cast<void (*)()>(HookInit));
    std::thread([] {
      auto t0 = Clock::now();
      for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(10));
        std::printf("PROG\t%.0f\t%s\n", msSince(t0), CounterStr().c_str());
        std::fflush(stdout);
      }
    }).detach();
  }
#endif
  const std::string mode = a[0], dbPath = a[1];
  // ゲームは起動時に content_filter.tsv を読む。旧/新とも同じファイルを使う
#ifndef NO_CONTENT_FILTER
  const char *cf = std::getenv("BENCH_CONTENT_FILTER");
  if (cf) ContentFilter::Instance().LoadFromFile(cf);
#endif

  if (mode == "init") {
    const bool popular = a[2] == "1";
    const int reps = std::atoi(a[3].c_str());
    for (int i = 1; i <= reps; ++i) {
#if defined(BENCH_NEW)
      WikiShortestPath::ClearProcessCaches();
      WikiLinkGraph::ReleaseShared();
#endif
      ResetCounters();
      auto sp = std::make_unique<WikiShortestPath>();
      auto t = Clock::now();
      bool ok = sp->Initialize(dbPath, popular);
      double ms = msSince(t);
#ifdef BENCH_OLD
      size_t pop = sp->m_popularPageIds.size();
#else
      size_t pop = sp->m_popularArticles.size();
#endif
      Rep("init", std::string("popular=") + a[2], i, ms,
          "ok=" + std::to_string(ok) + "\tpopular_count=" + std::to_string(pop) + CounterStr());
      sp.reset();
    }
    PrintMem();
    return 0;
  }

  WikiShortestPath sp;
  auto tInit = Clock::now();
  if (!sp.Initialize(dbPath, false)) { std::printf("INITFAIL\n"); return 1; }
  std::printf("INIT\t%.2f\n", msSince(tInit));
  std::fflush(stdout);

  if (mode == "resolve") {
    auto lines = ReadLines(a[2].c_str());
    std::vector<std::string> titles(lines.begin() + 1, lines.end());
    const int reps = std::atoi(a[3].c_str());
    // ComputeDistancesToTarget と同じ前処理(空白→_、重複排除)をしてから解決だけを測る
    std::vector<std::string> uniq;
    std::unordered_set<std::string> seen;
    for (auto t : titles) {
      std::replace(t.begin(), t.end(), ' ', '_');
      if (seen.insert(t).second) uniq.push_back(t);
    }
    for (int i = 1; i <= reps; ++i) {
      ResetCounters();
      auto t = Clock::now();
      size_t found = 0;
#ifdef BENCH_OLD
#ifdef NO_BATCH
      for (const auto &u : uniq) found += (sp.FetchPageId(u) >= 0);
#else
      found = sp.FetchPageIdsBatch(uniq).size();
#endif
#else
      for (const auto &u : uniq) found += (sp.FindArticle(u) != WikiLinkGraph::kInvalid);
#endif
      double ms = msSince(t);
      Rep("resolve", a[2], i, ms,
          "titles=" + std::to_string(uniq.size()) + "\tfound=" + std::to_string(found) + CounterStr());
    }
  } else if (mode == "dist" || mode == "seq") {
    auto lines = ReadLines(a[2].c_str());
    std::vector<std::string> titles(lines.begin() + 1, lines.end());
    const int goalId = sp.FetchPageId(T(a[3]));
    if (goalId < 0) { std::printf("GOALFAIL\n"); return 1; }
    const bool seq = mode == "seq";
    const int depth = seq ? 0 : std::atoi(a[4].c_str());
    const int reps = std::atoi(a[seq ? 4 : 5].c_str());
    double total = 0;
    for (int i = 1; i <= reps; ++i) {
#ifndef NO_CLEAR_CACHES
      WikiShortestPath::ClearProcessCaches();
#endif
      ResetCounters();
      if (!seq) {
        auto t = Clock::now();
        auto d = sp.ComputeDistancesToTarget(titles, goalId, depth);
        double ms = msSince(t);
        total += ms;
        Rep(mode.c_str(), a[2] + "|" + a[3] + "|d" + a[4], i, ms,
            "sources=" + std::to_string(titles.size()) + "\tresolved=" + std::to_string(d.size()) + CounterStr());
      } else {
        auto t = Clock::now();
        auto d2 = sp.ComputeDistancesToTarget(titles, goalId, 2);
        double ms2 = msSince(t);
        std::string c2 = CounterStr();
        auto t4 = Clock::now();
        auto d4 = sp.ComputeDistancesToTarget(titles, goalId, 4);
        double ms4 = msSince(t4);
        total += ms2 + ms4;
        Rep(mode.c_str(), a[2] + "|" + a[3], i, ms2 + ms4,
            "d2_ms=" + std::to_string(ms2) + "\td2_resolved=" + std::to_string(d2.size()) +
                "\td4_ms=" + std::to_string(ms4) + "\td4_resolved=" + std::to_string(d4.size()) + c2 + CounterStr());
      }
      if (total > 300000 && i < reps) { std::printf("STOP\treps_cut_after=%d\n", i); break; }
    }
  } else if (mode == "eval") {
    // e68dbb7 の WikiPageLoader と同じ: 開始記事のリンク先 1 件ごとに FindShortestPath(title, goal, maxDepth, false)
    //   eval <startファイル> <ゴールtitle> <maxDepth> <reps> [limitN]
    auto lines = ReadLines(a[2].c_str());
    std::vector<std::string> titles(lines.begin() + 1, lines.end());
    const int goalId = sp.FetchPageId(T(a[3]));
    if (goalId < 0) { std::printf("GOALFAIL\n"); return 1; }
    const int depth = std::atoi(a[4].c_str());
    const int reps = std::atoi(a[5].c_str());
    const size_t limitN = a.size() > 6 ? static_cast<size_t>(std::atoi(a[6].c_str())) : titles.size();
    for (int i = 1; i <= reps; ++i) {
      ResetCounters();
      auto t = Clock::now();
      size_t ok = 0, done = 0;
      for (const auto &title : titles) {
        if (done >= limitN) break;
        auto r = sp.FindShortestPath(title, goalId, depth, false);
        ok += r.success ? 1 : 0;
        ++done;
        if (done % 25 == 0) {
          std::printf("PROG2\t%zu\t%.0f\t%zu\n", done, msSince(t), ok);
          std::fflush(stdout);
        }
      }
      double ms = msSince(t);
      Rep("eval", a[2] + "|" + a[3] + "|d" + a[4], i, ms,
          "sources=" + std::to_string(done) + "\tfound=" + std::to_string(ok) + CounterStr());
    }
  } else if (mode == "path" || mode == "pathc") {
    // path: 毎回 ClearProcessCaches() してから測る（新は毎回ゴールの手数表を作り直す）。pathc: 消さない（2回目以降は表引きだけ）
    const bool clearEachRep = mode == "path";
    const int goalId = sp.FetchPageId(T(a[3]));
    if (goalId < 0) { std::printf("GOALFAIL\n"); return 1; }
    const int reps = std::atoi(a[4].c_str());
    double total = 0;
    for (int i = 1; i <= reps; ++i) {
#ifndef NO_CLEAR_CACHES
      if (clearEachRep) WikiShortestPath::ClearProcessCaches();
#endif
      ResetCounters();
      auto t = Clock::now();
      auto r = sp.FindShortestPath(T(a[2]), goalId, 4, false);
      double ms = msSince(t);
      total += ms;
      Rep(mode.c_str(), a[2] + "|" + a[3], i, ms,
          "success=" + std::to_string(r.success) + "\tdegrees=" + std::to_string(r.degrees) + CounterStr());
      if (total > 300000 && i < reps) { std::printf("STOP\treps_cut_after=%d\n", i); break; }
    }
  }
  PrintMem();
  return 0;
}
