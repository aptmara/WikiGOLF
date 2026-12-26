#pragma once
/**
 * @file PageHistoryUtils.h
 * @brief WikiGolf のページ履歴操作ユーティリティです。
*/

#include "ArticleRoute.h"
#include <optional>
#include <string>
#include <vector>

namespace game::utils {

/** @brief ゴール記事を一度だけ記録し、リザルトと同じリンク数を返します。 */
int CompletePageHistory(std::vector<std::string>& pathHistory,
                        const std::string& goal);

/**
 * @brief 1 つ前のページへ戻るために履歴を巻き戻します。
 * @param pathHistory 訪問ページ履歴です。
 * @return 戻り先ページ名。戻れない場合は std::nullopt です。
 * @details 現在ページと戻り先ページの履歴を取り除き、呼び出し側で
 *          戻り先ページを再ロードした際に履歴へ再追加し直せる形へ整えます。
 */
std::optional<std::string>
ConsumePreviousPage(std::vector<std::string>& pathHistory);

/** @brief 記事の構築後に履歴を確定し、通算打数に加える戻り罰打を返します。 */
int RecordPageArrival(std::vector<std::string>& history,
                      std::vector<ArticleVisit>& route, const std::string& page,
                      std::optional<int>& pendingReturnPenalty, bool restoring);

} // namespace game::utils
