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

} // namespace game::utils
