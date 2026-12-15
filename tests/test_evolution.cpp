// The evolution module: the algorithm (select, cross over, mutate, favorites), the pond
// simulation, and the nodes in play (EvoRunner: generations, fast-forward, buttons, picking).

#include <cmath>
#include <set>
#include <string>

#include "devibe/evo/evo_genome.h"
#include "devibe/evo/evo_nodes.h"
#include "devibe/evo/evo_pond.h"
#include "devibe/nodes/node.h"
#include "test_framework.h"

using namespace devibe;
using namespace devibe::evo;

namespace {

// One generation: swim, score, pick parents, breed.
Record advance(Population& pop, PondSim& sim) {
  sim.runToEnd();
  sim.scoreGeneration();
  const Record r = pop.finishGeneration();
  pop.breedNext();
  sim.startGeneration();
  return r;
}

// The sample scene's nodes, as the editor would hold them.
nodes::SceneTree pondTree() {
  registerModule();
  nodes::SceneTree tree("Node2D", "Scene");
  tree.create("EvoPond2D", &tree.root(), "Pond")->set("position", glm::vec2{14.0f, 64.0f});
  tree.create("EvoSettings2D", &tree.root(), "Settings")->set("position", glm::vec2{966.0f, 512.0f});
  tree.create("EvoControls2D", &tree.root(), "Controls")->set("position", glm::vec2{14.0f, 10.0f});
  return tree;
}

const glm::vec2 kNowhere{-500.0f, -500.0f};

}  // namespace

TEST_CASE(same_seed_gives_the_same_evolution) {
  Population a(pondGenes(), 24, 5), b(pondGenes(), 24, 5), c(pondGenes(), 24, 6);
  PondSim sa(a, 5), sb(b, 5), sc(c, 6);
  for (int i = 0; i < 4; ++i) {
    advance(a, sa);
    advance(b, sb);
    advance(c, sc);
  }
  CHECK(a.geneMeans() == b.geneMeans());
  CHECK(a.geneMeans() != c.geneMeans());
}

TEST_CASE(genes_stay_in_range_and_the_count_stays) {
  Population pop(pondGenes(), 24, 2);
  pop.mutationRate = 0.6f;
  pop.mutationStrength = 0.4f;
  PondSim sim(pop, 2);
  for (int i = 0; i < 6; ++i) {
    advance(pop, sim);
    CHECK(pop.individuals.size() == 24u);
    for (const Genome& g : pop.individuals)
      for (float v : g.values) CHECK(v >= 0.0f && v <= 1.0f);
  }
  CHECK(pop.generation == 7);
  CHECK(pop.history.size() == 6u);
}

TEST_CASE(the_best_two_stay_as_they_are) {
  Population pop(pondGenes(), 24, 3);
  PondSim sim(pop, 3);
  sim.runToEnd();
  sim.scoreGeneration();
  const Record r = pop.finishGeneration();
  CHECK(r.parents.size() == 6u);
  const Genome first = *pop.find(r.parents[0]);
  pop.breedNext();
  int found = 0;
  for (const Genome& g : pop.individuals) {
    if (g.id == r.parents[0] || g.id == r.parents[1]) {
      ++found;
      CHECK(g.carried);
    }
  }
  CHECK(found == 2);
  CHECK(pop.find(first.id) && pop.find(first.id)->values == first.values);
  CHECK(pop.generation == 2);
}

TEST_CASE(a_favorite_is_always_a_parent_and_stays) {
  Population pop(pondGenes(), 24, 4);
  PondSim sim(pop, 4);
  sim.runToEnd();
  sim.scoreGeneration();
  Genome& worst = pop.individuals[static_cast<std::size_t>(pop.ranked().back())];
  worst.favorite = true;
  const int id = worst.id;
  const Record r = pop.finishGeneration();
  CHECK(r.parents.size() == 7u);
  CHECK(r.parents.back() == id);
  pop.breedNext();
  CHECK(pop.find(id) != nullptr);
  CHECK(pop.find(id) && pop.find(id)->favorite && pop.find(id)->carried);
}

TEST_CASE(children_take_every_gene_from_one_of_two_parents) {
  Population pop(pondGenes(), 24, 8);
  pop.mutationRate = 0.0f;
  PondSim sim(pop, 8);
  sim.runToEnd();
  sim.scoreGeneration();
  const Record r = pop.finishGeneration();
  std::vector<Genome> parents;
  for (int id : r.parents) parents.push_back(*pop.find(id));
  pop.breedNext();
  int children = 0;
  for (const Genome& g : pop.individuals) {
    if (g.carried) continue;
    ++children;
    const Genome* a = nullptr;
    const Genome* b = nullptr;
    for (const Genome& p : parents) {
      if (p.id == g.parentA) a = &p;
      if (p.id == g.parentB) b = &p;
    }
    CHECK(a && b && a != b);
    if (!a || !b) continue;
    for (std::size_t k = 0; k < g.values.size(); ++k) CHECK(g.values[k] == a->values[k] || g.values[k] == b->values[k]);
    CHECK(g.founder == a->founder);
    CHECK(g.born == 2);
  }
  CHECK(children == 22);
}

TEST_CASE(stepped_and_circular_genes) {
  Gene fins;
  fins.low = 1.0f;
  fins.high = 3.0f;
  fins.steps = 3;
  std::set<float> seen;
  for (int i = 0; i <= 100; ++i) seen.insert(fins.express(static_cast<float>(i) / 100.0f));
  CHECK(seen == (std::set<float>{1.0f, 2.0f, 3.0f}));

  // a hue pushed past the end wraps round; a clamped gene would pile up at 1
  Gene hue;
  hue.key = "hue";
  hue.circular = true;
  Population pop({hue}, 24, 1);
  pop.mutationRate = 1.0f;
  pop.mutationStrength = 0.4f;
  for (Genome& g : pop.individuals) {
    g.values[0] = 0.98f;
    g.fitness = 1.0f;
  }
  pop.finishGeneration();
  pop.breedNext();
  for (const Genome& g : pop.individuals) {
    CHECK(g.values[0] >= 0.0f && g.values[0] <= 1.0f);
    if (!g.carried) CHECK(g.values[0] != 1.0f && g.values[0] != 0.0f);
  }
}

TEST_CASE(the_mean_score_goes_up_over_generations) {
  Population pop(pondGenes(), 24, 7);
  PondSim sim(pop, 7);
  const float first = advance(pop, sim).mean;
  float late = 0.0f;
  for (int i = 0; i < 14; ++i) {
    const Record r = advance(pop, sim);
    if (i >= 11) late += r.mean / 3.0f;
  }
  std::printf("    mean score: generation 1 = %.2f, generations 13-15 = %.2f\n", static_cast<double>(first), static_cast<double>(late));
  CHECK(late > first * 1.3f);
}

TEST_CASE(creatures_stay_in_the_pond_and_tire) {
  Population pop(pondGenes(), 24, 9);
  PondSim sim(pop, 9);
  for (int env : {static_cast<int>(PondSim::Sparse), static_cast<int>(PondSim::Patches), static_cast<int>(PondSim::Open)}) {
    for (int i = 0; i < 90; ++i) sim.step();
    sim.setEnvironment(env);
    for (const Creature& c : sim.creatures) CHECK(c.target < static_cast<int>(sim.foodPos.size()));
  }
  sim.runToEnd();
  int tired = 0, eaten = 0;
  for (const Creature& c : sim.creatures) {
    CHECK(c.pos.x >= 0.0f && c.pos.x <= sim.size.x && c.pos.y >= 0.0f && c.pos.y <= sim.size.y);
    CHECK(c.energy >= 0.0f && c.energy <= Creature::kStartEnergy);
    tired += c.tired() ? 1 : 0;
    eaten += c.eaten;
  }
  CHECK(tired > 0);   // a random first generation wastes its stamina
  CHECK(eaten > 10);  // but some of them do find food
}

TEST_CASE(nodes_run_generations_in_play) {
  nodes::SceneTree tree = pondTree();
  nodes::Node* pond = tree.findByPath("Scene/Pond");
  pond->set("generation_seconds", 5.0f);
  pond->set("speed", 3);  // x8
  EvoRunner runner;
  runner.start(tree);
  CHECK(runner.active());
  CHECK(runner.population() && runner.population()->size == 24);
  bool sawSelect = false, sawBirth = false, sawEvent = false;
  for (int i = 0; i < 400 && pond->getInt("generation") < 3; ++i) {
    for (const std::string& e : runner.step(tree, 1.0f / 60.0f, kNowhere, false)) sawEvent = sawEvent || e.rfind("generation 1:", 0) == 0;
    sawSelect = sawSelect || runner.phase() == Phase::Select;
    sawBirth = sawBirth || runner.phase() == Phase::Birth;
  }
  CHECK(pond->getInt("generation") == 3);
  CHECK(sawSelect && sawBirth && sawEvent);
  CHECK(pond->getFloat("best_score") > 0.0f);
  CHECK(pond->getInt("families") <= 24 && pond->getInt("families") >= 1);
  runner.stop();
  CHECK(!runner.active());
}

TEST_CASE(fast_forward_counts_down_and_can_be_cancelled) {
  nodes::SceneTree tree = pondTree();
  nodes::Node* pond = tree.findByPath("Scene/Pond");
  EvoRunner runner;
  runner.start(tree);
  pond->set("fast_forward", 3);
  int frames = 0;
  while (pond->getInt("fast_forward") > 0 && frames < 2000) {
    runner.step(tree, 1.0f / 60.0f, kNowhere, false);
    if (pond->getInt("fast_forward") > 0) CHECK(runner.phase() == Phase::Fast);
    ++frames;
  }
  CHECK(pond->getInt("fast_forward") == 0);
  CHECK(pond->getInt("generation") == 4);
  CHECK(runner.phase() == Phase::Swim);
  CHECK(runner.population()->history.size() == 3u);

  // cancel: setting it back to 0 (what the "やめる" button does) stops at once
  pond->set("fast_forward", 50);
  runner.step(tree, 1.0f / 60.0f, kNowhere, false);
  CHECK(runner.phase() == Phase::Fast);
  pond->set("fast_forward", 0);
  runner.step(tree, 1.0f / 60.0f, kNowhere, false);
  CHECK(runner.phase() == Phase::Swim);
  CHECK(pond->getInt("generation") < 10);
}

TEST_CASE(buttons_and_picking_answer_the_pointer) {
  nodes::SceneTree tree = pondTree();
  nodes::Node* pond = tree.findByPath("Scene/Pond");
  EvoRunner runner;
  runner.start(tree);
  runner.step(tree, 1.0f / 60.0f, kNowhere, false);

  // the bar is 1252 wide at (14, 10); from the right: 最初から 66, gap 8, 10 世代すすめる 112, gap 10, x8 x4 x2 x1 (32 each)
  const glm::vec2 bar{14.0f, 10.0f};
  const float right = 1252.0f;
  const glm::vec2 x8 = bar + glm::vec2{right - 66.0f - 8.0f - 112.0f - 10.0f - 16.0f, 19.0f};
  runner.step(tree, 1.0f / 60.0f, x8, true);
  CHECK(pond->getInt("speed") == 3);
  const glm::vec2 fast = bar + glm::vec2{right - 66.0f - 8.0f - 56.0f, 19.0f};
  runner.step(tree, 1.0f / 60.0f, fast, true);
  CHECK(runner.phase() == Phase::Fast);
  pond->set("fast_forward", 0);
  runner.step(tree, 1.0f / 60.0f, kNowhere, false);
  const glm::vec2 restart = bar + glm::vec2{right - 33.0f, 19.0f};
  runner.step(tree, 1.0f / 60.0f, restart, true);
  CHECK(pond->getInt("seed") == 8);
  CHECK(pond->getInt("generation") == 1);

  // mutation rate + : the settings board is 300 wide at (966, 512); "+" is 20 wide, 12 from the right, at y 34
  const glm::vec2 plus{966.0f + 300.0f - 12.0f - 10.0f, 512.0f + 34.0f + 9.0f};
  runner.step(tree, 1.0f / 60.0f, plus, true);
  CHECK_NEAR(pond->getFloat("mutation_rate"), 0.20f, 0.001);

  // click a creature: it becomes the selected one; click empty water: nothing is selected
  const PondSim& sim = *runner.sim();
  const glm::vec2 size = pond->getVec2("size");
  const float zoom = std::min((size.x - 16.0f) / sim.size.x, (size.y - 16.0f) / sim.size.y);
  const glm::vec2 origin = glm::vec2{14.0f, 64.0f} + (size - sim.size * zoom) * 0.5f;
  // one that is not under the card (bottom left) so the click reaches the water
  const Creature* pick = nullptr;
  for (const Creature& c : sim.creatures)
    if (c.pos.x > 400.0f) pick = &c;
  CHECK(pick != nullptr);
  if (pick) {
    runner.step(tree, 0.0f, origin + pick->pos * zoom, true);
    CHECK(runner.selectedId() == pick->id);
  }
}

TEST_CASE(scene_saves_and_loads_the_evolution_nodes) {
  nodes::SceneTree tree = pondTree();
  tree.findByPath("Scene/Pond")->set("mutation_rate", 0.3f);
  tree.findByPath("Scene/Pond")->set("environment", 2);
  nodes::SceneTree copy;
  std::string error;
  CHECK(copy.fromJson(tree.toJson(), &error));
  const nodes::Node* pond = copy.findByPath("Scene/Pond");
  CHECK(pond != nullptr);
  if (pond) {
    CHECK(pond->type() == "EvoPond2D");
    CHECK_NEAR(pond->getFloat("mutation_rate"), 0.3f, 0.0001);
    CHECK(pond->getInt("environment") == 2);
    CHECK(pond->getInt("population") == 24);  // a default, not saved
  }
}
