#include "src/ecs/EntitiesWith.h"
#include "src/ecs/Events.h"
#include "src/ecs/RunSystem.h"
#include "src/ecs/World.h"
#include <cstdlib>
#include <iostream>
#include <memory>
#include <type_traits>
#include <vector>

#define CHECK_TRUE(condition, message)                                         \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::cerr << "[FAIL] " << message << "\n";                             \
      std::exit(1);                                                            \
    }                                                                          \
    std::cout << "[PASS] " << message << "\n";                               \
  } while (0)

namespace {

struct Position {
  float x = 0.0f;
};
struct Velocity {
  float x = 0.0f;
};
struct Mass {
  float value = 1.0f;
};

struct Settings {
  int level = 0;
};
struct Extra {
  int value = 0;
};
struct Counter {
  int calls = 0;
};
struct Hit {
  int id = 0;
};
struct MoveOnly {
  int value = 0;
  MoveOnly() = default;
  MoveOnly(MoveOnly &&) = default;
  MoveOnly &operator=(MoveOnly &&) = default;
  MoveOnly(const MoveOnly &) = delete;
  MoveOnly &operator=(const MoveOnly &) = delete;
};

static_assert(std::is_same_v<
                  decltype(std::declval<ecs::EntitiesWith<Position, const Mass>>()
                               .Get<Mass>(ecs::NULL_ENTITY)),
                  const Mass *>,
              "const を付けた部品の Get は const T* を返す");
static_assert(std::is_same_v<
                  decltype(std::declval<ecs::EntitiesWith<Position, const Mass>>()
                               .Get<Position>(ecs::NULL_ENTITY)),
                  Position *>,
              "const を付けない部品の Get は T* を返す");

ecs::Entity MakeBody(ecs::World &world, float x, bool withVelocity) {
  const ecs::Entity entity = world.CreateEntity();
  world.Add<Position>(entity).x = x;
  if (withVelocity) {
    world.Add<Velocity>(entity).x = 2.0f;
  }
  return entity;
}

void MoveAll(float dt, ecs::EntitiesWith<Position, const Velocity> bodies) {
  bodies.Each([&](ecs::Entity, Position &position, const Velocity &velocity) {
    position.x += velocity.x * dt;
  });
}

struct Received {
  float dt = 0.0f;
  int level = -1;
  bool counterGiven = false;
  bool optionalGiven = true;
  std::size_t bodyCount = 0;
};
Received g_received;

void Gather(float dt, int multiplier, ecs::EntitiesWith<Position> bodies,
            const Settings &settings, Counter &counter,
            const Extra *optional) {
  g_received.dt = dt * static_cast<float>(multiplier);
  g_received.level = settings.level;
  g_received.counterGiven = true;
  g_received.optionalGiven = optional != nullptr;
  std::size_t count = 0;
  bodies.Each([&](ecs::Entity, Position &) { ++count; });
  g_received.bodyCount = count;
  ++counter.calls;
}

void NeedsSettings(const Settings &) { g_received.level = 999; }

void WithOptional(int &seen, const Settings *settings) {
  seen = settings ? settings->level : -1;
}

void Writer(ecs::Events<Hit> &hits) {
  hits.Clear();
  hits.Send({1});
  hits.Send({2});
}

void Reader(std::vector<int> &out, const ecs::Events<Hit> &hits) {
  for (const Hit &hit : hits) {
    out.push_back(hit.id);
  }
}

void TakesMoveOnly(MoveOnly &value) { value.value = 7; }

} // namespace

int main() {
  {
    ecs::World world;
    MakeBody(world, 0.0f, true);
    MakeBody(world, 10.0f, false);
    const ecs::Entity both = world.CreateEntity();
    world.Add<Position>(both).x = 1.0f;
    world.Add<Velocity>(both).x = 4.0f;
    world.Add<Mass>(both).value = 3.0f;

    ecs::EntitiesWith<Position, const Velocity> moving(world);
    int visited = 0;
    moving.Each([&](ecs::Entity, Position &, const Velocity &) { ++visited; });
    CHECK_TRUE(visited == 2, "Each visits only entities that have every listed part");

    float massSum = 0.0f;
    ecs::EntitiesWith<const Position, const Mass> weighed(world);
    weighed.Each([&](ecs::Entity, const Position &position, const Mass &mass) {
      massSum += mass.value + position.x;
    });
    CHECK_TRUE(massSum == 4.0f, "Each passes const parts as readable references");

    CHECK_TRUE(moving.Contains(both), "Contains is true when all parts exist");
    const ecs::Entity onlyPosition = MakeBody(world, 5.0f, false);
    CHECK_TRUE(!moving.Contains(onlyPosition),
               "Contains is false when a listed part is missing");
    CHECK_TRUE(moving.Get<Position>(onlyPosition) != nullptr,
               "Get returns a listed part the entity has");
    CHECK_TRUE(moving.Get<Velocity>(onlyPosition) == nullptr,
               "Get returns nullptr for a listed part the entity lacks");
    moving.Get<Position>(both)->x = 9.0f;
    CHECK_TRUE(world.Get<Position>(both)->x == 9.0f,
               "Get on a writable part writes through to the world");

    // const を付けた部品は const T& で渡る（書き込むコードはコンパイルできない）
    bool massIsConst = false;
    bool positionIsConst = true;
    weighed.Each([&](ecs::Entity, auto &position, auto &mass) {
      positionIsConst = std::is_const_v<std::remove_reference_t<decltype(position)>>;
      massIsConst = std::is_const_v<std::remove_reference_t<decltype(mass)>>;
    });
    ecs::EntitiesWith<Position, const Mass> mixed(world);
    mixed.Each([&](ecs::Entity, auto &position, auto &mass) {
      positionIsConst = std::is_const_v<std::remove_reference_t<decltype(position)>>;
      massIsConst = std::is_const_v<std::remove_reference_t<decltype(mass)>>;
    });
    CHECK_TRUE(massIsConst && !positionIsConst,
               "Each passes only const-listed parts as const references");
    ecs::World emptyWorld;
    ecs::EntitiesWith<Position> empty(emptyWorld);
    int emptyVisited = 0;
    empty.Each([&](ecs::Entity, Position &) { ++emptyVisited; });
    CHECK_TRUE(emptyVisited == 0 && !empty.Contains(both) &&
                   empty.Get<Position>(both) == nullptr,
               "A world without the component pool yields nothing");
  }

  {
    ecs::World world;
    const ecs::Entity entity = MakeBody(world, 1.0f, true);
    const bool ran = ecs::RunSystem(world, MoveAll, 0.5f);
    CHECK_TRUE(ran, "RunSystem runs a system that needs only entities");
    CHECK_TRUE(world.Get<Position>(entity)->x == 2.0f,
               "RunSystem passes the caller argument first and entities after");
  }

  {
    ecs::World world;
    MakeBody(world, 0.0f, false);
    MakeBody(world, 1.0f, false);
    world.SetGlobal(Counter{});

    g_received = Received{};
    const bool ranWithoutSettings =
        ecs::RunSystem(world, Gather, 0.5f, 4);
    CHECK_TRUE(!ranWithoutSettings && !g_received.counterGiven,
               "RunSystem does not call the system when required data is missing");
    CHECK_TRUE(!ecs::RunSystem(world, NeedsSettings) && g_received.level == -1,
               "RunSystem reports false again on the next call");

    world.SetGlobal(Settings{3});
    const bool ran = ecs::RunSystem(world, Gather, 0.5f, 4);
    CHECK_TRUE(ran, "RunSystem runs once the required data exists");
    CHECK_TRUE(g_received.dt == 2.0f && g_received.level == 3 &&
                   g_received.bodyCount == 2 && g_received.counterGiven,
               "RunSystem orders caller and world arguments correctly");
    CHECK_TRUE(world.GetGlobal<Counter>()->calls == 1,
               "A mutable shared reference points at the world's data");
    CHECK_TRUE(g_received.optionalGiven == false,
               "A const T* argument is nullptr when the data is absent");

    world.SetGlobal(Extra{1});
    ecs::RunSystem(world, Gather, 0.5f, 4);
    CHECK_TRUE(g_received.optionalGiven,
               "A const T* argument points at the data when present");

    int seen = 0;
    ecs::RunSystem(world, WithOptional, seen);
    CHECK_TRUE(seen == 3, "A T* argument points at the data when present");
  }

  {
    ecs::World world;
    int seen = 0;
    const bool ran = ecs::RunSystem(world, WithOptional, seen);
    CHECK_TRUE(ran && seen == -1,
               "A T* argument is nullptr and the system still runs when absent");
  }

  {
    ecs::World world;
    std::vector<int> out;
    CHECK_TRUE(ecs::RunSystem(world, Reader, out) && out.empty(),
               "Events are created empty when no one has written them");
    CHECK_TRUE(ecs::RunSystem(world, Writer), "A writer system runs");
    ecs::RunSystem(world, Reader, out);
    CHECK_TRUE(out.size() == 2 && out[0] == 1 && out[1] == 2,
               "Events sent by one system are readable by the next");
    ecs::RunSystem(world, Writer);
    out.clear();
    ecs::RunSystem(world, Reader, out);
    CHECK_TRUE(out.size() == 2, "The writer clears its events at the start");
  }

  {
    ecs::World world;
    world.SetGlobal(MoveOnly{});
    CHECK_TRUE(ecs::RunSystem(world, TakesMoveOnly) &&
                   world.GetGlobal<MoveOnly>()->value == 7,
               "RunSystem works with shared data that cannot be copied");
  }

  std::cout << "All run system tests passed!\n";
  return 0;
}
