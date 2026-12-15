// The collision world: all bodies, traces and sweeps through them, moving a body along what
// blocks it, and which overlaps began or ended.

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "devibe/collision/collision.h"

namespace devibe::collision {
namespace {

std::uint64_t pairKey(BodyId a, BodyId b) { return (static_cast<std::uint64_t>(std::min(a, b)) << 32) | std::max(a, b); }

// Does the segment from `start` over `delta` come near the box? (slab test, the box grown by `grow`)
bool segmentTouchesBox(const glm::vec3& start, const glm::vec3& delta, const Aabb& box, const glm::vec3& grow) {
  float tmin = 0.0f, tmax = 1.0f;
  for (int i = 0; i < 3; ++i) {
    const float lo = box.min[i] - grow[i], hi = box.max[i] + grow[i];
    if (std::abs(delta[i]) < 1e-12f) {
      if (start[i] < lo || start[i] > hi) return false;
      continue;
    }
    float t1 = (lo - start[i]) / delta[i], t2 = (hi - start[i]) / delta[i];
    if (t1 > t2) std::swap(t1, t2);
    tmin = std::max(tmin, t1);
    tmax = std::min(tmax, t2);
    if (tmin > tmax) return false;
  }
  return true;
}

}  // namespace

bool Body::hasTag(std::string_view tag) const {
  return std::find(tags.begin(), tags.end(), tag) != tags.end();
}

Query Query::onChannel(int channel, std::uint64_t ignoreActor, Space space) {
  Query q;
  q.space = space;
  q.channel = channel;
  q.ignoreActor = ignoreActor;
  return q;
}

Query Query::likePreset(const Preset& preset, std::uint64_t ignoreActor, Space space) {
  Query q;
  q.space = space;
  q.asObject = true;
  q.objectChannel = preset.objectChannel;
  q.responses = preset.responses;
  q.ignoreActor = ignoreActor;
  return q;
}

std::string eventText(const Event& e) {
  const char* what = e.type == Event::Type::BeginOverlap ? "BeginOverlap" : e.type == Event::Type::EndOverlap ? "EndOverlap" : "Hit";
  std::string out = std::string(what) + ": " + e.nameA + " <- " + e.nameB;
  if (e.type == Event::Type::Hit) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), " at (%.2f, %.2f, %.2f)", static_cast<double>(e.point.x), static_cast<double>(e.point.y),
                  static_cast<double>(e.point.z));
    out += buf;
  }
  return out;
}

// ---------------------------------------------------------------- bodies

int World::indexOf(BodyId id) const {
  auto it = index_.find(id);
  return it == index_.end() ? -1 : static_cast<int>(it->second);
}

const Body* World::find(BodyId id) const {
  const int i = indexOf(id);
  return i < 0 ? nullptr : &bodies_[static_cast<std::size_t>(i)];
}

BodyId World::add(Body body) {
  body.id = nextId_++;
  body.aabb = bounds(body.shape, body.pose);
  index_[body.id] = bodies_.size();
  bodies_.push_back(std::move(body));
  return bodies_.back().id;
}

bool World::remove(BodyId id) {
  const int i = indexOf(id);
  if (i < 0) return false;
  // overlaps this body was part of end now
  for (auto it = overlapping_.begin(); it != overlapping_.end();) {
    if (it->first != id && it->second != id) {
      ++it;
      continue;
    }
    const std::uint64_t key = pairKey(it->first, it->second);
    const PairInfo& info = pairInfo_[key];
    Event e;
    e.type = Event::Type::EndOverlap;
    e.a = it->first;
    e.b = it->second;
    e.nodeA = info.nodeA;
    e.nodeB = info.nodeB;
    e.actorA = info.actorA;
    e.actorB = info.actorB;
    e.nameA = info.nameA;
    e.nameB = info.nameB;
    pending_.push_back(std::move(e));
    pairInfo_.erase(key);
    it = overlapping_.erase(it);
  }
  const std::size_t at = static_cast<std::size_t>(i), last = bodies_.size() - 1;
  if (at != last) {
    bodies_[at] = std::move(bodies_[last]);
    index_[bodies_[at].id] = at;
  }
  bodies_.pop_back();
  index_.erase(id);
  return true;
}

void World::clear() {
  bodies_.clear();
  index_.clear();
  overlapping_.clear();
  pairInfo_.clear();
  pending_.clear();
}

bool World::update(BodyId id, const Body& body) {
  const int i = indexOf(id);
  if (i < 0) return false;
  Body& b = bodies_[static_cast<std::size_t>(i)];
  b = body;
  b.id = id;
  b.aabb = bounds(b.shape, b.pose);
  return true;
}

bool World::setPose(BodyId id, const Pose& pose) {
  const int i = indexOf(id);
  if (i < 0) return false;
  Body& b = bodies_[static_cast<std::size_t>(i)];
  b.pose = pose;
  b.aabb = bounds(b.shape, b.pose);
  return true;
}

// ---------------------------------------------------------------- queries

Response World::answer(const Body& body, const Query& q) const {
  if (body.space != q.space || !hasQuery(body.enabled)) return Response::Ignore;
  if (q.ignoreActor != 0 && body.actor == q.ignoreActor) return Response::Ignore;
  if (q.skipTerrain && body.terrain) return Response::Ignore;
  if (q.asObject) return pairResponse(q.objectChannel, q.responses, body.channel, body.responses);
  if (q.channel < 0 || q.channel >= kMaxChannels) return Response::Ignore;
  return body.responses[static_cast<std::size_t>(q.channel)];
}

std::vector<TraceHit> World::lineTraceMulti(glm::vec3 start, glm::vec3 end, const Query& q) const {
  std::vector<TraceHit> hits;
  const glm::vec3 delta = end - start;
  const float length = glm::length(delta);
  if (length < 1e-9f) return hits;
  const glm::vec3 dir = delta / length;
  for (const Body& b : bodies_) {
    const Response r = answer(b, q);
    if (r == Response::Ignore) continue;
    if (!segmentTouchesBox(start, delta, b.aabb, glm::vec3{1e-4f})) continue;
    const auto ray = raycast(start, dir, length, b.shape, b.pose);
    if (!ray) continue;
    TraceHit h;
    h.blocking = r == Response::Block;
    h.startPenetrating = ray->startInside;
    h.distance = ray->distance;
    h.time = ray->distance / length;
    h.location = h.impactPoint = ray->point;
    h.normal = ray->normal;
    h.body = b.id;
    h.node = b.node;
    h.actor = b.actor;
    h.name = b.name;
    hits.push_back(std::move(h));
  }
  std::stable_sort(hits.begin(), hits.end(), [](const TraceHit& a, const TraceHit& b) { return a.time < b.time; });
  // nothing behind the first block is seen
  for (std::size_t i = 0; i < hits.size(); ++i) {
    if (hits[i].blocking) {
      hits.resize(i + 1);
      break;
    }
  }
  return hits;
}

std::optional<TraceHit> World::lineTrace(glm::vec3 start, glm::vec3 end, const Query& q) const {
  const std::vector<TraceHit> hits = lineTraceMulti(start, end, q);
  if (!hits.empty() && hits.back().blocking) return hits.back();
  return std::nullopt;
}

std::optional<TraceHit> World::sweep(const Shape& shape, const glm::mat3& basis, glm::vec3 start, glm::vec3 end, const Query& q) const {
  const glm::vec3 delta = end - start;
  const float length = glm::length(delta);
  const Pose pose{start, basis};
  const Aabb mine = bounds(shape, pose);
  const glm::vec3 grow = (mine.max - mine.min) * 0.5f + glm::vec3{1e-3f};
  const glm::vec3 middle = (mine.max + mine.min) * 0.5f;
  const bool planar = q.space == Space::Canvas2D;
  std::optional<TraceHit> best;
  for (const Body& b : bodies_) {
    if (answer(b, q) != Response::Block) continue;
    if (!segmentTouchesBox(middle, delta, b.aabb, grow)) continue;
    const auto hit = collision::sweep(shape, pose, delta, b.shape, b.pose, planar);
    if (!hit || (best && hit->time >= best->time)) continue;
    TraceHit h;
    h.blocking = true;
    h.startPenetrating = hit->startPenetrating;
    h.time = hit->time;
    h.distance = length * hit->time;
    h.location = start + delta * hit->time;
    h.impactPoint = hit->point;
    h.normal = hit->normal;
    h.body = b.id;
    h.node = b.node;
    h.actor = b.actor;
    h.name = b.name;
    best = std::move(h);
  }
  return best;
}

std::vector<BodyId> World::overlap(const Shape& shape, const Pose& pose, const Query& q) const {
  std::vector<BodyId> out;
  const Aabb mine = bounds(shape, pose);
  const bool planar = q.space == Space::Canvas2D;
  for (const Body& b : bodies_) {
    if (answer(b, q) == Response::Ignore || !mine.overlaps(b.aabb)) continue;
    if (overlaps(shape, pose, b.shape, b.pose, planar)) out.push_back(b.id);
  }
  return out;
}

bool World::overlapping(BodyId a, BodyId b) const {
  const Body* x = find(a);
  const Body* y = find(b);
  if (!x || !y || x->space != y->space || !x->aabb.overlaps(y->aabb)) return false;
  return overlaps(x->shape, x->pose, y->shape, y->pose, x->space == Space::Canvas2D);
}

// ---------------------------------------------------------------- movement

World::MoveResult World::moveAndSlide(BodyId id, glm::vec3 delta, int maxSlides, bool skipTerrain) {
  MoveResult result;
  const int at = indexOf(id);
  if (at < 0) return result;
  const Body me = bodies_[static_cast<std::size_t>(at)];  // a copy: the list is not touched while moving
  const bool planar = me.space == Space::Canvas2D;
  if (planar) delta.z = 0.0f;
  auto blocks = [&](const Body& o) {
    if (o.id == me.id || o.space != me.space || !hasQuery(o.enabled) || !hasQuery(me.enabled)) return false;
    if (o.actor == me.actor || (skipTerrain && o.terrain)) return false;
    return pairResponse(me.channel, me.responses, o.channel, o.responses) == Response::Block;
  };

  Pose pose = me.pose;
  // already inside something: get out first (Unreal resolves the penetration the same way)
  for (int round = 0; round < 4; ++round) {
    bool moved = false;
    const Aabb mine = bounds(me.shape, pose);
    for (const Body& o : bodies_) {
      if (!blocks(o) || !mine.overlaps(o.aabb)) continue;
      const Separation s = separation(me.shape, pose, o.shape, o.pose, planar);
      if (s.distance < -1e-4f) {
        pose.position += s.normal * (-s.distance + 1e-3f);
        moved = true;
      }
    }
    if (!moved) break;
  }

  glm::vec3 remaining = delta;
  glm::vec3 firstNormal{0.0f};
  for (int slide = 0; slide <= maxSlides; ++slide) {
    const float length = glm::length(remaining);
    if (length < 1e-6f) break;
    const Aabb mine = bounds(me.shape, pose);
    const glm::vec3 grow = (mine.max - mine.min) * 0.5f + glm::vec3{1e-2f};
    const glm::vec3 middle = (mine.max + mine.min) * 0.5f;
    std::optional<SweepHit> best;
    const Body* hitBody = nullptr;
    for (const Body& o : bodies_) {
      if (!blocks(o) || !segmentTouchesBox(middle, remaining, o.aabb, grow)) continue;
      const auto hit = collision::sweep(me.shape, pose, remaining, o.shape, o.pose, planar);
      if (hit && (!best || hit->time < best->time)) {
        best = hit;
        hitBody = &o;
      }
    }
    if (!best) {
      pose.position += remaining;
      break;
    }
    pose.position += remaining * best->time;
    TraceHit h;
    h.blocking = true;
    h.startPenetrating = best->startPenetrating;
    h.time = best->time;
    h.distance = length * best->time;
    h.location = pose.position;
    h.impactPoint = best->point;
    h.normal = best->normal;
    h.body = hitBody->id;
    h.node = hitBody->node;
    h.actor = hitBody->actor;
    h.name = hitBody->name;
    if (me.hitEvents || hitBody->hitEvents) {
      Event e;
      e.type = Event::Type::Hit;
      e.a = me.id;
      e.b = hitBody->id;
      e.nodeA = me.node;
      e.nodeB = hitBody->node;
      e.actorA = me.actor;
      e.actorB = hitBody->actor;
      e.nameA = me.name;
      e.nameB = hitBody->name;
      e.point = best->point;
      e.normal = best->normal;
      pending_.push_back(std::move(e));
    }
    result.hits.push_back(std::move(h));

    // the rest of the move goes along the surface
    glm::vec3 rest = remaining * (1.0f - best->time);
    rest -= best->normal * glm::dot(rest, best->normal);
    if (slide == 0) {
      firstNormal = best->normal;
    } else if (glm::dot(rest, firstNormal) < 0.0f) {
      // a corner between two walls: only along the line where they meet
      const glm::vec3 crease = glm::cross(firstNormal, best->normal);
      const float len2 = glm::dot(crease, crease);
      rest = len2 > 1e-8f ? crease * (glm::dot(rest, crease) / len2) : glm::vec3{0.0f};
    }
    if (planar) rest.z = 0.0f;
    remaining = rest;
  }

  result.position = pose.position;
  setPose(id, pose);
  return result;
}

// ---------------------------------------------------------------- overlaps that began or ended

void World::step(std::vector<Event>& events) {
  for (Event& e : pending_) events.push_back(std::move(e));
  pending_.clear();

  // sort and sweep along x: only pairs whose boxes meet are looked at closely
  std::vector<std::size_t> order(bodies_.size());
  for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
  std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return bodies_[a].aabb.min.x < bodies_[b].aabb.min.x; });

  std::set<std::pair<BodyId, BodyId>> now;
  for (std::size_t i = 0; i < order.size(); ++i) {
    const Body& a = bodies_[order[i]];
    if (!hasQuery(a.enabled) || !a.overlapEvents) continue;
    for (std::size_t j = i + 1; j < order.size(); ++j) {
      const Body& b = bodies_[order[j]];
      if (b.aabb.min.x > a.aabb.max.x) break;
      if (a.space != b.space || !hasQuery(b.enabled) || !b.overlapEvents || a.actor == b.actor) continue;
      if (pairResponse(a.channel, a.responses, b.channel, b.responses) != Response::Overlap) continue;
      if (!a.aabb.overlaps(b.aabb)) continue;
      if (!overlaps(a.shape, a.pose, b.shape, b.pose, a.space == Space::Canvas2D)) continue;
      now.insert({std::min(a.id, b.id), std::max(a.id, b.id)});
    }
  }

  auto makeEvent = [&](Event::Type type, const std::pair<BodyId, BodyId>& pair) {
    Event e;
    e.type = type;
    e.a = pair.first;
    e.b = pair.second;
    const std::uint64_t key = pairKey(pair.first, pair.second);
    if (type == Event::Type::BeginOverlap) {
      const Body* a = find(pair.first);
      const Body* b = find(pair.second);
      PairInfo info;
      info.nodeA = a->node;
      info.nodeB = b->node;
      info.actorA = a->actor;
      info.actorB = b->actor;
      info.nameA = a->name;
      info.nameB = b->name;
      pairInfo_[key] = info;
    }
    const PairInfo& info = pairInfo_[key];
    e.nodeA = info.nodeA;
    e.nodeB = info.nodeB;
    e.actorA = info.actorA;
    e.actorB = info.actorB;
    e.nameA = info.nameA;
    e.nameB = info.nameB;
    if (type == Event::Type::EndOverlap) pairInfo_.erase(key);
    events.push_back(std::move(e));
  };
  for (const auto& pair : now)
    if (!overlapping_.count(pair)) makeEvent(Event::Type::BeginOverlap, pair);
  for (const auto& pair : overlapping_)
    if (!now.count(pair)) makeEvent(Event::Type::EndOverlap, pair);
  overlapping_ = std::move(now);
}

}  // namespace devibe::collision
