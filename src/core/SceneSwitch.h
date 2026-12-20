#pragma once
/**
 * @file SceneSwitch.h
 * @brief シーン遷移の窓口（シーンから遷移を要求するだけの入口）
 * @details 要求は呼ばれた順に積まれ、SceneManager が次のフレームの先頭で順に適用する。
 *          シーンはここから先（更新・描画・今のシーンの取得）には触れない。
*/

#include "Scene.h"
#include <memory>
#include <utility>
#include <vector>

namespace core {

class SceneManager;

/** @brief シーン遷移の要求を積む窓口*/
class SceneSwitch {
public:
  /** @brief シーンをスタックにプッシュ（現在のシーンの上に追加）*/
  void PushScene(std::unique_ptr<Scene> scene) {
    m_requests.push_back({Op::Push, std::move(scene)});
  }

  /** @brief 現在のシーンをポップ（前のシーンに戻る）*/
  void PopScene() { m_requests.push_back({Op::Pop, nullptr}); }

  /** @brief 現在のシーンを置き換え*/
  void ChangeScene(std::unique_ptr<Scene> scene) {
    m_requests.push_back({Op::Change, std::move(scene)});
  }

  /** @brief シーンスタック全体を破棄して新しいシーンへ遷移*/
  void ResetToScene(std::unique_ptr<Scene> scene) {
    m_requests.push_back({Op::Reset, std::move(scene)});
  }

private:
  friend class SceneManager;

  enum class Op { Push, Pop, Change, Reset };

  struct Request {
    Op op;
    std::unique_ptr<Scene> scene;
  };

  /** @brief 積まれた要求を、積まれた順のまま取り出して空にする（SceneManager が使う）*/
  std::vector<Request> TakeRequests() {
    return std::exchange(m_requests, std::vector<Request>{});
  }

  std::vector<Request> m_requests;
};

} // namespace core
