#pragma once
/**
 * @file Events.h
 * @brief システム間で「何が起きたか」を渡す出来事の置き場
 * @details world の共有データとして置く。消すのは書く側のシステムで、
 *          毎回の処理のはじめに Clear() する。自動では消えない。
 *          読む側は、同じフレームで書く側が走ったあとにだけ呼ぶこと。
 *          書く側が走らなかったフレームに読むと、前回の出来事を読み直してしまう。
*/

#include <utility>
#include <vector>

namespace ecs {

template <typename T> class Events {
public:
  void Send(T event) { m_events.push_back(std::move(event)); }
  void Clear() { m_events.clear(); }
  bool Empty() const { return m_events.empty(); }

  auto begin() const { return m_events.begin(); }
  auto end() const { return m_events.end(); }

private:
  std::vector<T> m_events;
};

} // namespace ecs
