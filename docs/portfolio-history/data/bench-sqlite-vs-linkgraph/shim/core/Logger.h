#pragma once
// ベンチ用スタブ。ゲーム本体の Logger の代わりに、LOG_* を何もしないマクロにする。
// （引数は評価されない。ログ出力の時間はどちらの版からも除かれる）
#define LOG_DEBUG(Category, Fmt, ...) ((void)0)
#define LOG_INFO(Category, Fmt, ...) ((void)0)
#define LOG_WARN(Category, Fmt, ...) ((void)0)
#define LOG_ERROR(Category, Fmt, ...) ((void)0)
