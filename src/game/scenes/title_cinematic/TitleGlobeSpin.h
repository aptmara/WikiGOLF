#pragma once
/**
 * @file TitleGlobeSpin.h
 * @brief マウスの光線と球面から回転量を求め、操作後は角速度を指数減衰させる。
 */

#include <DirectXMath.h>

namespace game::scenes::title_cinematic {

class TitleGlobeSpin {
public:
  /** @brief 1 フレーム分のマウス入力 */
  struct Pointer {
    bool hasRay = false;                 ///< origin / dir が有効
    DirectX::XMFLOAT3 origin = {0.0f, 0.0f, 0.0f};
    DirectX::XMFLOAT3 dir = {0.0f, 0.0f, 1.0f}; ///< 単位ベクトル
    bool hoverAllowed = false;           ///< 地球儀の上に来て回してよい（紙の上などでは false）
    bool grabAllowed = false;            ///< つかみを続けてよい（紙の上へ出ても true）
    bool buttonDown = false;             ///< 左ボタンを押したフレーム
    bool buttonHeld = false;             ///< 左ボタンを押している
  };

  /** @brief 向きの引き継ぎとつかみ・慣性を初期化します（次の Update で rotation を読み直す）。 */
  void Reset();

  /** @brief つかみだけを解除します（メニューに戻るとき）。 */
  void ReleaseGrab();

  /**
   * @brief マウス操作、自転、慣性による回転を合成する。
   * @param dt 前フレームからの経過秒数
   * @param[in,out] rotation 初回に読み込み、毎フレーム更新する姿勢クォータニオン
   * @param center 地球儀の中心（ワールド）
   * @param radius 地球儀の半径（ワールド）
   */
  void Update(float dt, const Pointer &pointer, const DirectX::XMFLOAT3 &center, float radius,
              DirectX::XMFLOAT4 &rotation);

  /** @brief ポインターが地球儀に重なるか、ドラッグ中なら true を返す。 */
  bool IsTouching() const { return m_touching; }

  /** @brief 左ボタンでつかんでいる */
  bool IsGrabbed() const { return m_grabbed; }

private:
  void FreeRun(float dt);

  bool m_initialized = false;
  DirectX::XMFLOAT4 m_q = {0.0f, 0.0f, 0.0f, 1.0f};
  DirectX::XMFLOAT3 m_omega = {0.0f, 0.0f, 0.0f};     ///< 慣性の角速度（ワールド、基本の回転は含まない）
  DirectX::XMFLOAT3 m_omegaFilt = {0.0f, 0.0f, 0.0f}; ///< 接触中に平滑化した角速度
  bool m_hasPrev = false;
  DirectX::XMFLOAT3 m_prevDir = {0.0f, 0.0f, 1.0f};   ///< 前のフレームでカーソルの下にあった表面の向き
  bool m_grabbed = false;
  bool m_touching = false;
};

} // namespace game::scenes::title_cinematic
