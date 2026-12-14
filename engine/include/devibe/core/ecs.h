#pragma once
// Minimal data-oriented ECS (Entity Component System).
//
// - An Entity is just a 32-bit id (20-bit slot index + 12-bit version).
//   The version makes old handles invalid once an entity is destroyed and its slot reused.
// - Each component type is stored in its own "sparse set" pool: the component data sits in one
//   tightly packed std::vector<T>, so systems iterate contiguous memory (cache friendly).
//
// Rules:
// - References/pointers returned by get()/tryGet()/each() are valid only until the next
//   add/remove of that same component type.
// - Do not add or remove components of the iterated types inside each().

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace devibe::ecs {

using Entity = std::uint32_t;
inline constexpr Entity kNullEntity = 0xFFFFFFFFu;

namespace detail {
inline constexpr std::uint32_t kIndexBits = 20;
inline constexpr std::uint32_t kIndexMask = (1u << kIndexBits) - 1u;
inline constexpr std::uint32_t kVersionMask = (1u << (32 - kIndexBits)) - 1u;

constexpr std::uint32_t indexOf(Entity e) { return e & kIndexMask; }
constexpr std::uint32_t versionOf(Entity e) { return e >> kIndexBits; }
constexpr Entity makeEntity(std::uint32_t index, std::uint32_t version) {
  return (version << kIndexBits) | index;
}

inline std::uint32_t nextTypeId() {
  static std::uint32_t counter = 0;
  return counter++;
}
template <class T>
std::uint32_t typeId() {
  static const std::uint32_t id = nextTypeId();
  return id;
}
}  // namespace detail

class PoolBase {
 public:
  virtual ~PoolBase() = default;
  virtual void remove(Entity e) = 0;
  virtual bool contains(Entity e) const = 0;
  virtual std::size_t size() const = 0;
};

template <class T>
class Pool final : public PoolBase {
 public:
  bool contains(Entity e) const override {
    const std::uint32_t i = detail::indexOf(e);
    return i < sparse_.size() && sparse_[i] != kAbsent && dense_[sparse_[i]] == e;
  }

  template <class... Args>
  T& emplace(Entity e, Args&&... args) {
    assert(!contains(e) && "component already present");
    const std::uint32_t i = detail::indexOf(e);
    if (i >= sparse_.size()) sparse_.resize(static_cast<std::size_t>(i) + 1, kAbsent);
    sparse_[i] = static_cast<std::uint32_t>(dense_.size());
    dense_.push_back(e);
    if constexpr (std::is_aggregate_v<T>) {
      data_.push_back(T{std::forward<Args>(args)...});
    } else {
      data_.emplace_back(std::forward<Args>(args)...);
    }
    return data_.back();
  }

  void remove(Entity e) override {
    if (!contains(e)) return;
    const std::uint32_t i = detail::indexOf(e);
    const std::uint32_t slot = sparse_[i];
    const std::uint32_t last = static_cast<std::uint32_t>(dense_.size() - 1);
    if (slot != last) {  // swap-and-pop keeps the arrays packed
      dense_[slot] = dense_[last];
      data_[slot] = std::move(data_[last]);
      sparse_[detail::indexOf(dense_[slot])] = slot;
    }
    dense_.pop_back();
    data_.pop_back();
    sparse_[i] = kAbsent;
  }

  T& get(Entity e) {
    assert(contains(e));
    return data_[sparse_[detail::indexOf(e)]];
  }
  T* tryGet(Entity e) { return contains(e) ? &data_[sparse_[detail::indexOf(e)]] : nullptr; }

  const std::vector<Entity>& entities() const { return dense_; }
  std::vector<T>& components() { return data_; }
  std::size_t size() const override { return dense_.size(); }

 private:
  static constexpr std::uint32_t kAbsent = 0xFFFFFFFFu;
  std::vector<std::uint32_t> sparse_;  // entity index -> slot in dense_/data_
  std::vector<Entity> dense_;          // packed entity ids
  std::vector<T> data_;                // packed component values (same order as dense_)
};

class Registry {
 public:
  Entity create() {
    if (!freeSlots_.empty()) {
      const std::uint32_t index = freeSlots_.back();
      freeSlots_.pop_back();
      alive_[index] = true;
      return slots_[index];
    }
    const auto index = static_cast<std::uint32_t>(slots_.size());
    assert(index <= detail::kIndexMask && "too many entities");
    slots_.push_back(detail::makeEntity(index, 0));
    alive_.push_back(true);
    return slots_.back();
  }

  void destroy(Entity e) {
    if (!valid(e)) return;
    for (auto& pool : pools_) {
      if (pool) pool->remove(e);
    }
    const std::uint32_t index = detail::indexOf(e);
    const std::uint32_t version = (detail::versionOf(e) + 1) & detail::kVersionMask;
    slots_[index] = detail::makeEntity(index, version);
    alive_[index] = false;
    freeSlots_.push_back(index);
  }

  bool valid(Entity e) const {
    const std::uint32_t index = detail::indexOf(e);
    return e != kNullEntity && index < slots_.size() && slots_[index] == e && alive_[index];
  }

  std::size_t aliveCount() const { return slots_.size() - freeSlots_.size(); }

  template <class T, class... Args>
  T& emplace(Entity e, Args&&... args) {
    assert(valid(e));
    return assure<T>().emplace(e, std::forward<Args>(args)...);
  }

  template <class T>
  void remove(Entity e) {
    if (auto* p = pool<T>()) p->remove(e);
  }

  template <class T>
  bool has(Entity e) const {
    const auto* p = pool<T>();
    return p && p->contains(e);
  }

  template <class T>
  T& get(Entity e) {
    auto* p = pool<T>();
    assert(p && "component type never added");
    return p->get(e);
  }

  template <class T>
  T* tryGet(Entity e) {
    auto* p = pool<T>();
    return p ? p->tryGet(e) : nullptr;
  }

  template <class T>
  std::size_t count() const {
    const auto* p = pool<T>();
    return p ? p->size() : 0;
  }

  // Calls f(Entity, First&, Rest&...) for every entity that has all listed components.
  template <class First, class... Rest, class F>
  void each(F&& f) {
    auto* first = pool<First>();
    if (!first) return;
    if constexpr (sizeof...(Rest) > 0) {
      if (!(pool<Rest>() && ...)) return;
    }
    const auto& ents = first->entities();
    auto& data = first->components();
    for (std::size_t i = 0; i < ents.size(); ++i) {
      const Entity e = ents[i];
      if constexpr (sizeof...(Rest) > 0) {
        if (!(pool<Rest>()->contains(e) && ...)) continue;
        f(e, data[i], pool<Rest>()->get(e)...);
      } else {
        f(e, data[i]);
      }
    }
  }

 private:
  template <class T>
  Pool<T>* pool() {
    const std::uint32_t id = detail::typeId<T>();
    return id < pools_.size() ? static_cast<Pool<T>*>(pools_[id].get()) : nullptr;
  }
  template <class T>
  const Pool<T>* pool() const {
    const std::uint32_t id = detail::typeId<T>();
    return id < pools_.size() ? static_cast<const Pool<T>*>(pools_[id].get()) : nullptr;
  }
  template <class T>
  Pool<T>& assure() {
    const std::uint32_t id = detail::typeId<T>();
    if (id >= pools_.size()) pools_.resize(static_cast<std::size_t>(id) + 1);
    if (!pools_[id]) pools_[id] = std::make_unique<Pool<T>>();
    return *static_cast<Pool<T>*>(pools_[id].get());
  }

  std::vector<Entity> slots_;   // current id (with version) of every slot
  std::vector<bool> alive_;
  std::vector<std::uint32_t> freeSlots_;
  std::vector<std::unique_ptr<PoolBase>> pools_;
};

}  // namespace devibe::ecs
