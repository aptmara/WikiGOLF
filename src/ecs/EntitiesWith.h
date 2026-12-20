#pragma once
/**
 * @file EntitiesWith.h
 * @brief 指定した部品を持つエンティティだけを読み書きする窓口
 * @details 関数の引数に書いた部品だけに触れる。const T と書いた部品は読み取り専用になる。
 *          作った時点のコンポーネントプールを見ているので、関数の呼び出しの間だけ使い、
 *          メンバなどに持ち続けないこと。
*/

#include "Entity.h"
#include "View.h"
#include "World.h"
#include <tuple>
#include <type_traits>

namespace ecs {

namespace detail {

template <typename> inline constexpr bool kAlwaysFalse = false;

/** @brief Ts の中から、const を除いて T と同じ型の要素を探して返す*/
template <typename T, typename... Ts> struct FindListed;

template <typename T, typename First, typename... Rest>
struct FindListed<T, First, Rest...> {
  using type = std::conditional_t<
      std::is_same_v<std::remove_const_t<T>, std::remove_const_t<First>>, First,
      typename FindListed<T, Rest...>::type>;
};

template <typename T> struct FindListed<T> {
  using type = void;
};

} // namespace detail

/**
 * @brief Ts をすべて持つエンティティの一覧
 * @tparam Ts 触る部品の型。読むだけの部品には const を付ける。
*/
template <typename... Ts> class EntitiesWith {
  static_assert(sizeof...(Ts) > 0, "EntitiesWith には部品を1つ以上書く");

public:
  explicit EntitiesWith(World &world)
      : m_pools(world.FindPool<std::remove_const_t<Ts>>()...) {}

  /**
   * @brief Ts をすべて持つエンティティを順に回す
   * @param func (Entity, Ts&...) を受け取る関数。const T の部品は const T& で渡る。
  */
  template <typename Func> void Each(Func &&func) const {
    View<std::remove_const_t<Ts>...> view(
        std::get<ComponentPool<std::remove_const_t<Ts>> *>(m_pools)...);
    view.Each([&](Entity entity, std::remove_const_t<Ts> &...components) {
      func(entity, static_cast<Ts &>(components)...);
    });
  }

  /**
   * @brief 一覧に書いた型の部品を1つ引く
   * @return 持っていなければ nullptr。一覧に const T と書いた型は const T* になる。
  */
  template <typename T> auto *Get(Entity entity) const {
    using Listed = typename detail::FindListed<T, Ts...>::type;
    static_assert(!std::is_void_v<Listed>,
                  "EntitiesWith の一覧に書いていない型は Get できない");
    auto *pool = std::get<ComponentPool<std::remove_const_t<Listed>> *>(m_pools);
    using Result = Listed *;
    if (!pool) {
      return static_cast<Result>(nullptr);
    }
    return static_cast<Result>(pool->Get(entity));
  }

  /** @brief 一覧の部品をすべて持っているか*/
  bool Contains(Entity entity) const {
    return std::apply(
        [&](auto *...pools) { return (... && (pools && pools->Has(entity))); },
        m_pools);
  }

private:
  std::tuple<ComponentPool<std::remove_const_t<Ts>> *...> m_pools;
};

} // namespace ecs
