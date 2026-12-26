/**
 * @file PageHistoryUtils.cpp
 * @brief PageHistoryUtils の実装
*/

#include "PageHistoryUtils.h"

namespace game::utils {

int CompletePageHistory(std::vector<std::string>& pathHistory,
                        const std::string& goal) {
  if (pathHistory.empty() || pathHistory.back() != goal) {
    pathHistory.push_back(goal);
  }
  return static_cast<int>(pathHistory.size() - 1);
}

std::optional<std::string>
ConsumePreviousPage(std::vector<std::string>& pathHistory) {
  if (pathHistory.size() < 2) {
    return std::nullopt;
  }

  const std::string previousPage = pathHistory[pathHistory.size() - 2];
  pathHistory.resize(pathHistory.size() - 2);
  return previousPage;
}

int RecordPageArrival(std::vector<std::string>& history,
                      std::vector<ArticleVisit>& route, const std::string& page,
                      std::optional<int>& pendingReturnPenalty, bool restoring) {
  const auto penalty = pendingReturnPenalty;
  pendingReturnPenalty.reset();
  // 初回ロードの再試行だけは、まだ開始記事が記録されていない。
  if (restoring && !history.empty()) {
    return 0;
  }
  if (penalty) {
    ConsumePreviousPage(history);
  }
  history.push_back(page);
  route.push_back({page, penalty.has_value()});
  return penalty.value_or(0);
}

} // namespace game::utils
