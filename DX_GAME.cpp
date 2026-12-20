#include "src/audio/AudioSystem.h"
#include "src/core/DisplaySettingsInternals.h"
#include "src/core/BuildEdition.h"
#include "src/core/DisplaySettings.h"
#include "src/core/FramePacer.h"
#include "src/core/GameContext.h"
#include "src/core/Input.h"
#include "src/core/Logger.h"
#include "src/core/LogPrivacy.h"
#include "src/core/SceneManager.h"
#include "src/core/SystemDiagnostics.h"
#include "src/core/StringUtils.h"
#include "src/ecs/RunSystem.h"
#include "src/ecs/World.h"
#include "src/game/scenes/TitleScene.h"
#include "src/game/scenes/title_cinematic/TitleFrameCapture.h"
#include "src/game/scenes/WikiGolfScene.h"
#include "src/game/components/Camera.h"
#include "src/game/systems/AchievementEventBus.h"
#include "src/game/systems/AchievementManager.h"
#include "src/game/systems/ContentFilter.h"
#include "src/game/systems/PostProcessSystem.h"
#include "src/game/systems/RenderSystem.h"
#include "src/game/systems/ShadowRenderSystem.h"
#include "src/game/systems/SkyboxRenderSystem.h"
#include "src/game/systems/UIBarGaugeRenderSystem.h" // 追加
#include "src/game/systems/UIButtonRenderSystem.h"
#include "src/game/systems/UIButtonSystem.h"
#include "src/game/systems/UIRenderSystem.h"
#include "src/game/systems/WikiShortestPath.h"
#include "src/graphics/GraphicsDevice.h"
#include "src/core/Profiler.h"
#include "src/graphics/TextRenderer.h"
#include "src/resources/ResourceManager.h"
#ifdef WIKIGOLF_DEBUG_TOOLS
#include "src/game/devtools/DebugAutoStart.h"
#include "src/game/devtools/DebugBuildConfig.h"
#include "src/game/devtools/DebugSceneNavigator.h"
#include "src/game/devtools/DebugTimeController.h"
#include "src/game/devtools/DebugRenderState.h"
#include "src/game/devtools/DebugTerrainVisibility.h"
#include "src/game/devtools/DebugUiLayer.h"
#endif
#include <Windows.h>
#include "Resource.h"
#include <chrono>
#include <filesystem>
#include <thread>
#include <timeapi.h>
#pragma comment(lib, "winmm.lib")

// グローバル入力ポインタ（WndProc用）
core::Input *g_Input = nullptr;
// グローバルオーディオポインタ（WndProc用。×閉じるで即座に音を止めるために使う）
game::systems::AudioSystem *g_Audio = nullptr;
// グローバルグラフィックス/テキストレンダラポインタ（WndProc用。WM_SIZEでの追従に使う）
graphics::GraphicsDevice *g_Graphics = nullptr;
graphics::TextRenderer *g_TextRenderer = nullptr;

namespace {

// 起動失敗をプレイヤーに伝える。ログ無効の配布ビルドでは、これが唯一の手掛かりになる。
void ShowStartupError(HWND owner, const wchar_t *message) {
  MessageBoxW(owner, message, L"WikiGolf - 起動エラー", MB_OK | MB_ICONERROR);
}

// 有効なアンチエイリアシングの名前を返す。DLSS、TAA、FXAA、MSAA の順に優先し、どれも無ければ "off"。
const char *AntiAliasingName(const core::DisplaySettingsData &data) {
  if (data.dlssEnabled) {
    return "DLSS";
  }
  if (data.taaEnabled) {
    return "TAA";
  }
  if (data.fxaaEnabled) {
    return "FXAA";
  }
  if (data.msaaSamples > 1) {
    return "MSAA";
  }
  return "off";
}

} // namespace

// ウィンドウプロシージャ
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam,
                         LPARAM lParam) {
#ifdef WIKIGOLF_DEBUG_TOOLS
  if (game::debug::DebugUiLayer::ProcessWindowMessage(
          hWnd, message, wParam, lParam) != 0) {
    return 1;
  }
#endif
  if (g_Input) {
    g_Input->ProcessMessage(message, wParam, lParam);
  }

  switch (message) {
  case WM_LBUTTONDOWN:
  case WM_RBUTTONDOWN:
  case WM_MBUTTONDOWN:
    // ウィンドウの外で離しても UP が届くようにする
    SetCapture(hWnd);
    break;
  case WM_LBUTTONUP:
  case WM_RBUTTONUP:
  case WM_MBUTTONUP:
    if (g_Input && !g_Input->GetMouseButton(0) && !g_Input->GetMouseButton(1) &&
        !g_Input->GetMouseButton(2)) {
      ReleaseCapture();
    }
    break;
  case WM_KILLFOCUS:
    // フォーカスを失うと UP が届かず押しっぱなしになるため解除する
    if (g_Input) {
      g_Input->ReleaseAll();
    }
    ReleaseCapture();
    break;
  case WM_KEYDOWN:
    // LOG_DEBUG("WndProc", "WM_KEYDOWN: {}", wParam);
    break;
  case WM_SIZE: {
    // 最小化時はクライアントサイズが0x0になるため無視する
    if (wParam == SIZE_MINIMIZED) {
      break;
    }
    const UINT newWidth = LOWORD(lParam);
    const UINT newHeight = HIWORD(lParam);
    if (newWidth == 0 || newHeight == 0) {
      break;
    }
    if (g_Input) {
      g_Input->SetResolution(static_cast<int>(newWidth),
                             static_cast<int>(newHeight));
    }
    // graphics/textRenderer/inputの初期化前（ウィンドウ作成直後）に届くWM_SIZEは無視する
    if (g_Graphics && (newWidth != g_Graphics->GetWidth() ||
                       newHeight != g_Graphics->GetHeight())) {
      // D2Dのバックバッファ参照を先に外さないとResizeBuffersが失敗する
      if (g_TextRenderer) {
        g_TextRenderer->ReleaseTargetForResize();
      }
      if (g_Graphics->Resize(newWidth, newHeight)) {
        if (g_TextRenderer) {
          g_TextRenderer->RecreateTargetAfterResize();
        }
      } else if (g_TextRenderer) {
        // Resize失敗時も、旧バックバッファへの参照を持ち続けないよう最低限復旧を試みる
        g_TextRenderer->RecreateTargetAfterResize();
      }
    }
    break;
  }
  case WM_DPICHANGED: {
    // 解像度は実ピクセルで指定するので、DPIの違うモニターへ移っても描画サイズを保つ。
    // ただし移った先のモニターに入らないときは、枠ごと作業領域へ収める。
    const RECT *suggested = reinterpret_cast<const RECT *>(lParam);
    RECT frame = {};
    AdjustWindowRectExForDpi(
        &frame, static_cast<DWORD>(GetWindowLongPtrW(hWnd, GWL_STYLE)), FALSE,
        static_cast<DWORD>(GetWindowLongPtrW(hWnd, GWL_EXSTYLE)),
        HIWORD(wParam));
    const int frameWidth = frame.right - frame.left;
    const int frameHeight = frame.bottom - frame.top;

    RECT client = {};
    GetClientRect(hWnd, &client);
    MONITORINFO monitor = {};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromRect(suggested, MONITOR_DEFAULTTONEAREST),
                    &monitor);
    const RECT &work = monitor.rcWork;
    const auto fitted = core::display_settings_detail::FitResolutionWithinBounds(
        client.right, client.bottom, work.right - work.left - frameWidth,
        work.bottom - work.top - frameHeight);
    const int windowWidth = fitted.first + frameWidth;
    const int windowHeight = fitted.second + frameHeight;
    const int x = (std::max)(
        static_cast<int>(work.left),
        (std::min)(static_cast<int>(suggested->left),
                   static_cast<int>(work.right) - windowWidth));
    const int y = (std::max)(
        static_cast<int>(work.top),
        (std::min)(static_cast<int>(suggested->top),
                   static_cast<int>(work.bottom) - windowHeight));
    SetWindowPos(hWnd, nullptr, x, y, windowWidth, windowHeight,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    return 0;
  }
  case WM_CLOSE:
    // Profiler::Shutdown()の同期CSV書き出しで実際のプロセス終了までは
    // 数十秒かかることがあるが、ユーザーには即座に閉じたと感じてもらうため
    // ここで先に音を止め、実行中のWikipedia経路計算(SQLite)を中断要求し、
    // ウィンドウを隠してしまう。残りの重い後片付けは見えないところで続行する。
    game::systems::WikiShortestPath::RequestCancelAll();
    if (g_Audio) {
      g_Audio->Shutdown();
    }
    ShowWindow(hWnd, SW_HIDE);
    DestroyWindow(hWnd);
    return 0;
  case WM_DESTROY:
    PostQuitMessage(0);
    return 0;
  default:
    break;
  }
  return DefWindowProc(hWnd, message, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                   LPSTR lpCmdLine, int nCmdShow) {

  wchar_t modulePathBuffer[32768] = {};
  const DWORD modulePathLength =
      GetModuleFileNameW(nullptr, modulePathBuffer,
                         static_cast<DWORD>(std::size(modulePathBuffer)));
  std::filesystem::path executableDirectory;
  std::error_code workingDirectoryError;
  if (modulePathLength > 0 &&
      modulePathLength < static_cast<DWORD>(std::size(modulePathBuffer))) {
    executableDirectory =
        std::filesystem::path(modulePathBuffer).parent_path();
    std::filesystem::current_path(executableDirectory, workingDirectoryError);
  } else {
    workingDirectoryError =
        std::error_code(static_cast<int>(GetLastError()), std::system_category());
  }

  // ログシステム初期化。以降の初期化失敗を記録できるよう、最初に行う。
  core::Logger::Instance().Initialize("game_startup.log");
  // 製品版・体験版では、最初の警告・エラーの前に診断情報を書き、個人情報を伏せる
  core::Logger::Instance().SetPrivacyReplacements(
      core::BuildPrivacyReplacementsFromEnvironment(
          core::ToString(executableDirectory.wstring())));
  core::Logger::Instance().SetDiagnosticsProvider(&core::CollectSystemDiagnostics);
  if (workingDirectoryError) {
    LOG_WARN("Main", "Failed to set executable working directory: {}",
             workingDirectoryError.message());
  } else {
    // path::string() はシステムの文字コードに変換できない文字で例外を投げるためUTF-8で出力する
    LOG_INFO("Main", "Working directory fixed to executable location: '{}'",
             core::ToString(executableDirectory.wstring()));
  }

  // ZIP内のEXEを直接実行した場合など、素材が隣に無いと以降の初期化は必ず失敗する。
  std::error_code assetsCheckError;
  if (!std::filesystem::is_directory("Assets/shaders", assetsCheckError)) {
    LOG_ERROR("Main", "Assets/shaders not found next to the executable.");
    // 配布物の exe 名にはバージョンが付くので、実際のファイル名を案内する
    std::wstring executableName = L"WikiGolf.exe";
    if (modulePathLength > 0 &&
        modulePathLength < static_cast<DWORD>(std::size(modulePathBuffer))) {
      executableName = std::filesystem::path(modulePathBuffer).filename().wstring();
    }
    const std::wstring message =
        L"ゲームのデータ（Assets フォルダ）が見つかりません。\n\n"
        L"ZIP ファイルをすべて展開してから、展開先の " + executableName +
        L" を起動してください。";
    ShowStartupError(nullptr, message.c_str());
    return -1;
  }

  // 表示設定（ウィンドウモード・解像度）の読み込み。
  // ウィンドウ作成前なので、この時点ではファイルの値のみを保持しウィンドウには反映しない。
  core::DisplaySettings displaySettings;
  displaySettings.LoadFromFile();
  {
    // 不具合報告の診断情報に、起動時の画質設定を載せる
    const core::DisplaySettingsData &data = displaySettings.GetData();
    static constexpr const char *kModeNames[] = {"windowed", "borderless", "fullscreen"};
    static constexpr const char *kPresetNames[] = {"auto",   "low",   "medium", "high",
                                                   "exhigh", "ultra", "custom"};
    const auto modeIndex = static_cast<std::size_t>(data.mode);
    const auto presetIndex = static_cast<std::size_t>(data.graphicsPreset);
    const char *antiAliasing = AntiAliasingName(data);
    // MSAA のときだけ、サンプル数を AA の名前の後ろに付ける
    const bool usesMsaa = data.msaaSamples > 1 && !data.dlssEnabled &&
                          !data.taaEnabled && !data.fxaaEnabled;
    const std::string msaaSuffix =
        usesMsaa ? std::format(" x{}", data.msaaSamples) : std::string();
    core::SetDiagnosticsSection(
        "Settings (at startup)",
        std::format("{} {}x{} / preset {} / render scale {:.2f} / AA {}{} / vsync {} / "
                    "fps limit {} / GPU '{}' / safe mode {}",
                    modeIndex < std::size(kModeNames) ? kModeNames[modeIndex] : "?",
                    data.windowedWidth, data.windowedHeight,
                    presetIndex < std::size(kPresetNames) ? kPresetNames[presetIndex] : "?",
                    data.renderScale, antiAliasing,
                    msaaSuffix,
                    data.vsync ? "on" : "off", data.fpsLimit,
                    data.gpuAdapterName.empty() ? "auto" : data.gpuAdapterName,
                    data.safeMode ? "on" : "off"));
  }

  auto &contentFilter = game::systems::ContentFilter::Instance();
  if (!contentFilter.LoadFromFile()) {
    LOG_WARN("Main", "Content filter list could not be loaded: {}",
             game::systems::ContentFilter::kDefaultPath);
  }
  contentFilter.SetSafeMode(displaySettings.GetData().safeMode);
  const int initialWidth = displaySettings.GetData().windowedWidth;
  const int initialHeight = displaySettings.GetData().windowedHeight;

  // ウィンドウクラス登録
  WNDCLASSEX wc = {0};
  wc.cbSize = sizeof(WNDCLASSEX);
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = WndProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_DXGAME));
  wc.hIconSm = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_SMALL));
  wc.lpszClassName = L"DX_GAME_WINDOW";
  RegisterClassEx(&wc);

  // ウィンドウサイズを計算（保存済み設定のクライアント領域を確保するため）
  // ボーダーレスモードだった場合も、まずは通常ウィンドウとして作成し、
  // 各システム初期化完了後にdisplaySettings.ApplyToWindow()で切り替える
  // （WM_SIZEハンドラがg_Graphics等に依存しているため）。
  // kWindowedStyleはリサイズ枠・最大化ボタンを持たない
  // （マウスによるウィンドウサイズ変更を禁止するため）。
  RECT rc = {0, 0, initialWidth, initialHeight};
  AdjustWindowRect(&rc, core::DisplaySettings::kWindowedStyle, FALSE);

  // ウィンドウ作成
  HWND hWnd =
      CreateWindowEx(0, L"DX_GAME_WINDOW", L"WikiGolf",
                     core::DisplaySettings::kWindowedStyle, CW_USEDEFAULT,
                     CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
                     nullptr, nullptr, hInstance, nullptr);

  if (!hWnd) {
    LOG_ERROR("Main", "CreateWindowEx failed: {}", GetLastError());
    ShowStartupError(nullptr, L"ゲームのウィンドウを作成できませんでした。");
    return -1;
  }

  ShowWindow(hWnd, nCmdShow);
  UpdateWindow(hWnd);

  RECT initialClientRect = {};
  int clientWidth = initialWidth;
  int clientHeight = initialHeight;
  if (GetClientRect(hWnd, &initialClientRect)) {
    const int measuredWidth = initialClientRect.right - initialClientRect.left;
    const int measuredHeight = initialClientRect.bottom - initialClientRect.top;
    if (measuredWidth > 0 && measuredHeight > 0) {
      clientWidth = measuredWidth;
      clientHeight = measuredHeight;
    }
  }
  LOG_INFO("Main", "Window created: dpi={} client={}x{}", GetDpiForWindow(hWnd),
           clientWidth, clientHeight);

  // COM初期化
  HRESULT hrCom = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  if (FAILED(hrCom)) {
    LOG_ERROR("Main", "COM initialization failed: {:08X}",
              static_cast<uint32_t>(hrCom));
    ShowStartupError(hWnd, L"システムの初期化（COM）に失敗しました。");
    return -1;
  }

  // FPS上限のSleep精度を上げる（既定の約15.6msだとFPS上限が大きくブレるため）
  timeBeginPeriod(1);

  // システム初期化（保存済みの利用GPU設定があれば優先的に使う。GPU切り替えは
  // デバイス再生成が必要なため、設定変更自体は次回起動時に反映される）
  graphics::GraphicsDevice graphics;
  if (!graphics.Initialize(hWnd, clientWidth, clientHeight,
                           displaySettings.GetGpuAdapterNameWide())) {
    LOG_ERROR("Main", "GraphicsDevice initialization failed.");
    ShowStartupError(hWnd,
                     L"グラフィックス機能を初期化できませんでした。\n\n"
                     L"DirectX 11 に対応した GPU とドライバーが使えるか、"
                     L"Assets フォルダが欠けていないかを確認してください。");
    return -1;
  }

  resources::ResourceManager resource(graphics);
  ecs::World world;
  core::Input input;
  input.Initialize();
  input.SetResolution(clientWidth, clientHeight);
  g_Input = &input;

  LOG_INFO("Main",
           "Graphics device: Driver={} Adapter='{}' DedicatedVRAM={:.0f}MB",
           graphics.GetDriverType() == D3D_DRIVER_TYPE_HARDWARE ? "HARDWARE"
                                                                : "WARP",
           graphics.GetAdapterName(),
           static_cast<double>(graphics.GetDedicatedVideoMemoryBytes()) /
               (1024.0 * 1024.0));
#ifdef WIKIGOLF_PROFILING
  core::Profiler::Instance().Initialize("profiling");
#endif

  graphics::TextRenderer textRenderer;
  if (!textRenderer.Initialize(graphics.GetSwapChain())) {
    LOG_ERROR("Main", "TextRenderer Init failed.");
    ShowStartupError(hWnd, L"文字描画機能（Direct2D / DirectWrite）を初期化できませんでした。");
    return -1;
  }

  // WndProcのWM_SIZEハンドラが追従処理を行えるようにする
  g_Graphics = &graphics;
  g_TextRenderer = &textRenderer;

#ifdef WIKIGOLF_DEBUG_TOOLS
  game::debug::DebugUiLayer debugUi;
  game::debug::DebugTimeController debugTime;
  game::debug::DebugTerrainVisibility debugTerrainVisibility;
  if (!debugUi.Initialize(hWnd, graphics.GetDevice(), graphics.GetContext())) {
    LOG_ERROR("DebugUI", "Dear ImGui initialization failed.");
    return -1;
  }
#endif

  // ウィンドウハンドル/GraphicsDeviceを登録し、読み込み済みのRender Scale/MSAA/FXAA/
  // VSyncをgraphicsへ反映する。保存済みモードがボーダーレス/フルスクリーンなら
  // 今ここで切り替える。ここまでにgraphics/textRenderer/inputが揃っているため、
  // 発生するWM_SIZEでスワップチェーン等が正しく追従する。
  displaySettings.Initialize(hWnd, &graphics);
  // ウィンドウモードでも、実際に出たモニターへ収めて中央に置く
  displaySettings.ApplyToWindow();

  // オーディオシステム初期化
  game::systems::AudioSystem audioSystem;
  if (!audioSystem.Initialize(resource)) {
    LOG_ERROR("Main", "AudioSystem Init failed. Running without audio.");
    // 続行可能（nullptrチェックを入れる想定）
  }
  g_Audio = &audioSystem;

  // ポストプロセス（霧/色調補正/ビネット/ブルーム）パラメータ計算。
  // 記事のスカイボックステーマに応じた環境プリセット(WikiPageLoader)が
  // UpdateFromEnvironment()経由でここへ反映される。
  game::systems::PostProcessSystem postProcessSystem;
  postProcessSystem.ResetToDefaults();
  postProcessSystem.SetBloom(0.18f, 0.75f, 1.2f); // 常時ごく控えめなハイライトの発光にじみ

  // ゲームコンテキスト
  core::FrameTime frameTime; // メインループだけが書く。シーンは ctx.frame で読む
  core::GameContext ctx(resource, world, graphics, input, frameTime);
  ctx.audio = &audioSystem;
  ctx.textRenderer = &textRenderer;
  ctx.displaySettings = &displaySettings;
  ctx.postProcess = &postProcessSystem;

  // 実績システム（イベントバス経由でメインロジックと疎結合）
  game::systems::AchievementEventBus achievementEventBus;
  game::systems::AchievementManager achievementManager;
  // 体験版には実績がない。発行側はnullptrならイベントを送らない。
  if constexpr (!core::kTrialBuild) {
    ctx.achievementEvents = &achievementEventBus;
    ctx.achievements = &achievementManager;
    achievementManager.Initialize(ctx.world, achievementEventBus);
  }

  // 同梱フォントを登録し、ゲーム中HUDの文字描画を環境依存にしない。山内陽
  // 用途別に使い分ける（TextStyle.h の各プリセット参照）:
  //   Barlow Condensed *  - ラベル/本文用の引き締まったサンセリフ（UIの主力）
  //   Share Tech Mono     - 風速/距離/パワー等、数値読み取り用のデジタル等幅
  //   Kiwi Maru Medium    - 記事名・クラブ名など日本語文章用の丸ゴシック
  // 登録名は実際のフォント内部ファミリー名と一致させる必要がある
  // （一致しないと CreateTextFormat が見つけられず既定フォントへ
  // 静かにフォールバックしてしまう）。
  struct BundledFont { const char* family; const char* path; };
  const BundledFont kBundledFonts[] = {
      {"Barlow Condensed",         "Assets/Fonts/Barlow_Condensed/BarlowCondensed-Regular.ttf"},
      {"Barlow Condensed Medium",  "Assets/Fonts/Barlow_Condensed/BarlowCondensed-Medium.ttf"},
      {"Barlow Condensed SemiBold","Assets/Fonts/Barlow_Condensed/BarlowCondensed-SemiBold.ttf"},
      {"Barlow Condensed Black",   "Assets/Fonts/Barlow_Condensed/BarlowCondensed-Black.ttf"},
      {"Kiwi Maru Medium",         "Assets/Fonts/Kiwi_Maru/KiwiMaru-Medium.ttf"},
      {"Share Tech Mono",          "Assets/Fonts/Share_Tech_Mono/ShareTechMono-Regular.ttf"},
  };
  for (const auto& font : kBundledFonts) {
    if (!textRenderer.LoadFont(font.family, font.path)) {
      LOG_WARN("Main", "Bundled font load failed: {} ({}). Falling back to system font.",
               font.family, font.path);
    }
  }

  // システムインスタンス
  game::systems::UIButtonSystem uiButtonSystem;

  // UIボタンクリック時の処理（汎用）
  uiButtonSystem.SetClickCallback([&](const std::string &action) {
    // シーン側でポーリングしているのでここではログ出力程度にしておく
    // LOG_INFO("UI", "Button clicked: {}", action);
  });

  game::systems::UIRenderSystem uiRenderSystem(textRenderer);
  game::systems::UIButtonRenderSystem uiButtonRenderSystem(textRenderer);
  game::systems::UIBarGaugeRenderSystem uiBarGaugeRenderSystem; // 追加

  // シーンマネージャ初期化
  core::SceneManager sceneManager;
  ctx.sceneManager = &sceneManager;
  sceneManager.ChangeScene(std::make_unique<game::scenes::TitleScene>());
#ifdef WIKIGOLF_DEBUG_TOOLS
  // 計測用: 環境変数で起動直後のシーン移動と自動終了を指定できる
  const auto debugAutoStart = game::debug::ReadDebugAutoStartOptions();
  bool debugAutoStartPending = debugAutoStart.startScene.has_value();
  uint64_t debugFrameCount = 0;
  const auto debugLaunchedAt = std::chrono::steady_clock::now();
#endif

  // メインループ
  MSG msg = {0};
  auto lastTime = std::chrono::high_resolution_clock::now();
  core::FramePacer framePacer;
  float fpsDisplaySmoothed = 0.0f; // 画面表示用の平滑化FPS（設定画面のFPS表示ON時）

  while (msg.message != WM_QUIT && !ctx.shouldClose) {
    if (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&msg);
      DispatchMessage(&msg);
    } else {
      // 時間計測
      auto currentTime = std::chrono::high_resolution_clock::now();
      float dt = std::chrono::duration<float>(currentTime - lastTime).count();
      lastTime = currentTime;
#ifdef WIKIGOLF_DEBUG_TOOLS
      dt = game::scenes::title_cinematic::TitleFrameCapture::Instance().OverrideDeltaTime(dt);
#endif
      const float frameDt = core::ClampFrameDt(dt);
      frameTime.dt = frameDt;
      frameTime.unclampedDt = dt;
      frameTime.time += frameDt;

#ifdef WIKIGOLF_DEBUG_TOOLS
      debugUi.BeginFrame();
      if (debugUi.IsPauseToggleRequested()) {
        debugTime.TogglePaused();
      }
      if (debugUi.IsFrameStepRequested()) {
        debugTime.RequestStep();
      }
      if (debugUi.IsTimeScaleCycleRequested()) {
        debugTime.CycleTimeScale();
      }
      frameTime.dt = debugTime.SimulationDelta(frameDt);
      // 一時停止中は実時間も進めない
      if (frameTime.dt <= 0.0f) {
        frameTime.unclampedDt = 0.0f;
      }
      ++debugFrameCount;
      // タイトルの初期化が済んでから移る
      if (debugAutoStartPending && debugFrameCount >= 3) {
        debugAutoStartPending = false;
        game::debug::DebugSceneNavigator::Navigate(ctx, *debugAutoStart.startScene);
      }
      if (debugAutoStart.exitAfterSeconds > 0.0f &&
          std::chrono::duration<float>(std::chrono::steady_clock::now() -
                                       debugLaunchedAt)
                  .count() >= debugAutoStart.exitAfterSeconds) {
        ctx.shouldClose = true;
      }
#endif

      // 表示用FPSを指数移動平均で平滑化（瞬間値のちらつきを抑える）
      if (dt > 0.0f) {
        const float instantFps = 1.0f / dt;
        fpsDisplaySmoothed = (fpsDisplaySmoothed <= 0.0f)
                                 ? instantFps
                                 : fpsDisplaySmoothed * 0.9f + instantFps * 0.1f;
      }

      const char *sceneName = sceneManager.Current()
                                  ? sceneManager.Current()->GetName()
                                  : "NoScene";
      uint64_t profileFrame = 0;
#ifdef WIKIGOLF_PROFILING
      auto &profiler = core::Profiler::Instance();
      profileFrame = profiler.BeginFrame(sceneName, world.GetEntityCount());
      profiler.SetCounter("Frame.DeltaSeconds", dt);
      profiler.SetCounter("GPU.DriverIsWarp",
                          graphics.GetDriverType() == D3D_DRIVER_TYPE_WARP ? 1.0
                                                                          : 0.0);
      profiler.SetCounter(
          "GPU.DedicatedVideoMemoryMB",
          static_cast<double>(graphics.GetDedicatedVideoMemoryBytes()) /
              (1024.0 * 1024.0));
      {
        uint64_t videoMemoryUsage = 0;
        uint64_t videoMemoryBudget = 0;
        if (graphics.QueryLocalVideoMemory(videoMemoryUsage,
                                           videoMemoryBudget)) {
          profiler.SetCounter("GPU.LocalVideoMemoryUsageMB",
                              static_cast<double>(videoMemoryUsage) /
                                  (1024.0 * 1024.0));
          profiler.SetCounter("GPU.LocalVideoMemoryBudgetMB",
                              static_cast<double>(videoMemoryBudget) /
                                  (1024.0 * 1024.0));
        }
      }
#endif

      {
          PROFILE_SCOPE("LogicUpdate");
          // UI更新 (Logic)
          {
              PROFILE_SCOPE("Logic.UIButtonSystem");
              uiButtonSystem(
                  ctx.input, ctx.textRenderer, sceneManager.Current(),
                  ecs::EntitiesWith<game::components::UIButton>(ctx.world));
          }

          // シーン更新 (Game Logic + Physics)
          {
              PROFILE_SCOPE("Logic.SceneUpdate");
              sceneManager.Update(ctx);
          }

#ifdef WIKIGOLF_DEBUG_TOOLS
          debugUi.ApplyPreRender(ctx, dt);
#endif

          // オーディオ更新
          {
              PROFILE_SCOPE("Logic.AudioSystem");
              audioSystem.Update(frameTime.dt);
          }

          // 実績トースト通知の更新（シーン非依存で常時動作）
          if constexpr (!core::kTrialBuild) {
              PROFILE_SCOPE("Logic.AchievementManager");
              achievementManager.Update(frameTime.dt);
          }
      }

#ifdef WIKIGOLF_DEBUG_TOOLS
      debugTerrainVisibility.Apply(
          world, world.GetGlobal<game::debug::DebugRenderState>());
#endif

      {
          PROFILE_SCOPE("Render_Total");
          
          {
              PROFILE_SCOPE("BeginFrame");
              graphics.BeginFrame(profileFrame);
          }

          {
              PROFILE_SCOPE("Render.Offscreen");
              graphics::ScopedGpuTimer gpuTimer(graphics, "GPU.Minimap");
              sceneManager.RenderOffscreen(ctx);
          }

          {
              PROFILE_SCOPE("Render_3D");
              {
                  PROFILE_SCOPE("Render.ShadowMap");
                  graphics::ScopedGpuTimer gpuTimer(graphics, "GPU.ShadowMap");
                  game::systems::PrepareRendering(ctx.world);
                  ecs::RunSystem(ctx.world, game::systems::ShadowRenderSystem,
                                 ctx.graphics, ctx.resource);
              }
              // 空は RenderSystem の中で、不透明物のあとに描く
              {
                  PROFILE_SCOPE("Render.Meshes");
                  graphics::ScopedGpuTimer gpuTimer(graphics, "GPU.Meshes");
                  game::systems::PrepareRendering(ctx.world);
                  ecs::RunSystem(ctx.world, game::systems::RenderSystem,
                                 ctx.graphics, ctx.resource, ctx.displaySettings,
                                 frameTime.time);
              }
          }

          {
              // ポストプロセス（霧/色調補正/ビネット/ブルーム）の定数を、現在の
              // メインカメラのnear/far（霧の深度線形化に使用）と合わせて渡す。
              PROFILE_SCOPE("Render.PostProcessParams");
              float camNear = 0.01f;
              float camFar = 1000.0f;
              bool foundMainCamera = false;
              world.Query<game::components::Camera>().Each(
                  [&](ecs::Entity, game::components::Camera &c) {
                      if (c.isMainCamera || !foundMainCamera) {
                          camNear = c.nearZ;
                          camFar = c.farZ;
                          foundMainCamera = true;
                      }
                  });

              const auto &pc = postProcessSystem.GetConstants();
              graphics::PostProcessParams pp;
              pp.fogColor = pc.fogColor;
              pp.fogParams = pc.fogParams;
              pp.colorTint = pc.colorTint;
              pp.colorParams = pc.colorParams;
              pp.vignetteParams = pc.vignetteParams;
              pp.timeParams = {frameTime.time, pc.timeParams.y, pc.timeParams.z,
                               pc.timeParams.w};
              pp.depthParams = {camNear, camFar, 0.0f, 0.0f}; // zはGraphicsDevice側で決定

              // マップビュー(俯瞰トップビュー)中は、高高度からの距離が
              // フォグ終了距離をすぐ超えて画面全体が白く覆われてしまうため、
              // 距離フォグを無効化する(density成分のみ0にし、他の色調補正等は維持)。
              if (auto *golfState =
                      world.GetGlobal<game::components::GolfGameState>()) {
                  if (golfState->isMapView) {
                      pp.fogColor.w = 0.0f;
                  }
              }

              graphics.SetPostProcessParams(pp);
          }

          {
              // 内部描画解像度(Render Scale)のシーンをポストプロセス→MSAA解決/FXAA/
              // アップスケールした上でバックバッファへ転送する。以降のUI/ScreenFadeは
              // このバックバッファへ直接描画される。
              PROFILE_SCOPE("Render.ResolveScene");
              graphics::ScopedGpuTimer gpuTimer(graphics, "GPU.ResolveScene");
              graphics.ResolveSceneToBackbuffer();
          }

          {
              PROFILE_SCOPE("Render_UI");
              {
                  PROFILE_SCOPE("Render.UI2D");
                  graphics::ScopedGpuTimer gpuTimer(graphics, "GPU.UI2D");
                  textRenderer.BeginDraw();
                  {
                      PROFILE_SCOPE("Render.UITextAndImage");
                      uiRenderSystem(
                          ecs::EntitiesWith<const game::components::UIText>(ctx.world),
                          ecs::EntitiesWith<const game::components::UIImage>(ctx.world),
                          ecs::EntitiesWith<const game::components::UICustomDraw>(ctx.world));
                  }
                  {
                      PROFILE_SCOPE("Render.UIBarGauge");
                      uiBarGaugeRenderSystem(
                          ctx.textRenderer,
                          ecs::EntitiesWith<const game::components::UIBarGauge>(ctx.world));
                  }
                  {
                      PROFILE_SCOPE("Render.UIButton");
                      uiButtonRenderSystem(
                          frameTime.time,
                          ecs::EntitiesWith<const game::components::UIButton>(ctx.world));
                  }
                  if (ctx.displaySettings && ctx.displaySettings->GetData().showFps) {
                      PROFILE_SCOPE("Render.FpsOverlay");
                      const int fpsRounded = static_cast<int>(fpsDisplaySmoothed + 0.5f);
                      graphics::TextStyle fpsStyle = graphics::TextStyle::FPS();
                      fpsStyle.align = graphics::TextAlign::Right;
                      textRenderer.RenderText(L"FPS: " + std::to_wstring(fpsRounded),
                                              D2D1::RectF(960.0f, 8.0f, 1270.0f, 44.0f),
                                              fpsStyle);
                  }
                  textRenderer.EndDraw();
              }
              {
                  PROFILE_SCOPE("Render.SceneOverlay");
                  graphics::ScopedGpuTimer gpuTimer(graphics, "GPU.SceneOverlay");
                  sceneManager.Render(ctx);
              }
              if constexpr (!core::kTrialBuild) {
                  // シーン独自オーバーレイ（RankingSceneの暗転矩形等）よりも
                  // 後に描画し、実績トーストを常に最前面に保つ。
                  PROFILE_SCOPE("Render.AchievementToast");
                  textRenderer.BeginDraw();
                  achievementManager.Render(textRenderer);
                  textRenderer.EndDraw();
              }
#ifdef WIKIGOLF_DEBUG_TOOLS
              debugUi.Render(ctx, debugTime);
#endif
          }

          {
              PROFILE_SCOPE("EndFrame");
#ifdef WIKIGOLF_DEBUG_TOOLS
              game::scenes::title_cinematic::TitleFrameCapture::Instance().OnBeforePresent(ctx);
#endif
              graphics.EndFrame();
          }
      }

      // 入力状態更新（次フレームのためにフラグクリア）
      // Logic処理の後、描画の後に行う
      {
          PROFILE_SCOPE("Input.EndFrame");
          input.Update();
      }

#ifdef WIKIGOLF_PROFILING
      profiler.EndFrame();
      for (auto &sample : graphics.ConsumeGpuProfileSamples()) {
        profiler.SubmitGpuFrame(std::move(sample));
      }
#endif

      // FPS上限（0 = 無制限）。VSync ONの場合はPresentの垂直同期待ちで既に
      // 概ねフレームレートが制御されるが、無制限/高リフレッシュレート環境でも
      // 上限を守れるようここで明示的に待機する。
      {
          PROFILE_SCOPE("Frame.FpsLimitSleep");
          bool paceFrame = true;
#ifdef WIKIGOLF_DEBUG_TOOLS
          paceFrame = !game::scenes::title_cinematic::TitleFrameCapture::Instance().IsActive();
#endif
          if (paceFrame) {
            int fpsLimit = 0;
            if (ctx.displaySettings) {
              fpsLimit = ctx.displaySettings->GetData().fpsLimit;
            }
            framePacer.Wait(fpsLimit);
          }
      }
    }
  }

  // タイトル画面の「終了」は WM_CLOSE を経由せず shouldClose で抜けるため、
  // 重い後片付けより先に画面と音を止め、経路計算へ中断を要求する。
  game::systems::WikiShortestPath::RequestCancelAll();
  ShowWindow(hWnd, SW_HIDE);
  if constexpr (!core::kTrialBuild) {
    achievementManager.Shutdown();
  }
  audioSystem.Shutdown();

#ifdef WIKIGOLF_PROFILING
  core::Profiler::Instance().Shutdown();
#endif
#ifdef WIKIGOLF_DEBUG_TOOLS
  debugUi.Shutdown();
#endif
  textRenderer.Shutdown();
  graphics.Shutdown();
  core::Logger::Instance().Shutdown();

  timeEndPeriod(1);
  CoUninitialize();

  return (int)msg.wParam;
}
