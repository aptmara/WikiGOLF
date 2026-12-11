#pragma once
/**
 * @file TitleGlobeSpin.h
 * @brief タイトルのメニュー中に、マウスで地球儀を回す操作（向きの持ち主）
 * @details
 *  - 何もしていないときは、世界の上向き軸まわりにゆっくり回る。
 *  - 地球儀の上でマウスを動かすと、前のフレームでカーソルの下にあった表面の点が
 *    いまのカーソルの下へ来るように回る（アークボール）。輪郭の外の余白は
 *    Holroyd のトラックボールと同じ双曲面でつなぎ、縁をなでると視線軸まわりにもひねれる。
 *  - 左ボタンでつかむと、球の外へ出ても離すまで回し続ける。
 *  - 離れた・離した直後は、直前の角速度で回り続け、指数的に減速してゆっくりした回転へ戻る。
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
   * @brief 1 フレーム進めて、rotation に結果を書きます。
   * @param center 地球儀の中心（ワールド）
   * @param radius 地球儀の半径（ワールド）
   */
  void Update(float dt, const Pointer &pointer, const DirectX::XMFLOAT3 &center, float radius,
              DirectX::XMFLOAT4 &rotation);

  /** @brief カーソルが地球儀の上にある、またはつかんでいる（芝と木への入力を止めたいとき） */
  bool IsTouching() const { return m_touching; }

  /** @brief 左ボタンでつかんでいる */
  bool IsGrabbed() const { return m_grabbed; }

private:
  void FreeRun(float dt);

  bool m_initialized = false;
  DirectX::XMFLOAT4 m_q = {0.0f, 0.0f, 0.0f, 1.0f};
  DirectX::XMFLOAT3 m_omega = {0.0f, 0.0f, 0.0f};     ///< 慣性の角速度（ワールド、基本の回転は含まない）
  DirectX::XMFLOAT3 m_omegaFilt = {0.0f, 0.0f, 0.0f}; ///< なでている間の角速度（数フレームでならした値）
  bool m_hasPrev = false;
  DirectX::XMFLOAT3 m_prevDir = {0.0f, 0.0f, 1.0f};   ///< 前のフレームでカーソルの下にあった表面の向き
  bool m_grabbed = false;
  bool m_touching = false;
};

} // namespace game::scenes::title_cinematic
