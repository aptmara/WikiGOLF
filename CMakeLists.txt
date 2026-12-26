cmake_minimum_required(VERSION 3.20)
project(DX_GAME)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# /MP: 1ターゲット内の複数 .cpp を複数コアで並列コンパイルする。
# 特に DX_GAME (200ファイル超) が /MP なしだと1コアで逐次コンパイルされ、
# クリーンビルド時のクリティカルパスになっていたため全ターゲットに一括適用する。
if(MSVC)
    add_compile_options(/MP)
endif()

# ライブラリ (.lib, .exp) の出力先を lib/ に分離
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# Doxygen が利用可能な環境では、API ドキュメント生成用ターゲットを追加する。
# 通常のゲームビルドには含めず、必要なときだけ明示的に実行する。
find_package(Doxygen QUIET)
if(Doxygen_FOUND)
    add_custom_target(doxygen-docs
        COMMAND ${CMAKE_COMMAND} -E make_directory
                "${CMAKE_SOURCE_DIR}/docs/doxygen"
        COMMAND "${DOXYGEN_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Doxyfile"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Generating WikiGOLF API documentation..."
        VERBATIM
    )

    if(WIN32)
        find_program(XELATEX_EXECUTABLE
            NAMES xelatex
            HINTS "$ENV{LOCALAPPDATA}/Programs/MiKTeX/miktex/bin/x64"
        )
        if(XELATEX_EXECUTABLE)
            add_custom_target(doxygen-pdf
                COMMAND ${CMAKE_COMMAND} -E make_directory
                        "${CMAKE_SOURCE_DIR}/output/pdf"
                COMMAND ${CMAKE_COMMAND} -E chdir
                        "${CMAKE_SOURCE_DIR}/docs/doxygen/latex"
                        cmd /c make.bat
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${CMAKE_SOURCE_DIR}/docs/doxygen/latex/refman.pdf"
                        "${CMAKE_SOURCE_DIR}/output/pdf/WikiGOLF-API-Reference.pdf"
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                COMMENT "Generating WikiGOLF API documentation PDF..."
                VERBATIM
            )
            add_dependencies(doxygen-pdf doxygen-docs)
        else()
            message(STATUS "XeLaTeX was not found; the doxygen-pdf target is disabled.")
        endif()
    endif()
else()
    message(STATUS "Doxygen was not found; the doxygen-docs target is disabled.")
endif()

# テスト有効化
enable_testing()

# HTML の解析テストだけを作るときは、ここで終える。
# 以降のターゲットは Windows の API を使うため、Linux ではコンパイルできない。
option(WIKIGOLF_HTML_TESTS_ONLY "Build portable HTML tests without DirectX" OFF)
if(WIKIGOLF_HTML_TESTS_ONLY)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
    include(cmake/WikiHtml.cmake)
    return()
endif()

# 全ターゲットで共有する PCH (src/pch.h) を1度だけコンパイルするための専用ターゲット。
# 個々のターゲットで target_precompile_headers(... PRIVATE src/pch.h) を呼ぶと
# クリーンビルド時に同じ内容の PCH を何十回も再生成してしまうため、
# 以降は target_precompile_headers(... REUSE_FROM wikigolf_pch) でこの PCH を使い回す。
add_library(wikigolf_pch OBJECT src/PchOwner.cpp)
target_precompile_headers(wikigolf_pch PRIVATE src/pch.h)
target_include_directories(wikigolf_pch PRIVATE src)
if(MSVC)
    target_compile_definitions(wikigolf_pch PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(wikigolf_pch PRIVATE /utf-8 /Zc:__cplusplus)
endif()

# Logger/StringUtils/EntityOwner は20個以上のテスト・ツール ターゲットが
# 同じ内容のまま個別に src からコンパイルしていたため、共有 OBJECT ライブラリにまとめる。
# (test_debug_logger_buffer だけは WIKIGOLF_DEBUG_TOOLS=1 有効時の Logger.cpp の挙動を
#  検証するテストのため、従来どおり専用に Logger.cpp を個別コンパイルする)
add_library(wikigolf_common OBJECT
    src/core/Logger.cpp
    src/core/StringUtils.cpp
    src/ecs/EntityOwner.cpp)
target_include_directories(wikigolf_common PRIVATE src)
if(MSVC)
    target_compile_definitions(wikigolf_common PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(wikigolf_common PRIVATE /utf-8 /Zc:__cplusplus)
endif()

# WikiTextureGenerator 系5ファイルは test_wiki_texture_links / test_wiki_texture_generation /
# WikiImagePreview の3ターゲットで同一内容のまま重複コンパイルされていたため共有する。
add_library(wiki_texture_generator_common OBJECT
    src/graphics/WikiTextureGenerator.cpp
    src/graphics/WikiTextureGeneratorHtml.cpp
    src/graphics/WikiTextureGeneratorDecode.cpp
    src/graphics/WikiTextureGeneratorLayout.cpp
    src/graphics/WikiTextureGeneratorRendering.cpp)
target_include_directories(wiki_texture_generator_common PRIVATE src)
if(MSVC)
    target_compile_definitions(wiki_texture_generator_common PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(wiki_texture_generator_common PRIVATE /utf-8 /Zc:__cplusplus)
endif()

# WikiClientJson 系2ファイルは test_wiki_client_json / test_playfab_rules / WikiImagePreview
# の3ターゲットで同一内容のまま重複コンパイルされていたため共有する。
add_library(wiki_client_json_common OBJECT
    src/game/systems/WikiClientJson.cpp
    src/game/systems/WikiClientJsonHtml.cpp)
target_include_directories(wiki_client_json_common PRIVATE src)
if(MSVC)
    target_compile_definitions(wiki_client_json_common PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(wiki_client_json_common PRIVATE /utf-8 /Zc:__cplusplus)
endif()

# リンクグラフ（Assets/data/jawiki.linkgraph）の展開に使う zstd（展開部分だけ, v1.5.7, BSD）。
# 取り込み方は libs/zstd-1.5.7/README.md。
add_library(wikigolf_zstd STATIC
    libs/zstd-1.5.7/common/debug.c
    libs/zstd-1.5.7/common/entropy_common.c
    libs/zstd-1.5.7/common/error_private.c
    libs/zstd-1.5.7/common/fse_decompress.c
    libs/zstd-1.5.7/common/xxhash.c
    libs/zstd-1.5.7/common/zstd_common.c
    libs/zstd-1.5.7/decompress/huf_decompress.c
    libs/zstd-1.5.7/decompress/zstd_ddict.c
    libs/zstd-1.5.7/decompress/zstd_decompress.c
    libs/zstd-1.5.7/decompress/zstd_decompress_block.c)
target_include_directories(wikigolf_zstd PUBLIC libs/zstd-1.5.7)
# MSVC はアセンブリ版（.S）を扱えない。旧形式の展開は使わない
target_compile_definitions(wikigolf_zstd PRIVATE ZSTD_DISABLE_ASM ZSTD_LEGACY_SUPPORT=0)

if(CMAKE_BINARY_DIR MATCHES "static" OR CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "MultiThreaded$")
    set(WIKIGOLF_STATIC_BUILD_DEFAULT ON)
else()
    set(WIKIGOLF_STATIC_BUILD_DEFAULT OFF)
endif()
option(WIKIGOLF_STATIC_BUILD "Link static libraries instead of dynamic libraries" ${WIKIGOLF_STATIC_BUILD_DEFAULT})

# プロファイラ計測用のテストターゲット。STビルド (静的リンク版パッケージ) の
# 出力フォルダには含めたくないため、通常ビルドのみで生成する。
if(NOT WIKIGOLF_STATIC_BUILD)
    add_executable(test_profiler_statistics test_profiler_statistics.cpp)
    target_include_directories(test_profiler_statistics PRIVATE src)
    if(MSVC)
        target_compile_options(test_profiler_statistics PRIVATE /utf-8 /Zc:__cplusplus)
    endif()
    add_test(NAME profiler_statistics COMMAND test_profiler_statistics)

    add_executable(test_frame_pacer test_frame_pacer.cpp)
    target_include_directories(test_frame_pacer PRIVATE src)
    if(MSVC)
        target_compile_options(test_frame_pacer PRIVATE /utf-8 /Zc:__cplusplus)
    endif()
    add_test(NAME frame_pacer COMMAND test_frame_pacer)

    add_executable(test_profiler_output
        test_profiler_output.cpp
        src/core/Profiler.cpp
        src/core/ProfilerMetrics.cpp
        src/core/ProfilerReports.cpp)
    target_precompile_headers(test_profiler_output REUSE_FROM wikigolf_pch)
    target_include_directories(test_profiler_output PRIVATE src)
    target_link_libraries(test_profiler_output PRIVATE psapi wikigolf_common)
    if(MSVC)
        target_compile_definitions(test_profiler_output PRIVATE
            -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
        target_compile_options(test_profiler_output PRIVATE /utf-8 /Zc:__cplusplus)
    endif()
    add_test(NAME profiler_output COMMAND test_profiler_output)
endif()

option(WIKIGOLF_HTML_COURSES "Render course articles with litehtml" ON)
option(WIKIGOLF_DEBUG_TOOLS "Build the dedicated Dear ImGui debug tools" OFF)
option(WIKIGOLF_PROFILING "Enable CPU/GPU profiling and report output" OFF)
option(WIKIGOLF_DISABLE_LOGGING "Disable all runtime log output" OFF)
# 製品版・体験版向け: 警告とエラーだけを <名前>_warnings.log に残す（最初の警告が出るまでファイルを作らない）
option(WIKIGOLF_LOG_WARNINGS_ONLY "Write only warnings and errors to the log" OFF)
# 体験版: タイトルからはチュートリアルのみ開始でき、チュートリアル後の1プレイで終了する。
option(WIKIGOLF_TRIAL_BUILD "Build the trial edition (tutorial + one round only)" OFF)
include(cmake/WikiDebugTools.cmake)

if(WIKIGOLF_STATIC_BUILD)
    set(ASSIMP_LIBRARIES 
        "${CMAKE_SOURCE_DIR}/libs/assimp-6.0.2/static/assimp-static-mt.lib"
        "${CMAKE_SOURCE_DIR}/libs/assimp-6.0.2/static/zlibstatic.lib"
    )
else()
    set(ASSIMP_LIBRARIES assimp-vc143-mt)
endif()

if(WIKIGOLF_HTML_COURSES)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
    include(cmake/WikiHtml.cmake)
endif()

# ソースファイルの収集
file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "src/*.cpp" "src/*.h")
wikigolf_filter_debug_sources(SOURCES)

# ゲーム本体は Release/ 直下に出力
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
list(FILTER SOURCES EXCLUDE REGEX "/graphics/html/.*")
if(WIKIGOLF_TRIAL_BUILD)
    # 体験版にはランキングと実績画面がない。呼び出しが残っていればリンクエラーで検出できる。
    list(FILTER SOURCES EXCLUDE REGEX "/game/(scenes/(RankingScene|AchievementScene)|systems/PlayFabClient)[^/]*$")
endif()

# exe のバージョン情報。-DWIKIGOLF_VERSION=1.2.0 のように渡す（build_all.ps1 の -Version）。
set(WIKIGOLF_VERSION "0.0.0" CACHE STRING "Version embedded in the executable (major.minor.patch[.build])")
if(NOT WIKIGOLF_VERSION MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)(\\.([0-9]+))?$")
    message(FATAL_ERROR "WIKIGOLF_VERSION は 1.2.3 か 1.2.3.4 の形で指定してください: ${WIKIGOLF_VERSION}")
endif()
set(_wikigolf_version_build "${CMAKE_MATCH_5}")
set(_wikigolf_version_parts "${CMAKE_MATCH_1}" "${CMAKE_MATCH_2}" "${CMAKE_MATCH_3}")
# 4 桁目を省いたときは 0
if(_wikigolf_version_build STREQUAL "")
    set(_wikigolf_version_build 0)
endif()
list(APPEND _wikigolf_version_parts "${_wikigolf_version_build}")
foreach(_wikigolf_version_part IN LISTS _wikigolf_version_parts)
    # VERSIONINFO の各桁は 16 ビット
    if(_wikigolf_version_part GREATER 65535)
        message(FATAL_ERROR "WIKIGOLF_VERSION の各桁は 65535 以下にしてください: ${WIKIGOLF_VERSION}")
    endif()
endforeach()
list(JOIN _wikigolf_version_parts "," WIKIGOLF_VERSION_COMMAS)
if(WIKIGOLF_TRIAL_BUILD)
    set(WIKIGOLF_PRODUCT_NAME "WikiGOLF Trial")
else()
    set(WIKIGOLF_PRODUCT_NAME "WikiGOLF")
endif()
configure_file("${CMAKE_SOURCE_DIR}/version.rc.in" "${CMAKE_BINARY_DIR}/generated/version.rc" @ONLY)

add_executable(DX_GAME WIN32 ${SOURCES} "DX_GAME.cpp" "DX_GAME.rc" "${CMAKE_BINARY_DIR}/generated/version.rc" "DX_GAME.manifest")
wikigolf_enable_debug_target(DX_GAME)
if(WIKIGOLF_PROFILING)
    target_compile_definitions(DX_GAME PRIVATE WIKIGOLF_PROFILING=1)
endif()
if(WIKIGOLF_DISABLE_LOGGING)
    target_compile_definitions(DX_GAME PRIVATE WIKIGOLF_DISABLE_LOGGING=1)
endif()
if(WIKIGOLF_LOG_WARNINGS_ONLY)
    target_compile_definitions(DX_GAME PRIVATE WIKIGOLF_LOG_WARNINGS_ONLY=1)
endif()

# 不具合報告の診断情報に載せる、ビルドしたコミット。
# 再コンパイルを最小にするため SystemDiagnostics.cpp だけに渡し、
# コミットが進んだら CMake を再実行して値を更新する。
set(WIKIGOLF_BUILD_COMMIT "unknown")
find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=10 HEAD
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE _wikigolf_commit OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE _wikigolf_commit_result ERROR_QUIET)
    if(_wikigolf_commit_result EQUAL 0 AND _wikigolf_commit)
        set(WIKIGOLF_BUILD_COMMIT "${_wikigolf_commit}")
    endif()
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --path-format=absolute --git-path HEAD
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE _wikigolf_head_file OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    execute_process(COMMAND "${GIT_EXECUTABLE}" symbolic-ref -q HEAD
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE _wikigolf_head_ref OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(_wikigolf_head_ref)
        execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --path-format=absolute --git-path "${_wikigolf_head_ref}"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            OUTPUT_VARIABLE _wikigolf_ref_file OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    endif()
    foreach(_wikigolf_git_file IN ITEMS "${_wikigolf_head_file}" "${_wikigolf_ref_file}")
        if(_wikigolf_git_file AND EXISTS "${_wikigolf_git_file}")
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_wikigolf_git_file}")
        endif()
    endforeach()
endif()
set_source_files_properties(src/core/SystemDiagnostics.cpp PROPERTIES
    COMPILE_DEFINITIONS "WIKIGOLF_BUILD_COMMIT=\"${WIKIGOLF_BUILD_COMMIT}\";WIKIGOLF_VERSION=\"${WIKIGOLF_VERSION}\"")
if(WIKIGOLF_TRIAL_BUILD)
    target_compile_definitions(DX_GAME PRIVATE WIKIGOLF_TRIAL_BUILD=1)
endif()
set_target_properties(DX_GAME PROPERTIES
    OUTPUT_NAME "WikiGolf"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
)
if(WIKIGOLF_HTML_COURSES)
    target_link_libraries(DX_GAME wiki_html)
    target_compile_definitions(DX_GAME PRIVATE WIKIGOLF_HTML_COURSES=1)
    add_custom_command(TARGET DX_GAME POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:DX_GAME>/licenses"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${litehtml_SOURCE_DIR}/LICENSE"
                "$<TARGET_FILE_DIR:DX_GAME>/licenses/litehtml-LICENSE"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${litehtml_SOURCE_DIR}/src/gumbo/LICENSE"
                "$<TARGET_FILE_DIR:DX_GAME>/licenses/gumbo-LICENSE"
        VERBATIM)

endif()

# サードパーティ素材・データのライセンス表記をビルド出力へ同梱
add_custom_command(TARGET DX_GAME POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:DX_GAME>/licenses"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/licenses/WIKIPEDIA-LICENSE"
            "$<TARGET_FILE_DIR:DX_GAME>/licenses/WIKIPEDIA-LICENSE"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/licenses/Kenney-LICENSE"
            "$<TARGET_FILE_DIR:DX_GAME>/licenses/Kenney-LICENSE"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/licenses/assimp-LICENSE"
            "$<TARGET_FILE_DIR:DX_GAME>/licenses/assimp-LICENSE"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/licenses/zstd-LICENSE"
            "$<TARGET_FILE_DIR:DX_GAME>/licenses/zstd-LICENSE"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/licenses/GOLFER-SWING-PHOTO-LICENSE"
            "$<TARGET_FILE_DIR:DX_GAME>/licenses/GOLFER-SWING-PHOTO-LICENSE"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/licenses/SOUNDS-LICENSE"
            "$<TARGET_FILE_DIR:DX_GAME>/licenses/SOUNDS-LICENSE"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/licenses/KiwiMaru-OFL.txt"
            "$<TARGET_FILE_DIR:DX_GAME>/licenses/KiwiMaru-OFL.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/licenses/BarlowCondensed-OFL.txt"
            "$<TARGET_FILE_DIR:DX_GAME>/licenses/BarlowCondensed-OFL.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/licenses/ShareTechMono-OFL.txt"
            "$<TARGET_FILE_DIR:DX_GAME>/licenses/ShareTechMono-OFL.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/CREDITS.md"
            "$<TARGET_FILE_DIR:DX_GAME>/CREDITS.md"
    COMMENT "Deploying third-party license notices (Wikipedia/Kenney/assimp/fonts/sounds)..."
    VERBATIM)
target_precompile_headers(DX_GAME REUSE_FROM wikigolf_pch)

# インクルードディレクトリの設定
target_include_directories(DX_GAME PRIVATE 
    src 
    libs/assimp-6.0.2/include
)

# Assimpライブラリディレクトリ
target_link_directories(DX_GAME PRIVATE libs/assimp-6.0.2 libs/assimp-6.0.2/static)

# リンクするライブラリの設定
target_link_libraries(DX_GAME 
    wikigolf_zstd
    d3d11
    d2d1
    dwrite
    windowscodecs
    dxguid
    dinput8
    user32
    gdi32
    ole32
    shlwapi
    winmm
    mfplat
    mfreadwrite
    mfuuid
    ${ASSIMP_LIBRARIES}
)

# NVIDIA DLSS Super Resolution（NGX SDK）。libs/DLSS に SDK
# (https://github.com/NVIDIA/DLSS) があれば自動で組み込み、無ければ
# DLSSを非対応として扱う（設定画面の選択肢から外れ、TAAで代替する）。
option(WIKIGOLF_DLSS "Enable NVIDIA DLSS Super Resolution when the SDK exists" ON)
# ON にすると開発用DLL（透かし・デバッグ表示入り。配布禁止）を配置する。
# Ctrl+Alt+F12: 入力（モーションベクター等）の可視化、Ctrl+Alt+F9: ジッター符号の切替、
# Ctrl+Alt+F6: 蓄積デバッグモード（DLSS Programming Guide 8章）。
option(WIKIGOLF_DLSS_DEV_DLL "Deploy the NVIDIA DLSS development DLL with debug overlay" OFF)
set(WIKIGOLF_DLSS_SDK_DIR "${CMAKE_SOURCE_DIR}/libs/DLSS")
if(WIKIGOLF_DLSS AND EXISTS "${WIKIGOLF_DLSS_SDK_DIR}/include/nvsdk_ngx.h")
    message(STATUS "NVIDIA DLSS SDK found: ${WIKIGOLF_DLSS_SDK_DIR}")
    set(WIKIGOLF_DLSS_LIB_DIR "${WIKIGOLF_DLSS_SDK_DIR}/lib/Windows_x86_64/x64")
    target_compile_definitions(DX_GAME PRIVATE WIKIGOLF_DLSS=1)
    target_include_directories(DX_GAME PRIVATE "${WIKIGOLF_DLSS_SDK_DIR}/include")
    # ランタイムライブラリに合わせて /MT 用(_s) と /MD 用(_d) を選ぶ
    if(WIKIGOLF_STATIC_BUILD)
        target_link_libraries(DX_GAME
            "$<IF:$<CONFIG:Debug>,${WIKIGOLF_DLSS_LIB_DIR}/nvsdk_ngx_s_dbg.lib,${WIKIGOLF_DLSS_LIB_DIR}/nvsdk_ngx_s.lib>")
    else()
        target_link_libraries(DX_GAME
            "$<IF:$<CONFIG:Debug>,${WIKIGOLF_DLSS_LIB_DIR}/nvsdk_ngx_d_dbg.lib,${WIKIGOLF_DLSS_LIB_DIR}/nvsdk_ngx_d.lib>")
    endif()
    # 配布可能なのは rel 版のDLLのみ（dev 版は透かし入りで配布禁止）
    set(WIKIGOLF_DLSS_DLL_FLAVOR rel)
    if(WIKIGOLF_DLSS_DEV_DLL)
        set(WIKIGOLF_DLSS_DLL_FLAVOR dev)
        message(WARNING "DLSS development DLL is deployed. Do NOT distribute this build.")
    endif()
    # copy_if_different はサイズ等が違えば差し替わるため、rel/dev の切替にも追従する
    add_custom_command(TARGET DX_GAME POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${WIKIGOLF_DLSS_SDK_DIR}/lib/Windows_x86_64/${WIKIGOLF_DLSS_DLL_FLAVOR}/nvngx_dlss.dll"
                "$<TARGET_FILE_DIR:DX_GAME>/nvngx_dlss.dll"
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:DX_GAME>/licenses"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${WIKIGOLF_DLSS_SDK_DIR}/LICENSE.txt"
                "$<TARGET_FILE_DIR:DX_GAME>/licenses/NVIDIA-DLSS-LICENSE.txt"
        COMMENT "Deploying NVIDIA DLSS runtime..."
    )
else()
    message(STATUS "NVIDIA DLSS SDK not found; DLSS is disabled")
endif()

# 文字セットをUnicodeに設定、C++20機能有効化、エンコーディング指定
if(MSVC)
    target_compile_definitions(DX_GAME PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(DX_GAME PRIVATE /utf-8 /Zc:__cplusplus)
endif()

# Post-build: Copy Assets
if(WIKIGOLF_STATIC_BUILD)
    add_custom_command(TARGET DX_GAME POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/Assets/Fonts $<TARGET_FILE_DIR:DX_GAME>/Assets/Fonts
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/Assets/all_terrain_ui_assets $<TARGET_FILE_DIR:DX_GAME>/Assets/all_terrain_ui_assets
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/Assets/models $<TARGET_FILE_DIR:DX_GAME>/Assets/models
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/Assets/shaders $<TARGET_FILE_DIR:DX_GAME>/Assets/shaders
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/Assets/sounds $<TARGET_FILE_DIR:DX_GAME>/Assets/sounds
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/Assets/textures $<TARGET_FILE_DIR:DX_GAME>/Assets/textures
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/Assets/ui $<TARGET_FILE_DIR:DX_GAME>/Assets/ui
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/Assets/videos $<TARGET_FILE_DIR:DX_GAME>/Assets/videos
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:DX_GAME>/Assets/data
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/Assets/data/jawiki.linkgraph $<TARGET_FILE_DIR:DX_GAME>/Assets/data/jawiki.linkgraph
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/Assets/data/content_filter.tsv $<TARGET_FILE_DIR:DX_GAME>/Assets/data/content_filter.tsv
        COMMAND ${CMAKE_COMMAND} -E rm -f "$<TARGET_FILE_DIR:DX_GAME>/Assets/data/jawiki_sdow-001.sqlite"
        COMMAND ${CMAKE_COMMAND} -E rm -f "$<TARGET_FILE_DIR:DX_GAME>/Assets/data/jawiki_sdow-001_part1.sqlite"
        COMMAND ${CMAKE_COMMAND} -E rm -f "$<TARGET_FILE_DIR:DX_GAME>/Assets/data/jawiki_sdow-001_part2.sqlite"
        COMMAND ${CMAKE_COMMAND} -E rm -f "$<TARGET_FILE_DIR:DX_GAME>/Assets/data/jawiki_sdow-001_part3.sqlite"
        COMMAND ${CMAKE_COMMAND} -E rm -f "$<TARGET_FILE_DIR:DX_GAME>/Assets/data/jawiki_sdow.sqlite"
        COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_FILE_DIR:DX_GAME>/Assets/data/backup_old_db"
        COMMAND ${CMAKE_COMMAND} -E rm -f "$<TARGET_FILE_DIR:DX_GAME>/DX_GAME.lib" "$<TARGET_FILE_DIR:DX_GAME>/DX_GAME.exp"
        COMMENT "Deploying filtered assets for static release..."
    )
else()
    add_custom_command(TARGET DX_GAME POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/Assets $<TARGET_FILE_DIR:DX_GAME>/Assets
        COMMAND ${CMAKE_COMMAND} -E rm -f "$<TARGET_FILE_DIR:DX_GAME>/DX_GAME.lib" "$<TARGET_FILE_DIR:DX_GAME>/DX_GAME.exp"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/libs/assimp-6.0.2/assimp-vc143-mt.dll $<TARGET_FILE_DIR:DX_GAME>/assimp-vc143-mt.dll
        COMMENT "Deploying assets to output directory..."
    )
endif()

# テスト・開発ツール等の実行ファイルは tests/ に出力
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")

# シェーダーをビルド時にコンパイルしておき、起動・ロードのたびのコンパイル（計約2秒）を省く。
# 出力先へコピーした後に動かす。ソースが前回と同じなら何もしない（ShaderPrecompiled.h）。
add_executable(tool_shader_precompile tool_shader_precompile.cpp)
target_link_libraries(tool_shader_precompile PRIVATE d3dcompiler)
if(MSVC)
    target_compile_definitions(tool_shader_precompile PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(tool_shader_precompile PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_dependencies(DX_GAME tool_shader_precompile)
add_custom_command(TARGET DX_GAME POST_BUILD
    COMMAND $<TARGET_FILE:tool_shader_precompile> "$<TARGET_FILE_DIR:DX_GAME>/Assets/shaders"
    COMMENT "Precompiling shaders..."
)

if(EXISTS "${CMAKE_SOURCE_DIR}/tools/SkyboxGen.cpp")
    add_executable(SkyboxGen tools/SkyboxGen.cpp src/graphics/SkyboxTextureGenerator.cpp)
    target_precompile_headers(SkyboxGen REUSE_FROM wikigolf_pch)
    target_include_directories(SkyboxGen PRIVATE src)
    target_link_libraries(SkyboxGen
        d3d11
        dxguid
        windowscodecs
    )
    if(MSVC)
        target_compile_definitions(SkyboxGen PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                         -DWIN32_LEAN_AND_MEAN)
        target_compile_options(SkyboxGen PRIVATE /utf-8 /Zc:__cplusplus)
    endif()

    add_custom_command(TARGET SkyboxGen POST_BUILD
        COMMAND SkyboxGen "${CMAKE_SOURCE_DIR}/Assets/textures/runtime_skybox"
        COMMENT "Generating Skybox textures..."
    )
else()
    message(WARNING "tools/SkyboxGen.cpp not found; skipping SkyboxGen target.")
endif()

# Wiki記事の画像float+wrapレイアウトを実データで確認するプレビューツール（手動実行用）
if(EXISTS "${CMAKE_SOURCE_DIR}/tools/WikiImagePreview.cpp")
    add_executable(WikiImagePreview
        tools/WikiImagePreview.cpp
        src/graphics/Shader.cpp
        src/graphics/Mesh.cpp
        src/graphics/MeshPrimitives.cpp
        src/graphics/MeshPrimitivesTerrain.cpp
        src/graphics/TangentGenerator.cpp
        src/game/systems/WikiClient.cpp
        src/game/systems/WikiClientContent.cpp
        src/game/systems/WikiClientLinks.cpp
    )
    target_precompile_headers(WikiImagePreview REUSE_FROM wikigolf_pch)
    target_include_directories(WikiImagePreview PRIVATE src)
    target_link_libraries(WikiImagePreview
        d3d11
        d2d1
        dwrite
        dxguid
        windowscodecs
        winhttp
        d3dcompiler
        wikigolf_common
        wiki_texture_generator_common
        wiki_client_json_common
    )
    if(MSVC)
        target_compile_definitions(WikiImagePreview PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                              -DWIN32_LEAN_AND_MEAN)
        target_compile_options(WikiImagePreview PRIVATE /utf-8 /Zc:__cplusplus)
    endif()
endif()

# シンプルなユニットテスト（CupIn判定）
add_executable(test_cupin_utils test_cupin_utils.cpp)
target_precompile_headers(test_cupin_utils REUSE_FROM wikigolf_pch)
target_include_directories(test_cupin_utils PRIVATE src)
if(MSVC)
    target_compile_definitions(test_cupin_utils PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                        -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_cupin_utils PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME cupin_utils COMMAND test_cupin_utils)

# 着地後の倍速段階判定テスト
add_executable(test_ball_fast_forward_state test_ball_fast_forward_state.cpp)
target_precompile_headers(test_ball_fast_forward_state REUSE_FROM wikigolf_pch)
target_include_directories(test_ball_fast_forward_state PRIVATE src)
if(MSVC)
    target_compile_definitions(test_ball_fast_forward_state PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                                    -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_ball_fast_forward_state PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME ball_fast_forward_state COMMAND test_ball_fast_forward_state)

# ボール停止の連続時間判定と固定処理テスト
add_executable(test_ball_stop_rules test_ball_stop_rules.cpp)
target_precompile_headers(test_ball_stop_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_ball_stop_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_ball_stop_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                            -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_ball_stop_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME ball_stop_rules COMMAND test_ball_stop_rules)

# ローディングシーンのフェード計算テスト
add_executable(test_loading_scene_fade test_loading_scene_fade.cpp)
target_precompile_headers(test_loading_scene_fade REUSE_FROM wikigolf_pch)
target_include_directories(test_loading_scene_fade PRIVATE src)
if(MSVC)
    target_compile_definitions(test_loading_scene_fade PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                               -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_loading_scene_fade PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME loading_scene_fade COMMAND test_loading_scene_fade)

# ローディングシーンの進捗合成テスト
add_executable(test_loading_scene_progress test_loading_scene_progress.cpp)
target_precompile_headers(test_loading_scene_progress REUSE_FROM wikigolf_pch)
target_include_directories(test_loading_scene_progress PRIVATE src)
if(MSVC)
    target_compile_definitions(test_loading_scene_progress PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                                   -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_loading_scene_progress PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME loading_scene_progress COMMAND test_loading_scene_progress)

# コース紹介の概要整形・注目ホール選定テスト
add_executable(test_course_introduction_rules test_course_introduction_rules.cpp)
target_precompile_headers(test_course_introduction_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_course_introduction_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_course_introduction_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                                       -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_course_introduction_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME course_introduction_rules COMMAND test_course_introduction_rules)

# 記事到着時の紙とゴール案内の規則テスト
add_executable(test_goal_notice_rules test_goal_notice_rules.cpp)
target_precompile_headers(test_goal_notice_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_goal_notice_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_goal_notice_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                                          -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_goal_notice_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME goal_notice_rules COMMAND test_goal_notice_rules)

# 文字列トリミングテスト
add_executable(test_string_utils_trim test_string_utils_trim.cpp)
target_precompile_headers(test_string_utils_trim REUSE_FROM wikigolf_pch)
target_include_directories(test_string_utils_trim PRIVATE src)
target_link_libraries(test_string_utils_trim PRIVATE wikigolf_common)
if(MSVC)
    target_compile_definitions(test_string_utils_trim PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                              -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_string_utils_trim PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME string_utils_trim COMMAND test_string_utils_trim)

# マップビューのナビゲーション純粋関数テスト
add_executable(test_map_view_utils test_map_view_utils.cpp)
target_precompile_headers(test_map_view_utils REUSE_FROM wikigolf_pch)
target_include_directories(test_map_view_utils PRIVATE src)
if(MSVC)
    target_compile_definitions(test_map_view_utils PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                              -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_map_view_utils PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME map_view_utils COMMAND test_map_view_utils)

# UIImage のテクスチャ有無チェック
add_executable(test_ui_image_has_texture test_ui_image_has_texture.cpp)
target_precompile_headers(test_ui_image_has_texture REUSE_FROM wikigolf_pch)
target_include_directories(test_ui_image_has_texture PRIVATE src)
if(MSVC)
    target_compile_definitions(test_ui_image_has_texture PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                                 -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_ui_image_has_texture PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME ui_image_has_texture COMMAND test_ui_image_has_texture)

add_executable(test_post_process_readability test_post_process_readability.cpp)
target_precompile_headers(test_post_process_readability REUSE_FROM wikigolf_pch)
target_include_directories(test_post_process_readability PRIVATE src)
if(MSVC)
    target_compile_definitions(test_post_process_readability PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                                    -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_post_process_readability PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME post_process_readability COMMAND test_post_process_readability)

# WikiTextureGeneratorのリンク生成テスト
add_executable(test_wiki_texture_links test_wiki_texture_links.cpp)
target_precompile_headers(test_wiki_texture_links REUSE_FROM wikigolf_pch)
target_include_directories(test_wiki_texture_links PRIVATE src)
target_link_libraries(test_wiki_texture_links
    d3d11
    d2d1
    dwrite
    dxguid
    wikigolf_common
    wiki_texture_generator_common
)
if(MSVC)
    target_compile_definitions(test_wiki_texture_links PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                                -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_wiki_texture_links PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME wiki_texture_links COMMAND test_wiki_texture_links)

add_executable(test_physics_friction test_physics_friction.cpp)
target_precompile_headers(test_physics_friction REUSE_FROM wikigolf_pch)
target_include_directories(test_physics_friction PRIVATE src)
if(MSVC)
    target_compile_definitions(test_physics_friction PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                              -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_physics_friction PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME physics_friction COMMAND test_physics_friction)

add_executable(test_trajectory_simulation test_trajectory_simulation.cpp)
target_precompile_headers(test_trajectory_simulation REUSE_FROM wikigolf_pch)
target_include_directories(test_trajectory_simulation PRIVATE src)
if(MSVC)
    target_compile_definitions(test_trajectory_simulation PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                              -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_trajectory_simulation PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME trajectory_simulation COMMAND test_trajectory_simulation)

# ショット予測表示の道すじ計算・動き・配色
add_executable(test_shot_guide_path test_shot_guide_path.cpp)
target_precompile_headers(test_shot_guide_path REUSE_FROM wikigolf_pch)
target_include_directories(test_shot_guide_path PRIVATE src)
if(MSVC)
    target_compile_definitions(test_shot_guide_path PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                        -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_shot_guide_path PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME shot_guide_path COMMAND test_shot_guide_path)

# エイムピンの必要パワー逆算（高低差の織り込み）
add_executable(test_aim_pin_solver test_aim_pin_solver.cpp)
target_precompile_headers(test_aim_pin_solver REUSE_FROM wikigolf_pch)
target_include_directories(test_aim_pin_solver PRIVATE src)
if(MSVC)
    target_compile_definitions(test_aim_pin_solver PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                              -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_aim_pin_solver PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME aim_pin_solver COMMAND test_aim_pin_solver)

# エイムピン設置時の自動クラブ候補とパター経路傾斜判定
add_executable(test_aim_pin_club_selection test_aim_pin_club_selection.cpp)
target_precompile_headers(test_aim_pin_club_selection REUSE_FROM wikigolf_pch)
target_include_directories(test_aim_pin_club_selection PRIVATE src)
if(MSVC)
    target_compile_definitions(test_aim_pin_club_selection PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                                        -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_aim_pin_club_selection PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME aim_pin_club_selection COMMAND test_aim_pin_club_selection)

# クラブ変更・エイムピン設置時のカメラ構図調整
add_executable(test_camera_framing_rules test_camera_framing_rules.cpp)
target_precompile_headers(test_camera_framing_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_camera_framing_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_camera_framing_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                                    -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_camera_framing_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME camera_framing_rules COMMAND test_camera_framing_rules)

# 画面座標→ワールドのレイ構築と地形レイマーチング
add_executable(test_screen_raycast
    test_screen_raycast.cpp
    src/game/systems/WikiTerrainHeight.cpp)
target_precompile_headers(test_screen_raycast REUSE_FROM wikigolf_pch)
target_include_directories(test_screen_raycast PRIVATE src)
if(MSVC)
    target_compile_definitions(test_screen_raycast PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                              -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_screen_raycast PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME screen_raycast COMMAND test_screen_raycast)

add_executable(test_shot_gauge_rules test_shot_gauge_rules.cpp)
target_precompile_headers(test_shot_gauge_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_shot_gauge_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_shot_gauge_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                              -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_shot_gauge_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME shot_gauge_rules COMMAND test_shot_gauge_rules)

add_executable(test_par_rules test_par_rules.cpp)
target_precompile_headers(test_par_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_par_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_par_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                        -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_par_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME par_rules COMMAND test_par_rules)

add_executable(test_tutorial_guide_rules test_tutorial_guide_rules.cpp)
target_precompile_headers(test_tutorial_guide_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_tutorial_guide_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_tutorial_guide_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                                   -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_tutorial_guide_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME tutorial_guide_rules COMMAND test_tutorial_guide_rules)

add_executable(test_page_history_utils test_page_history_utils.cpp
                                       src/game/utils/PageHistoryUtils.cpp)
target_precompile_headers(test_page_history_utils REUSE_FROM wikigolf_pch)
target_include_directories(test_page_history_utils PRIVATE src)
if(MSVC)
    target_compile_definitions(test_page_history_utils PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                               -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_page_history_utils PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME page_history_utils COMMAND test_page_history_utils)

add_executable(test_terrain_generation test_terrain_generation.cpp
                                       src/game/systems/HtmlTerrainRules.cpp
                                       src/game/systems/TerrainGenerator.cpp
                                       src/game/systems/TerrainGeneratorMesh.cpp
                                       src/game/systems/TerrainGeneratorNoise.cpp
                                       src/game/systems/TerrainGeneratorLandforms.cpp
                                       src/game/systems/TerrainBackdrop.cpp
                                       src/game/systems/TerrainGeneratorPlatforms.cpp
                                       src/game/systems/TerrainGeneratorPostProcess.cpp
                                       src/graphics/TangentGenerator.cpp)
target_precompile_headers(test_terrain_generation REUSE_FROM wikigolf_pch)
target_include_directories(test_terrain_generation PRIVATE src)
if(MSVC)
    target_compile_definitions(test_terrain_generation PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                               -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_terrain_generation PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME terrain_generation COMMAND test_terrain_generation)

add_executable(test_grass_field_rules test_grass_field_rules.cpp)
target_precompile_headers(test_grass_field_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_grass_field_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_grass_field_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                           -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_grass_field_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME grass_field_rules COMMAND test_grass_field_rules)

add_executable(test_title_cinematic_math test_title_cinematic_math.cpp)
target_precompile_headers(test_title_cinematic_math REUSE_FROM wikigolf_pch)
target_include_directories(test_title_cinematic_math PRIVATE src)
if(MSVC)
    target_compile_definitions(test_title_cinematic_math PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                                   -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_title_cinematic_math PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME title_cinematic_math COMMAND test_title_cinematic_math)

add_executable(test_grass_field_builder
    test_grass_field_builder.cpp
    src/game/systems/GrassFieldBuilder.cpp)
target_precompile_headers(test_grass_field_builder REUSE_FROM wikigolf_pch)
target_include_directories(test_grass_field_builder PRIVATE src)
if(MSVC)
    target_compile_definitions(test_grass_field_builder PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                             -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_grass_field_builder PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME grass_field_builder COMMAND test_grass_field_builder)

add_executable(test_graphics_preset test_graphics_preset.cpp)
target_precompile_headers(test_graphics_preset REUSE_FROM wikigolf_pch)
target_include_directories(test_graphics_preset PRIVATE src)
if(MSVC)
    target_compile_definitions(test_graphics_preset PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                               -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_graphics_preset PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME graphics_preset COMMAND test_graphics_preset)

add_executable(test_anti_aliasing_mode test_anti_aliasing_mode.cpp)
target_precompile_headers(test_anti_aliasing_mode REUSE_FROM wikigolf_pch)
target_include_directories(test_anti_aliasing_mode PRIVATE src)
if(MSVC)
    target_compile_definitions(test_anti_aliasing_mode PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                               -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_anti_aliasing_mode PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME anti_aliasing_mode COMMAND test_anti_aliasing_mode)

add_executable(test_logger_warning_output test_logger_warning_output.cpp)
target_precompile_headers(test_logger_warning_output REUSE_FROM wikigolf_pch)
target_include_directories(test_logger_warning_output PRIVATE src)
target_link_libraries(test_logger_warning_output PRIVATE wikigolf_common)
if(MSVC)
    target_compile_definitions(test_logger_warning_output PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                                  -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_logger_warning_output PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME logger_warning_output COMMAND test_logger_warning_output)

# 警告・エラーだけを出すモード（製品版・体験版）の Logger.cpp を専用にコンパイルして確かめる
add_executable(test_logger_warnings_only test_logger_warnings_only.cpp src/core/Logger.cpp
                                         src/core/LogPrivacy.cpp)
target_precompile_headers(test_logger_warnings_only REUSE_FROM wikigolf_pch)
target_include_directories(test_logger_warnings_only PRIVATE src)
target_compile_definitions(test_logger_warnings_only PRIVATE WIKIGOLF_LOG_WARNINGS_ONLY=1)
if(MSVC)
    target_compile_definitions(test_logger_warnings_only PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                                 -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_logger_warnings_only PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME logger_warnings_only COMMAND test_logger_warnings_only)

# 配布ビルドのログから個人情報を伏せる処理
add_executable(test_log_privacy test_log_privacy.cpp src/core/LogPrivacy.cpp)
target_include_directories(test_log_privacy PRIVATE src)
if(MSVC)
    target_compile_definitions(test_log_privacy PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                        -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_log_privacy PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME log_privacy COMMAND test_log_privacy)

# --- Additional Refactored Unit Tests ---

add_executable(test_wiki_texture_generation
    test_wiki_texture_generation.cpp)
target_precompile_headers(test_wiki_texture_generation REUSE_FROM wikigolf_pch)
target_include_directories(test_wiki_texture_generation PRIVATE src)
target_link_libraries(test_wiki_texture_generation d3d11 d2d1 dwrite dxguid wikigolf_common wiki_texture_generator_common)
if(MSVC)
    target_compile_definitions(test_wiki_texture_generation PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_wiki_texture_generation PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME wiki_texture_generation COMMAND test_wiki_texture_generation)

add_executable(test_text_renderer_lifecycle
    test_text_renderer_lifecycle.cpp
    src/graphics/TextRenderer.cpp
    src/graphics/TextRendererImage.cpp
    src/graphics/TextRendererText.cpp
    src/graphics/TextRendererRaster.cpp)
target_precompile_headers(test_text_renderer_lifecycle REUSE_FROM wikigolf_pch)
target_include_directories(test_text_renderer_lifecycle PRIVATE src)
target_link_libraries(test_text_renderer_lifecycle d3d11 d2d1 dwrite dxguid windowscodecs ole32 wikigolf_common)
if(MSVC)
    target_compile_definitions(test_text_renderer_lifecycle PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_text_renderer_lifecycle PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME text_renderer_lifecycle COMMAND test_text_renderer_lifecycle)

add_executable(test_resource_manager_rules
    test_resource_manager_rules.cpp
    src/resources/ResourceManager.cpp
    src/resources/ResourceManagerTextures.cpp
    src/resources/ResourceManagerMeshes.cpp
    src/resources/ResourceManagerShaders.cpp
    src/graphics/FbxLoader.cpp
    src/graphics/ObjLoader.cpp
    src/graphics/Mesh.cpp
    src/graphics/MeshPrimitives.cpp
    src/graphics/MeshPrimitivesTerrain.cpp
    src/graphics/TangentGenerator.cpp
    src/graphics/Shader.cpp)
target_precompile_headers(test_resource_manager_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_resource_manager_rules PRIVATE src libs/assimp-6.0.2/include)
target_link_directories(test_resource_manager_rules PRIVATE libs/assimp-6.0.2 libs/assimp-6.0.2/static)
target_link_libraries(test_resource_manager_rules d3d11 dxguid windowscodecs d3dcompiler ${ASSIMP_LIBRARIES} wikigolf_common)
if(MSVC)
    target_compile_definitions(test_resource_manager_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_resource_manager_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
if(NOT WIKIGOLF_STATIC_BUILD)
    # DLL版の assimp を使うので、テストの実行ファイルの隣にも置く(無いと起動できない)。
    add_custom_command(TARGET test_resource_manager_rules POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${CMAKE_SOURCE_DIR}/libs/assimp-6.0.2/assimp-vc143-mt.dll
                $<TARGET_FILE_DIR:test_resource_manager_rules>/assimp-vc143-mt.dll)
endif()
add_test(NAME resource_manager_rules COMMAND test_resource_manager_rules
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

add_executable(test_mesh_primitives_rules
    test_mesh_primitives_rules.cpp
    src/graphics/Mesh.cpp
    src/graphics/MeshPrimitives.cpp
    src/graphics/MeshPrimitivesTerrain.cpp
    src/graphics/TangentGenerator.cpp)
target_precompile_headers(test_mesh_primitives_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_mesh_primitives_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_mesh_primitives_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_mesh_primitives_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME mesh_primitives_rules COMMAND test_mesh_primitives_rules)

add_executable(test_terrain_layout_rules
    test_terrain_layout_rules.cpp
    src/game/systems/TerrainLayoutRules.cpp
    src/game/systems/TerrainObstacleLayout.cpp)
target_precompile_headers(test_terrain_layout_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_terrain_layout_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_terrain_layout_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_terrain_layout_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME terrain_layout_rules COMMAND test_terrain_layout_rules)

add_executable(test_slope_visualization_mesh_builder
    test_slope_visualization_mesh_builder.cpp
    src/game/systems/SlopeVisualizationMeshBuilder.cpp)
target_precompile_headers(test_slope_visualization_mesh_builder REUSE_FROM wikigolf_pch)
target_include_directories(test_slope_visualization_mesh_builder PRIVATE src)
if(MSVC)
    target_compile_definitions(test_slope_visualization_mesh_builder PRIVATE
        -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_slope_visualization_mesh_builder PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME slope_visualization_mesh_builder
         COMMAND test_slope_visualization_mesh_builder)

add_executable(test_scene_entity_lifecycle
    test_scene_entity_lifecycle.cpp
    src/core/Scene.cpp)
target_precompile_headers(test_scene_entity_lifecycle REUSE_FROM wikigolf_pch)
target_include_directories(test_scene_entity_lifecycle PRIVATE src)
target_link_libraries(test_scene_entity_lifecycle PRIVATE wikigolf_common)
if(MSVC)
    target_compile_definitions(test_scene_entity_lifecycle PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_scene_entity_lifecycle PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME scene_entity_lifecycle COMMAND test_scene_entity_lifecycle)

# シーン遷移の窓口（同じフレームの複数要求・OnEnter/OnExit 中の要求）
add_executable(test_scene_switch
    test_scene_switch.cpp
    src/core/Scene.cpp)
target_precompile_headers(test_scene_switch REUSE_FROM wikigolf_pch)
target_include_directories(test_scene_switch PRIVATE src)
target_link_libraries(test_scene_switch PRIVATE wikigolf_common)
if(MSVC)
    target_compile_definitions(test_scene_switch PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_scene_switch PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME scene_switch COMMAND test_scene_switch)

add_executable(test_wiki_golf_hud_lifecycle
    test_wiki_golf_hud_lifecycle.cpp
    src/game/controllers/WikiGolfHUD.cpp
    src/game/controllers/hud/ClubSelectionPanel.cpp
    src/game/controllers/hud/CourseInfoPanel.cpp
    src/game/controllers/hud/HudStyles.cpp
    src/game/controllers/hud/MinimapDecorationPanel.cpp
    src/game/controllers/hud/ShotGaugePanel.cpp
    src/game/controllers/hud/ShotGaugePanelUpdate.cpp
    src/game/controllers/hud/ShotGaugePanelVisibility.cpp
    src/game/controllers/hud/WindPanel.cpp
    src/game/ui/UiParts.cpp
    # ClubSelectionPanel がクラブ名の幅を測るため
    src/graphics/TextRenderer.cpp
    src/graphics/TextRendererImage.cpp
    src/graphics/TextRendererText.cpp
    src/graphics/TextRendererRaster.cpp)
target_precompile_headers(test_wiki_golf_hud_lifecycle REUSE_FROM wikigolf_pch)
target_include_directories(test_wiki_golf_hud_lifecycle PRIVATE src)
target_link_libraries(test_wiki_golf_hud_lifecycle PRIVATE d3d11 d2d1 dwrite dxguid windowscodecs ole32 wikigolf_common)
if(MSVC)
    target_compile_definitions(test_wiki_golf_hud_lifecycle PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_wiki_golf_hud_lifecycle PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME wiki_golf_hud_lifecycle COMMAND test_wiki_golf_hud_lifecycle)

# HUDパネルが使う文字・画像・ゲージ部品の作成・書き換え・破棄
add_executable(test_ui_parts
    test_ui_parts.cpp
    src/game/ui/UiParts.cpp)
target_precompile_headers(test_ui_parts REUSE_FROM wikigolf_pch)
target_include_directories(test_ui_parts PRIVATE src)
target_link_libraries(test_ui_parts PRIVATE wikigolf_common)
if(MSVC)
    target_compile_definitions(test_ui_parts PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_ui_parts PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME ui_parts COMMAND test_ui_parts)

add_executable(test_wiki_page_layout
    test_wiki_page_layout.cpp
    src/game/scenes/AsyncPathEvaluator.cpp
    src/game/scenes/HolePlacementPlanner.cpp
    src/game/scenes/HoleVisualRules.cpp
    src/game/scenes/PageLinkSelector.cpp
    src/game/scenes/TutorialCourseLayout.cpp
    src/game/systems/WikiShortestPath.cpp
    src/game/systems/WikiShortestPathSearch.cpp
    src/game/systems/WikiShortestPathDistances.cpp
    src/game/systems/WikiShortestPathPopular.cpp
    src/game/systems/WikiLinkGraph.cpp)
target_precompile_headers(test_wiki_page_layout REUSE_FROM wikigolf_pch)
target_include_directories(test_wiki_page_layout PRIVATE src)
target_link_libraries(test_wiki_page_layout PRIVATE wikigolf_common wikigolf_zstd)
if(MSVC)
    target_compile_definitions(test_wiki_page_layout PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_wiki_page_layout PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME wiki_page_layout COMMAND test_wiki_page_layout)

add_executable(test_wiki_client_json
    test_wiki_client_json.cpp)
target_precompile_headers(test_wiki_client_json REUSE_FROM wikigolf_pch)
target_include_directories(test_wiki_client_json PRIVATE src)
target_link_libraries(test_wiki_client_json PRIVATE wikigolf_common wiki_client_json_common)
if(MSVC)
    target_compile_definitions(test_wiki_client_json PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_wiki_client_json PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME wiki_client_json COMMAND test_wiki_client_json)

add_library(game_juice_time_impl STATIC
    src/game/systems/GameJuiceSystem.cpp
    src/game/systems/GameJuiceSystemCelebration.cpp
    src/game/systems/GameJuiceSystemEnvironment.cpp
    src/game/systems/GameJuiceSystemEnvironmentUpdate.cpp
    src/game/systems/GameJuiceSystemImpact.cpp
    src/game/systems/GameJuiceSystemSurface.cpp
    src/game/systems/GameJuiceSystemTrail.cpp)
target_include_directories(game_juice_time_impl PRIVATE src)
target_link_libraries(game_juice_time_impl PRIVATE wikigolf_common)
if(MSVC)
    target_compile_definitions(game_juice_time_impl PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(game_juice_time_impl PRIVATE /utf-8 /Zc:__cplusplus)
endif()

add_executable(test_game_juice_time test_game_juice_time.cpp)
target_precompile_headers(test_game_juice_time REUSE_FROM wikigolf_pch)
target_include_directories(test_game_juice_time PRIVATE src)
if(MSVC)
    target_compile_definitions(test_game_juice_time PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_game_juice_time PRIVATE /utf-8 /Zc:__cplusplus)
endif()
target_link_libraries(test_game_juice_time d3d11 d2d1 dwrite windowscodecs dxguid dinput8 user32 gdi32 ole32 shlwapi winmm game_juice_time_impl)
add_test(NAME game_juice_time COMMAND test_game_juice_time)

add_executable(test_particle_rendering test_particle_rendering.cpp)
target_link_libraries(test_particle_rendering PRIVATE d3d11 d3dcompiler)
if(MSVC)
    target_compile_definitions(test_particle_rendering PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(test_particle_rendering PRIVATE /utf-8)
endif()
add_test(NAME particle_rendering COMMAND test_particle_rendering
    "${CMAKE_SOURCE_DIR}/Assets/shaders" "${CMAKE_BINARY_DIR}/particle-preview.bmp")

add_executable(test_physics_system_rules
    test_physics_system_rules.cpp
    src/game/systems/PhysicsSystemCollision.cpp
    src/game/systems/PhysicsSystemSpatial.cpp)
target_precompile_headers(test_physics_system_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_physics_system_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_physics_system_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_physics_system_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME physics_system_rules COMMAND test_physics_system_rules)

add_executable(test_run_system test_run_system.cpp)
target_precompile_headers(test_run_system REUSE_FROM wikigolf_pch)
target_include_directories(test_run_system PRIVATE src)
target_link_libraries(test_run_system PRIVATE wikigolf_common)
if(MSVC)
    target_compile_definitions(test_run_system PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_run_system PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME run_system COMMAND test_run_system)

# 物理は音・演出・実績へ依存しないため、物理本体のソースだけでリンクできる
add_executable(test_physics_events
    test_physics_events.cpp
    src/game/systems/PhysicsSystem.cpp
    src/game/systems/PhysicsSystemCollision.cpp
    src/game/systems/PhysicsSystemSimulation.cpp
    src/game/systems/PhysicsSystemSpatial.cpp
    src/game/systems/PhysicsSystemStaticCollision.cpp
    src/core/Profiler.cpp
    src/core/ProfilerMetrics.cpp
    src/core/ProfilerReports.cpp)
target_precompile_headers(test_physics_events REUSE_FROM wikigolf_pch)
target_include_directories(test_physics_events PRIVATE src)
target_link_libraries(test_physics_events PRIVATE psapi wikigolf_common)
if(MSVC)
    target_compile_definitions(test_physics_events PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_physics_events PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME physics_events COMMAND test_physics_events)

# 音や演出を決める規則は副作用がないため、AudioSystem などをリンクせずにテストできる
add_executable(test_ball_reactions
    test_ball_reactions.cpp
    src/game/systems/BallReactionRules.cpp)
target_precompile_headers(test_ball_reactions REUSE_FROM wikigolf_pch)
target_include_directories(test_ball_reactions PRIVATE src)
if(MSVC)
    target_compile_definitions(test_ball_reactions PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_ball_reactions PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME ball_reactions COMMAND test_ball_reactions)

# 入力とゲージの進行は音・HUD・実績に依存しないため、ShotController 本体と入力だけでリンクできる
add_executable(test_shot_controller
    test_shot_controller.cpp
    src/game/controllers/ShotController.cpp
    src/game/controllers/ShotFeedbackRules.cpp
    src/core/Input.cpp
    src/core/Logger.cpp)
target_precompile_headers(test_shot_controller REUSE_FROM wikigolf_pch)
target_include_directories(test_shot_controller PRIVATE src)
if(MSVC)
    target_compile_definitions(test_shot_controller PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_shot_controller PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME shot_controller COMMAND test_shot_controller)

add_executable(test_graphics_device_settings test_graphics_device_settings.cpp)
target_precompile_headers(test_graphics_device_settings REUSE_FROM wikigolf_pch)
target_include_directories(test_graphics_device_settings PRIVATE src)
if(MSVC)
    target_compile_definitions(test_graphics_device_settings PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_graphics_device_settings PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME graphics_device_settings COMMAND test_graphics_device_settings)

# Wikimediaへの再試行規則
add_executable(test_wiki_request_policy test_wiki_request_policy.cpp)
target_compile_features(test_wiki_request_policy PRIVATE cxx_std_20)
add_test(NAME wiki_request_policy COMMAND test_wiki_request_policy)

# 実際のWikipediaに接続する手動確認（ネットワークに依存するためctestには含めない）
if(WIKIGOLF_HTML_COURSES)
    add_executable(test_wiki_client_live EXCLUDE_FROM_ALL
        test_wiki_client_live.cpp
        src/game/systems/WikiClient.cpp
        src/game/systems/WikiClientContent.cpp
        src/game/systems/WikiClientLinks.cpp
        src/game/systems/WikiClientJson.cpp
        src/game/systems/WikiClientJsonHtml.cpp)
    target_include_directories(test_wiki_client_live PRIVATE src)
    target_link_libraries(test_wiki_client_live PRIVATE wikigolf_common wiki_html winhttp)
    target_compile_features(test_wiki_client_live PRIVATE cxx_std_20)
    target_compile_definitions(test_wiki_client_live PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_wiki_client_live PRIVATE /utf-8 /Zc:__cplusplus)
endif()

# 記事フィルターの判定とカップ選択への適用
add_executable(test_content_filter
    test_content_filter.cpp
    src/game/scenes/PageLinkSelector.cpp)
target_precompile_headers(test_content_filter REUSE_FROM wikigolf_pch)
target_include_directories(test_content_filter PRIVATE src)
target_link_libraries(test_content_filter PRIVATE wikigolf_common)
if(MSVC)
    target_compile_definitions(test_content_filter PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_content_filter PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME content_filter COMMAND test_content_filter
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# リンクグラフ（読み込み・タイトル検索・手数の計算）と最短経路のテスト
add_executable(test_wiki_link_graph
    test_wiki_link_graph.cpp
    src/game/systems/WikiLinkGraph.cpp
    src/game/systems/WikiShortestPath.cpp
    src/game/systems/WikiShortestPathSearch.cpp
    src/game/systems/WikiShortestPathDistances.cpp
    src/game/systems/WikiShortestPathPopular.cpp)
target_include_directories(test_wiki_link_graph PRIVATE src)
target_link_libraries(test_wiki_link_graph PRIVATE wikigolf_common wikigolf_zstd)
if(MSVC)
    target_compile_definitions(test_wiki_link_graph PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_wiki_link_graph PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME wiki_link_graph COMMAND test_wiki_link_graph)
# 同梱の実データでゲームと同じ呼び方を試す（LFS の実体が無ければ飛ばす）
add_test(NAME wiki_link_graph_real_data
         COMMAND test_wiki_link_graph Assets/data/jawiki.linkgraph
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(wiki_link_graph_real_data PROPERTIES SKIP_RETURN_CODE 77)

add_executable(test_display_settings_rules
    test_display_settings_rules.cpp
    src/core/DisplaySettings.cpp
    src/core/DisplaySettingsPersistence.cpp
    src/core/DisplaySettingsQuality.cpp
    src/core/DisplaySettingsWindow.cpp
    src/graphics/GraphicsDevice.cpp
    src/graphics/GraphicsDeviceAdapter.cpp
    src/graphics/GraphicsDeviceState.cpp
    src/graphics/GraphicsDeviceTargets.cpp
    src/graphics/GraphicsDeviceTemporal.cpp
    src/graphics/DlssUpscaler.cpp
    src/graphics/Shader.cpp)
target_precompile_headers(test_display_settings_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_display_settings_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_display_settings_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_display_settings_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
target_link_libraries(test_display_settings_rules d3d11 d2d1 dwrite windowscodecs dxguid dinput8 user32 gdi32 ole32 shlwapi winmm wikigolf_common)
add_test(NAME display_settings_rules COMMAND test_display_settings_rules)

add_executable(test_wiki_terrain_height
    test_wiki_terrain_height.cpp
    src/game/systems/WikiTerrainHeight.cpp)
target_precompile_headers(test_wiki_terrain_height REUSE_FROM wikigolf_pch)
target_include_directories(test_wiki_terrain_height PRIVATE src)
if(MSVC)
    target_compile_definitions(test_wiki_terrain_height PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_wiki_terrain_height PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME wiki_terrain_height COMMAND test_wiki_terrain_height)

add_executable(test_daily_challenge_rules test_daily_challenge_rules.cpp)
target_precompile_headers(test_daily_challenge_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_daily_challenge_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_daily_challenge_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_daily_challenge_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME daily_challenge_rules COMMAND test_daily_challenge_rules)

add_executable(test_playfab_rules
    test_playfab_rules.cpp
    src/game/systems/PlayFabClientJson.cpp)
target_precompile_headers(test_playfab_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_playfab_rules PRIVATE src)
target_link_libraries(test_playfab_rules PRIVATE wiki_client_json_common)
if(MSVC)
    target_compile_definitions(test_playfab_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_playfab_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME playfab_rules COMMAND test_playfab_rules)

add_executable(test_achievement_rules test_achievement_rules.cpp)
target_precompile_headers(test_achievement_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_achievement_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_achievement_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_achievement_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME achievement_rules COMMAND test_achievement_rules)

add_executable(test_return_penalty_rules test_return_penalty_rules.cpp)
target_precompile_headers(test_return_penalty_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_return_penalty_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_return_penalty_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_return_penalty_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME return_penalty_rules COMMAND test_return_penalty_rules)

add_executable(test_flag_fade_rules test_flag_fade_rules.cpp)
target_precompile_headers(test_flag_fade_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_flag_fade_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_flag_fade_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_flag_fade_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME flag_fade_rules COMMAND test_flag_fade_rules)

add_executable(test_hole_visual_rules
    test_hole_visual_rules.cpp
    src/game/scenes/HoleVisualRules.cpp)
target_precompile_headers(test_hole_visual_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_hole_visual_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_hole_visual_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX
                                                                    -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_hole_visual_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME hole_visual_rules COMMAND test_hole_visual_rules)

add_executable(test_occlusion_fade_rules test_occlusion_fade_rules.cpp)
target_precompile_headers(test_occlusion_fade_rules REUSE_FROM wikigolf_pch)
target_include_directories(test_occlusion_fade_rules PRIVATE src)
if(MSVC)
    target_compile_definitions(test_occlusion_fade_rules PRIVATE -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
    target_compile_options(test_occlusion_fade_rules PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME occlusion_fade_rules COMMAND test_occlusion_fade_rules)

add_executable(test_frame_dt_clamp test_frame_dt_clamp.cpp)
target_include_directories(test_frame_dt_clamp PRIVATE src)
if(MSVC)
    target_compile_options(test_frame_dt_clamp PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME frame_dt_clamp COMMAND test_frame_dt_clamp)

wikigolf_add_debug_tests()

# 紹介画像用に、記事HTMLからコース（記事テクスチャ・地形）をゲームと同じ手順で生成して書き出すツール（手動実行用）
if(TARGET wiki_html AND EXISTS "${CMAKE_SOURCE_DIR}/tools/CoursePreviewDump.cpp")
    add_executable(CoursePreviewDump EXCLUDE_FROM_ALL
        tools/CoursePreviewDump.cpp
        src/game/scenes/PageLinkSelector.cpp
        src/game/systems/HtmlTerrainRules.cpp
        src/game/systems/TerrainGenerator.cpp
        src/game/systems/TerrainGeneratorLandforms.cpp
        src/game/systems/TerrainGeneratorMesh.cpp
        src/game/systems/TerrainGeneratorNoise.cpp
        src/game/systems/TerrainGeneratorPlatforms.cpp
        src/game/systems/TerrainGeneratorPostProcess.cpp
        src/game/systems/TerrainLayoutRules.cpp
        src/graphics/Mesh.cpp
        src/graphics/TangentGenerator.cpp
        src/graphics/WikiTextureGenerator.cpp
        src/graphics/WikiTextureGeneratorHtml.cpp
        src/graphics/WikiTextureGeneratorDecode.cpp
        src/graphics/WikiTextureGeneratorLayout.cpp
        src/graphics/WikiTextureGeneratorRendering.cpp)
    target_include_directories(CoursePreviewDump PRIVATE src)
    target_compile_definitions(CoursePreviewDump PRIVATE WIKIGOLF_HTML_COURSES=1
        UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(CoursePreviewDump PRIVATE wiki_html wikigolf_common
        d3d11 d2d1 dwrite dxguid windowscodecs ole32 d3dcompiler)
    if(MSVC)
        target_compile_options(CoursePreviewDump PRIVATE /utf-8 /Zc:__cplusplus)
    endif()
endif()
