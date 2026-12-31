/** @file GraphBench.cpp
 *  @brief 実グラフでの検索と、記事切替時の候補更新の計測。run_graph_bench.py から実行。
 */
#include "game/systems/WikiShortestPath.h"
#include "game/systems/WikiLinkGraph.h"
#include "stage.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <thread>

using game::systems::WikiLinkGraph;
using game::systems::WikiShortestPath;
using Id = std::uint32_t;

static void Check(bool ok) {
  if (!ok) throw std::runtime_error("benchmark result mismatch or missing graph");
}

template<class F> double TimeMs(F fn, int count = 1) {
  const auto start = std::chrono::steady_clock::now();
  for (int i = 0; i < count; ++i) fn();
  return std::chrono::duration<double, std::milli>(
      std::chrono::steady_clock::now() - start).count() / count;
}

/** @brief 計測専用。入リンクを転置して順方向の全距離を独立に計算する。 */
struct Forward {
  std::vector<std::size_t> offsets;
  std::vector<Id> edges;

  void Build(const WikiLinkGraph &g) {
    offsets.assign(g.ArticleCount() + 1, 0);
    for (Id v = 0; v < g.ArticleCount(); ++v)
      g.ForEachIncoming(v, [&](Id u) { ++offsets[u + 1]; });
    std::partial_sum(offsets.begin(), offsets.end(), offsets.begin());
    edges.resize(offsets.back());
    auto cursor = offsets;
    for (Id v = 0; v < g.ArticleCount(); ++v)
      g.ForEachIncoming(v, [&](Id u) { edges[cursor[u]++] = v; });
  }

  int Distance(Id source, Id target) const {
    std::vector<int> hops(offsets.size() - 1, -1);
    std::vector<Id> queue{source};
    hops[source] = 0;
    for (std::size_t i = 0; i < queue.size(); ++i) {
      const auto u = queue[i];
      for (auto j = offsets[u]; j < offsets[u + 1]; ++j) {
        const auto v = edges[j];
        if (hops[v] < 0) {
          hops[v] = hops[u] + 1;
          queue.push_back(v);
        }
      }
    }
    return hops[target];
  }
};

using Candidates = std::vector<HolePlacementCandidate>;

static void Reference(Candidates &list, const Candidates &results) {
  for (const auto &r : results) {
    for (auto &c : list) {
      if (c.originalIndex == r.originalIndex) {
        c.hopsToTarget = r.hopsToTarget;
        c.isPlayable = true;
        break;
      }
    }
  }
}

static void Same(const Candidates &a, const Candidates &b) {
  Check(a.size() == b.size());
  for (std::size_t i = 0; i < a.size(); ++i)
    Check(a[i].originalIndex == b[i].originalIndex &&
          a[i].linkTarget == b[i].linkTarget && a[i].isTarget == b[i].isTarget &&
          a[i].hopsToTarget == b[i].hopsToTarget && a[i].isPlayable == b[i].isPlayable);
}

static void BenchStage(const std::vector<std::string> &titles,
                       const std::unordered_map<std::string, int> &distances) {
  Candidates initial, results;
  for (const auto &title : titles) {
    HolePlacementCandidate c;
    c.originalIndex = initial.size();
    c.linkTarget = title;
    initial.push_back(c);
    if (distances.count(title)) c.hopsToTarget = distances.at(title);
    results.push_back(c);
  }
  WikiPageLoader actual{initial, initial}, old = actual;
  auto reference = [&] {
    Reference(old.m_buildHoleCandidates, results);
    Reference(old.m_buildMapHoleCandidates, results);
  };
  auto current = [&] { actual.ApplyPathEvaluationResults(results); };
  reference();
  current();
  Same(old.m_buildHoleCandidates, actual.m_buildHoleCandidates);
  Same(old.m_buildMapHoleCandidates, actual.m_buildMapHoleCandidates);
  std::vector<double> before, after;
  for (int i = 0; i < 7; ++i) {
    if (i % 2 == 0) before.push_back(TimeMs(reference));
    after.push_back(TimeMs(current));
    if (i % 2 != 0) before.push_back(TimeMs(reference));
  }
  std::sort(before.begin(), before.end());
  std::sort(after.begin(), after.end());
  std::cout << "stage_ms," << titles.size() << ',' << before[3] << ',' << after[3] << std::endl;

  Check(initial.size() >= 4);
  actual = {initial, initial};
  old = actual;
  results = {results.back(), results[1], results.front(), results[1]};
  results.back().hopsToTarget = -1;
  reference();
  current();
  Same(old.m_buildHoleCandidates, actual.m_buildHoleCandidates);
  Same(old.m_buildMapHoleCandidates, actual.m_buildMapHoleCandidates);
  std::reverse(initial.begin(), initial.end());
  actual.m_buildHoleCandidates = initial;
  initial.erase(initial.begin());
  actual.m_buildMapHoleCandidates = initial;
  old = actual;
  results.back().hopsToTarget = 3;
  reference();
  current();
  Same(old.m_buildHoleCandidates, actual.m_buildHoleCandidates);
  Same(old.m_buildMapHoleCandidates, actual.m_buildMapHoleCandidates);
}

int main(int argc, char **argv) {
  Check(argc == 2);
  const std::string path = argv[1];
  std::cout << "threads_reported," << std::thread::hardware_concurrency() << '\n';
  for (int run = 1; run <= 3; ++run) {
    WikiShortestPath::ClearProcessCaches();
    WikiLinkGraph::ReleaseShared();
    WikiShortestPath sp, second;
    auto load = TimeMs([&]{ Check(sp.Initialize(path)); });
    auto reuse = TimeMs([&]{ Check(second.Initialize(path, false)); });
    std::cout << "load_ms," << run << ',' << load << ',' << reuse << std::endl;
  }
  WikiShortestPath sp;
  Check(sp.Initialize(path, false));
  auto g = WikiLinkGraph::Shared(path);
  Forward forward;
  const double build = TimeMs([&]{ forward.Build(*g); });
  std::cout << "transpose_ms,articles,links\n" << build << ',' << g->ArticleCount()
            << ',' << forward.edges.size() << std::endl;
  std::cout << "source,target,hops,forward_reference_ms,reverse_ms,first_ms,cached_ms,batch_ms,links,resolved\n";
  for (const auto &[source, target] : std::vector<std::pair<std::string,std::string>>{
      {"東京都","日本"}, {"日本","東京都"}, {"富士山","寿司"}, {"寿司","富士山"},
      {"源氏物語","サッカー"}, {"サッカー","源氏物語"}}) {
    const auto s = g->FindTitle(source), t = g->FindTitle(target);
    Check(s < g->ArticleCount() && t < g->ArticleCount());
    int hops;
    const double fwd = TimeMs([&]{ hops = forward.Distance(s, t); });
    std::shared_ptr<WikiLinkGraph::Distances> table;
    const double rev = TimeMs([&]{ table = g->ComputeDistances(t, {}, 0); });
    Check(hops >= 1 && hops == table->hops[s]);
    const auto id = static_cast<int>(g->WikiPageId(t));
    WikiShortestPath::ClearProcessCaches();
    game::systems::ShortestPathResult first;
    const double cold = TimeMs([&]{ first = sp.FindShortestPath(source, id, 20, false); });
    Check(first.success && first.degrees == hops && first.path.size() == std::size_t(hops + 1));
    Check(first.path.front() == source && first.path.back() == target);
    for (std::size_t k = 1; k < first.path.size(); ++k) {
      const auto u = g->FromWikiPageId(sp.ResolvePageId(first.path[k - 1]));
      const auto v = g->FromWikiPageId(sp.ResolvePageId(first.path[k]));
      Check(u < g->ArticleCount() && v < g->ArticleCount());
      Check(std::binary_search(forward.edges.begin() + forward.offsets[u],
                               forward.edges.begin() + forward.offsets[u + 1], v));
    }
    const double warm = TimeMs([&]{
      auto r = sp.FindShortestPath(source, id, 20, false);
      Check(r.success && r.path == first.path && r.degrees == hops);
    }, 1000);
    std::vector<std::string> titles;
    for (auto j = forward.offsets[s]; j < forward.offsets[s + 1]; ++j)
      titles.push_back(g->Title(forward.edges[j]));
    const auto distances = sp.ComputeDistancesToTarget(titles, id, 4);
    for (const auto &title : titles) {
      const auto u = g->FindTitle(title);
      Check(u < g->ArticleCount());
      const int d = table->hops[u];
      Check(d <= 4 ? distances.at(title) == d : !distances.count(title));
    }
    const double batch = TimeMs([&]{
      auto result = sp.ComputeDistancesToTarget(titles, id, 4);
      Check(result.size() == distances.size());
    }, 10);
    std::cout << source << ',' << target << ',' << hops << ',' << fwd << ',' << rev
              << ',' << cold << ',' << warm << ',' << batch << ',' << titles.size()
              << ',' << distances.size() << std::endl;
    BenchStage(titles, distances);
  }
}
