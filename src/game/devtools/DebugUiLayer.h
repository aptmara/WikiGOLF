#pragma once

#include <Windows.h>
#include <d3d11.h>
#include "DebugOverlay.h"

namespace game::debug {

class DebugUiLayer {
public:
  bool Initialize(HWND window, ID3D11Device *device,
                  ID3D11DeviceContext *context);
  void Shutdown();
  void BeginFrame();
  void ApplyPreRender(core::GameContext &ctx, float realDeltaSeconds);
  void Render(core::GameContext &ctx, DebugTimeController &time,
              core::Scene *current);
  bool IsPauseToggleRequested() const;
  bool IsFrameStepRequested() const;
  bool IsTimeScaleCycleRequested() const;

  static LRESULT ProcessWindowMessage(HWND window, UINT message,
                                      WPARAM wParam, LPARAM lParam);

private:
  static DebugUiLayer *s_activeLayer;
  bool m_initialized = false;
  DebugOverlay m_overlay;
  DebugColliderRenderer m_colliderRenderer;
};

} // namespace game::debug
