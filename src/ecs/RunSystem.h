#pragma once
/**
 * @file RunSystem.h
 * @brief 関数の引数の型を見て、必要なものを world から取り出して呼ぶ
 * @details システムは World や GameContext を受け取らず、触るものだけを引数に書く。
 *          引数に書いたものだけ触れ、const を付けたものは読むだけになる。
*/

#include "EntitiesWith.h"
#include "Events.h"
#include "World.h"
#include "../core/Logger.h"
#include <cstddef>
#include <optional>
#include <tuple>
#include <type_traits>
#include <typeinfo>
#include <utility>

namespace ecs {

namespace detail {

template <typename T> struct IsEntitiesWith : std::false_type {};
template <typename... Ts>
struct IsEntitiesWith<EntitiesWith<Ts...>> : std::true_type {};

template <typename T> struct IsEvents : std::false_type {};
template <typename T> struct IsEvents<Events<T>> : std::true_type {};

template <typename Signature> struct SystemSignature;
template <typename R, typename... Args> struct SystemSignature<R(Args...)> {
  using ArgsTuple = std::tuple<Args...>;
};
template <typename R, typename... Args>
struct SystemSignature<R(Args...) noexcept> {
  using ArgsTuple = std::tuple<Args...>;
};

/** @brief world から取り出した引数を、呼ぶ時まで預かる入れ物の型*/
template <typename Arg> auto MakeHolder() {
  using Plain = std::remove_cv_t<std::remove_reference_t<Arg>>;
  if constexpr (std::is_lvalue_reference_v<Arg> && IsEntitiesWith<Plain>::value) {
    static_assert(kAlwaysFalse<Arg>,
                  "EntitiesWith は参照ではなく値渡しで受け取る");
  } else if constexpr (IsEntitiesWith<Plain>::value && !std::is_reference_v<Arg>) {
    return std::optional<Plain>{};
  } else if constexpr (std::is_pointer_v<Arg>) {
    return Arg{};
  } else if constexpr (std::is_lvalue_reference_v<Arg>) {
    return static_cast<std::remove_reference_t<Arg> *>(nullptr);
  } else {
    static_assert(kAlwaysFalse<Arg>,
                  "RunSystem が world から渡せない引数がある。呼ぶ側が渡す引数の数が足りないか、"
                  "引数が EntitiesWith(値) / Events<T>& / T& / T* のどれでもない");
  }
}

template <typename Arg> using Holder = decltype(MakeHolder<Arg>());

/** @brief 必須の共有データが無いことを、型ごとに1回だけ記録する*/
template <typename T> void LogMissingGlobalOnce() {
  static bool logged = false;
  if (logged) {
    return;
  }
  logged = true;
  LOG_ERROR("RunSystem", "required global data is missing: {}", typeid(T).name());
}

/** @brief 引数1つ分を world から取り出す。取り出せなければ false*/
template <typename Arg> bool Fetch(World &world, Holder<Arg> &holder) {
  using Plain = std::remove_cv_t<std::remove_reference_t<Arg>>;
  if constexpr (IsEntitiesWith<Plain>::value) {
    holder.emplace(world);
    return true;
  } else if constexpr (std::is_pointer_v<Arg>) {
    using Pointee = std::remove_cv_t<std::remove_pointer_t<Arg>>;
    holder = world.GetGlobal<Pointee>();
    return true;
  } else if constexpr (IsEvents<Plain>::value) {
    auto *events = world.GetGlobal<Plain>();
    if (!events) {
      world.SetGlobal(Plain{});
      events = world.GetGlobal<Plain>();
    }
    holder = events;
    return true;
  } else {
    holder = world.GetGlobal<Plain>();
    if (!holder) {
      LogMissingGlobalOnce<Plain>();
      return false;
    }
    return true;
  }
}

/** @brief 預かった入れ物から、関数へ渡す形に戻す*/
template <typename Arg> decltype(auto) Pass(Holder<Arg> &holder) {
  using Plain = std::remove_cv_t<std::remove_reference_t<Arg>>;
  if constexpr (IsEntitiesWith<Plain>::value) {
    return Plain(*holder);
  } else if constexpr (std::is_pointer_v<Arg>) {
    return static_cast<Arg>(holder);
  } else {
    return static_cast<Arg>(*holder);
  }
}

template <typename Fn, typename ArgsTuple, std::size_t Offset,
          std::size_t... Indices, typename... CallerArgs>
bool Run(World &world, Fn &fn, std::index_sequence<Indices...>,
         CallerArgs &&...callerArgs) {
  std::tuple<Holder<std::tuple_element_t<Offset + Indices, ArgsTuple>>...>
      holders;
  const bool fetched =
      (true && ... &&
       Fetch<std::tuple_element_t<Offset + Indices, ArgsTuple>>(
           world, std::get<Indices>(holders)));
  if (!fetched) {
    return false;
  }
  fn(std::forward<CallerArgs>(callerArgs)...,
     Pass<std::tuple_element_t<Offset + Indices, ArgsTuple>>(
         std::get<Indices>(holders))...);
  return true;
}

} // namespace detail

/**
 * @brief fn の引数のうち先頭 sizeof...(callerArgs) 個を呼ぶ側が渡し、残りを world から渡して呼ぶ
 * @details world から渡せる引数は、EntitiesWith(値渡し)、Events<T>& / const Events<T>&
 *          (なければ空のものを作る)、T& / const T&(必須の共有データ)、T* / const T*
 *          (なくてもよい共有データ)。
 * @return 必須の共有データが world になく fn を呼ばなかった場合は false
*/
template <typename Fn, typename... CallerArgs>
bool RunSystem(World &world, Fn &&fn, CallerArgs &&...callerArgs) {
  using Signature = detail::SystemSignature<
      std::remove_pointer_t<std::decay_t<Fn>>>;
  using ArgsTuple = typename Signature::ArgsTuple;
  constexpr std::size_t kCallerCount = sizeof...(CallerArgs);
  constexpr std::size_t kTotalCount = std::tuple_size_v<ArgsTuple>;
  static_assert(kCallerCount <= kTotalCount,
                "RunSystem に渡した引数が、関数の引数より多い");
  auto function = fn;
  return detail::Run<decltype(function), ArgsTuple, kCallerCount>(
      world, function, std::make_index_sequence<kTotalCount - kCallerCount>{},
      std::forward<CallerArgs>(callerArgs)...);
}

} // namespace ecs
