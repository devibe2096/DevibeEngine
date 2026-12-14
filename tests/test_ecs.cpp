#include <algorithm>
#include <vector>

#include "devibe/core/ecs.h"
#include "test_framework.h"

using namespace devibe::ecs;

namespace {
struct Position {
  float x = 0, y = 0;
};
struct Health {
  int value = 100;
};
struct Tag {};
}  // namespace

TEST_CASE(create_and_destroy) {
  Registry r;
  const Entity a = r.create();
  const Entity b = r.create();
  CHECK(a != b);
  CHECK(r.valid(a) && r.valid(b));
  CHECK(r.aliveCount() == 2);
  r.destroy(a);
  CHECK(!r.valid(a));
  CHECK(r.valid(b));
  CHECK(r.aliveCount() == 1);
}

TEST_CASE(reused_slot_gets_new_version) {
  Registry r;
  const Entity a = r.create();
  r.destroy(a);
  const Entity c = r.create();  // reuses a's slot
  CHECK(c != a);
  CHECK(!r.valid(a));  // the old handle must not point to the new entity
  CHECK(r.valid(c));
}

TEST_CASE(add_get_remove_components) {
  Registry r;
  const Entity e = r.create();
  r.emplace<Position>(e, 1.0f, 2.0f);
  CHECK(r.has<Position>(e));
  CHECK(!r.has<Health>(e));
  CHECK(r.get<Position>(e).x == 1.0f);
  CHECK(r.tryGet<Health>(e) == nullptr);
  r.remove<Position>(e);
  CHECK(!r.has<Position>(e));
  CHECK(r.count<Position>() == 0);
}

TEST_CASE(destroy_removes_components) {
  Registry r;
  const Entity e = r.create();
  r.emplace<Position>(e);
  r.emplace<Health>(e);
  r.destroy(e);
  CHECK(r.count<Position>() == 0);
  CHECK(r.count<Health>() == 0);
  const Entity f = r.create();  // same slot, must start empty
  CHECK(!r.has<Position>(f));
}

TEST_CASE(swap_remove_keeps_other_data_correct) {
  Registry r;
  std::vector<Entity> es;
  for (int i = 0; i < 10; ++i) {
    es.push_back(r.create());
    r.emplace<Health>(es.back(), i);
  }
  r.remove<Health>(es[2]);
  r.remove<Health>(es[0]);
  r.destroy(es[5]);
  for (int i = 0; i < 10; ++i) {
    if (i == 0 || i == 2 || i == 5) continue;
    CHECK(r.get<Health>(es[i]).value == i);
  }
  CHECK(r.count<Health>() == 7);
}

TEST_CASE(each_visits_only_matching_entities) {
  Registry r;
  const Entity a = r.create();
  const Entity b = r.create();
  const Entity c = r.create();
  r.emplace<Position>(a);
  r.emplace<Position>(b);
  r.emplace<Health>(b, 50);
  r.emplace<Health>(c, 10);
  r.emplace<Tag>(b);

  int both = 0;
  r.each<Position, Health>([&](Entity e, Position&, Health& h) {
    CHECK(e == b);
    CHECK(h.value == 50);
    ++both;
  });
  CHECK(both == 1);

  int three = 0;
  r.each<Health, Position, Tag>([&](Entity, Health&, Position&, Tag&) { ++three; });
  CHECK(three == 1);

  int healthCount = 0;
  r.each<Health>([&](Entity, Health& h) {
    h.value += 1;
    ++healthCount;
  });
  CHECK(healthCount == 2);
  CHECK(r.get<Health>(c).value == 11);
}

TEST_CASE(each_with_unused_type_does_nothing) {
  Registry r;
  r.emplace<Position>(r.create());
  struct NeverAdded {};
  int n = 0;
  r.each<Position, NeverAdded>([&](Entity, Position&, NeverAdded&) { ++n; });
  CHECK(n == 0);
}

TEST_CASE(many_entities) {
  Registry r;
  constexpr int kCount = 200000;
  std::vector<Entity> es;
  es.reserve(kCount);
  for (int i = 0; i < kCount; ++i) {
    const Entity e = r.create();
    es.push_back(e);
    r.emplace<Position>(e, static_cast<float>(i), 0.0f);
  }
  for (int i = 0; i < kCount; i += 2) r.destroy(es[i]);
  CHECK(r.aliveCount() == kCount / 2);
  double sum = 0;
  r.each<Position>([&](Entity, Position& p) { sum += p.x; });
  // sum of odd numbers below kCount
  const double expected = static_cast<double>(kCount / 2) * (kCount / 2);
  CHECK_NEAR(sum, expected, 0.5);
}
