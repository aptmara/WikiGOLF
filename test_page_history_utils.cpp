#include "src/game/systems/AchievementRules.h"
#include "src/game/utils/PageHistoryUtils.h"
#include "src/game/utils/ArticleRoute.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <vector>

int main() {
  {
    std::vector<std::string> history = {"Start"};
    const int hops = game::utils::CompletePageHistory(history, "Goal");
    assert(hops == 1 && history.back() == "Goal");
    assert(game::systems::ShouldUnlockShortestPath(hops, 1));
    const int repeated = game::utils::CompletePageHistory(history, "Goal");
    assert(repeated == 1 && history.size() == 2);
  }
  {
    std::vector<std::string> history = {"Start", "Detour"};
    const int hops = game::utils::CompletePageHistory(history, "Goal");
    assert(hops == 2);
    assert(!game::systems::ShouldUnlockShortestPath(hops, 1));
    assert(game::systems::ShouldUnlockShortestPath(hops, 2));
  }
  {
    std::vector<std::string> history = {"A", "B", "C", "D", "E",
                                        "F", "G", "H", "I", "J"};
    const int hops = game::utils::CompletePageHistory(history, "Goal");
    assert(hops == 10 && game::systems::ShouldUnlockWanderer(hops));
  }
  {
    std::vector<game::utils::ArticleVisit> route = {{"Start", false}};
    game::utils::CompleteArticleRoute(route, "Goal");
    assert(route.size() == 2);
    assert(route.front().title == "Start");
    assert(route.back().title == "Goal");
    game::utils::CompleteArticleRoute(route, "Goal");
    assert(route.size() == 2);
  }
  {
    std::vector<game::utils::ArticleVisit> route = {
        {"A", false}, {"B", false}, {"A", true}, {"C", false}};
    game::utils::CompleteArticleRoute(route, "Goal");
    assert(route.size() == 5);
    assert(route[2].returned);
    assert(route.back().title == "Goal");
  }
  {
    std::vector<std::string> history = {"A"};
    const auto previous = game::utils::ConsumePreviousPage(history);
    assert(!previous.has_value());
    assert(history.size() == 1);
    assert(history[0] == "A");
  }

  {
    std::vector<std::string> history = {"A", "B"};
    const auto previous = game::utils::ConsumePreviousPage(history);
    assert(previous.has_value());
    assert(*previous == "A");
    assert(history.empty());
  }

  {
    std::vector<std::string> history = {"A", "B", "C", "D"};
    const auto previous = game::utils::ConsumePreviousPage(history);
    assert(previous.has_value());
    assert(*previous == "C");
    assert(history.size() == 2);
    assert(history[0] == "A");
    assert(history[1] == "B");
  }

  {
    std::vector<std::string> history = {"Start", "A", "B"};
    const auto previous = game::utils::ConsumePreviousPage(history);
    assert(previous && *previous == "A");
    history.push_back(*previous);
    const int hops = game::utils::CompletePageHistory(history, "Goal");
    assert((history == std::vector<std::string>{"Start", "A", "Goal"}));
    assert(hops == 2 && game::systems::ShouldUnlockShortestPath(hops, 2));
  }

  {
    std::vector<std::string> history;
    std::vector<game::utils::ArticleVisit> route;
    std::optional<int> pending;
    const auto arrive = [&](const std::string& page, bool restoring) {
      return game::utils::RecordPageArrival(history, route, page, pending, restoring);
    };
    assert(arrive("A", true) == 0); // 初回取得失敗後の再試行
    assert(arrive("B", false) == 0);
    assert(arrive("B", true) == 0); // C の取得に失敗し B に復帰
    pending = 1;
    assert(arrive("B", true) == 0); // 戻り先 A も取得失敗
    assert(!pending && (history == std::vector<std::string>{"A", "B"}));
    assert(route.size() == 2 && !route.back().returned);
    pending = 1;
    assert(arrive("A", false) == 1);
    assert(!pending && history.size() == 1 && history.front() == "A");
    assert(route.size() == 3 && route.back().returned);
    assert(arrive("B", false) == 0);
    pending = 0;
    assert(arrive("A", false) == 0);
    assert(history.size() == 1 && route.back().returned && !pending);
  }

  return 0;
}
