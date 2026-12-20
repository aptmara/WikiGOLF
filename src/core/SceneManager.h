#pragma once
/**
 * @file SceneManager.h
 * @brief シーン管理（スタック方式）
*/

#include "Logger.h"
#include "Profiler.h"
#include "Scene.h"
#include "SceneSwitch.h"
#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace core {

/**
 * @brief シーン管理クラス
 * @details メインループが持つ。シーンへは遷移を要求するだけの窓口（Switch()）を渡し、
 *          更新・描画・今のシーンの取得はメインループだけが行う。
*/
class SceneManager {
public:
  /** @brief シーンへ渡す遷移の窓口。積まれた要求は次の Update の先頭で順に適用される。*/
  SceneSwitch &Switch() { return m_switch; }

  /** @brief 現在のシーンを取得*/
  Scene *Current() {
    return m_sceneStack.empty() ? nullptr : m_sceneStack.back().get();
  }

  /** @brief フレーム更新（遷移処理とOnUpdate呼び出し）*/
  void Update(GameContext &ctx) {
    {
      PROFILE_SCOPE("SceneManager.ProcessPendingOp");
      ProcessPendingOps(ctx);
    }

    if (auto *scene = Current()) {
      PROFILE_SCOPE("SceneManager.OnUpdate");
      scene->OnUpdate(ctx);
    }
  }

  /** @brief フレーム描画*/
  void Render(GameContext &ctx) {
    // LOG_DEBUG("SceneManager", "Render START");
    if (auto *scene = Current()) {
      // LOG_DEBUG("SceneManager", "Rendering scene: {}", scene->GetName());
      scene->Render(ctx);
    }
    // LOG_DEBUG("SceneManager", "Render FINISHED");
  }

  /** @brief BeginFrame直後・Skybox/メインメッシュ描画前のオフスクリーン描画*/
  void RenderOffscreen(GameContext &ctx) {
    if (auto *scene = Current()) {
      scene->RenderOffscreen(ctx);
    }
  }

  /** @brief シーンスタックが空か*/
  bool IsEmpty() const { return m_sceneStack.empty(); }

private:
  /** @brief シーン処理の経過時間をミリ秒で返します。*/
  static long long ElapsedMs(
      const std::chrono::steady_clock::time_point &startedAt) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - startedAt)
        .count();
  }

  /** @brief 積まれた遷移の要求を、積まれた順に適用する。適用中に出た要求は次のフレームへ回る。*/
  void ProcessPendingOps(GameContext &ctx) {
    auto requests = m_switch.TakeRequests();
    if (requests.empty()) {
      return;
    }
    LOG_INFO("SceneManager", "Total entities before op: {}", ctx.world.GetEntityCount());
    for (auto &request : requests) {
      ApplyRequest(ctx, request.op, std::move(request.scene));
    }
    LOG_INFO("SceneManager", "Total entities after op: {}", ctx.world.GetEntityCount());
  }

  /** @brief 一番上のシーンを OnExit してスタックから外す。*/
  void ExitTopScene(GameContext &ctx, const char *logLabel) {
    LOG_INFO("SceneManager", "{}: {}", logLabel, m_sceneStack.back()->GetName());
    const std::string sceneName = m_sceneStack.back()->GetName();
    const auto exitStartedAt = std::chrono::steady_clock::now();
    {
      PROFILE_SCOPE("SceneManager.OnExit");
      m_sceneStack.back()->OnExit(ctx);
    }
    LOG_INFO("SceneManager", "OnExit finished: {} ({} ms)", sceneName,
             ElapsedMs(exitStartedAt));
    m_sceneStack.pop_back();
  }

  /** @brief 新しいシーンを OnEnter してスタックの一番上に積む。*/
  void EnterScene(GameContext &ctx, std::unique_ptr<Scene> scene) {
    const auto enterStartedAt = std::chrono::steady_clock::now();
    {
      PROFILE_SCOPE("SceneManager.OnEnter");
      scene->OnEnter(ctx);
    }
    LOG_INFO("SceneManager", "OnEnter finished: {} ({} ms)", scene->GetName(),
             ElapsedMs(enterStartedAt));
    m_sceneStack.push_back(std::move(scene));
  }

  void ApplyRequest(GameContext &ctx, SceneSwitch::Op op,
                    std::unique_ptr<Scene> scene) {
    switch (op) {
    case SceneSwitch::Op::Push:
      if (scene) {
        LOG_INFO("SceneManager", "Push: {}", scene->GetName());
        EnterScene(ctx, std::move(scene));
      }
      break;

    case SceneSwitch::Op::Pop:
      if (!m_sceneStack.empty()) {
        ExitTopScene(ctx, "Pop");
      }
      break;

    case SceneSwitch::Op::Change:
      if (scene) {
        if (!m_sceneStack.empty()) {
          ExitTopScene(ctx, "Exit");
        }
        LOG_INFO("SceneManager", "Change to: {}", scene->GetName());
        EnterScene(ctx, std::move(scene));
      }
      break;

    case SceneSwitch::Op::Reset:
      if (scene) {
        while (!m_sceneStack.empty()) {
          ExitTopScene(ctx, "Reset exit");
        }
        LOG_INFO("SceneManager", "Reset to: {}", scene->GetName());
        EnterScene(ctx, std::move(scene));
      }
      break;
    }
  }

  std::vector<std::unique_ptr<Scene>> m_sceneStack;
  SceneSwitch m_switch;
};

} // namespace core
