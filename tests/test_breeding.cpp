// The breeding module: random numbers, founders, pairing (crossover + mutation), trials and
// selection, the generation flow, evolution following the trial, the family tree, saving.
// The golden numbers at the end are the same as in the Godot version (BreedLab/tests/run_tests.gd).

#include <algorithm>
#include <cmath>
#include <set>
#include <string>

#include "devibe/breeding/genetics.h"
#include "test_framework.h"

using namespace devibe::breeding;

namespace {
Evolution evo(std::int64_t seed) {
  Evolution e;
  e.reset(seed);
  return e;
}
double avgStat(const Evolution& e, int which) {
  double total = 0.0;
  for (int id : e.population) total += e.get(id)->stat(which);
  return total / static_cast<double>(e.population.size());
}
}  // namespace

TEST_CASE(rng_is_the_same_as_godot) {
  Rng r(1);
  CHECK(r.nextU32() == 1361127282u);
  CHECK(r.nextU32() == 3424972597u);
  Rng a(42), b(42);
  bool same = true, inRange = true;
  double total = 0.0;
  for (int i = 0; i < 2000; ++i) {
    const double x = a.f();
    same = same && x == b.f();
    inRange = inRange && x >= 0.0 && x < 1.0;
    total += x;
  }
  CHECK(same);
  CHECK(inRange);
  CHECK_NEAR(total / 2000.0, 0.5, 0.03);
  double gTotal = 0.0, gSq = 0.0;
  for (int i = 0; i < 4000; ++i) {
    const double x = a.gauss();
    gTotal += x;
    gSq += x * x;
  }
  CHECK_NEAR(gTotal / 4000.0, 0.0, 0.06);
  CHECK_NEAR(gSq / 4000.0, 1.0, 0.12);
}

TEST_CASE(founders) {
  const Evolution e = evo(3);
  CHECK(e.population.size() == 12 && e.generation == 1);
  bool ok = true;
  std::set<std::string> names;
  for (int id : e.population) {
    const Creature* c = e.get(id);
    names.insert(c->name);
    ok = ok && c->parentA == 0 && c->parentB == 0 && c->generation == 1 && c->name.size() >= 6;  // 2 kana = 6 bytes
    for (double g : c->genes) ok = ok && g >= 0.0 && g <= 1.0;
  }
  CHECK(ok);
  CHECK(names.size() >= 9);
  for (int s = 0; s < kStatCount; ++s) {
    const double v = e.get(e.population[0])->stat(s);
    CHECK(v >= 0.0 && v <= 100.0);
  }
}

TEST_CASE(a_child_mixes_its_parents) {
  Evolution e = evo(5);
  const Creature a = *e.get(e.population[0]);
  const Creature b = *e.get(e.population[1]);
  int fromA = 0, fromB = 0, blend = 0, mutated = 0;
  bool ok = true;
  for (int n = 0; n < 400; ++n) {
    if (e.nestFull()) e.nest.clear();
    const Creature* c = e.get(e.breedPair(a.id, b.id, true));
    ok = ok && c && c->parentA == a.id && c->parentB == b.id && c->generation == 2 && c->byPlayer;
    if (!c) break;
    for (std::size_t g = 0; g < c->genes.size(); ++g) {
      double expect = (a.genes[g] + b.genes[g]) * 0.5;
      if (c->origin[g] == Origin::A) {
        expect = a.genes[g];
        ++fromA;
      } else if (c->origin[g] == Origin::B) {
        expect = b.genes[g];
        ++fromB;
      } else {
        ++blend;
      }
      if (c->mutation[g] == Mutation::None) {
        ok = ok && std::fabs(c->genes[g] - expect) < 1e-6;
      } else {
        ++mutated;
        ok = ok && c->genes[g] >= 0.0 && c->genes[g] <= 1.0;
      }
    }
  }
  const double total = 400.0 * kGeneCount;
  CHECK(ok);
  CHECK_NEAR(fromA / total, 0.45, 0.03);
  CHECK_NEAR(fromB / total, 0.45, 0.03);
  CHECK_NEAR(blend / total, 0.10, 0.02);
  CHECK_NEAR(mutated / total, 0.17, 0.02);
  CHECK(e.breedPair(a.id, a.id) == 0);    // not with itself
  CHECK(e.breedPair(a.id, 99999) == 0);   // unknown
  e.nest.clear();
  for (int n = 0; n < 12; ++n) e.breedPair(a.id, b.id);
  CHECK(e.nestFull() && e.breedPair(a.id, b.id) == 0);  // the nest holds 12
}

TEST_CASE(trial_ranks_and_selects_the_top_half) {
  Evolution e = evo(8);
  CHECK(e.selectedIds().empty() && !e.trialDone);
  const std::vector<int> order = e.runTrial();
  bool sorted = true;
  for (std::size_t i = 1; i < order.size(); ++i) sorted = sorted && e.get(order[i - 1])->score >= e.get(order[i])->score;
  CHECK(sorted && order.size() == 12);
  CHECK(e.selectedIds().size() == 6);
  CHECK(e.get(order[0])->rank == 0 && e.get(order[0])->selected);
  CHECK(!e.get(order[11])->selected);
  CHECK(e.history.size() == 1 && e.history[0].champion == order[0]);
  CHECK(e.runTrial() == order && e.history.size() == 1);  // a second trial changes nothing
  const double s = e.get(order[0])->score, st = e.get(order[0])->stat(e.trial);
  CHECK(std::fabs(s - st) <= st * 0.0401);
}

TEST_CASE(generation_flow_keeps_the_players_child) {
  Evolution e = evo(9);
  CHECK(!e.advance());  // not before the trial
  const int mine = e.breedPair(e.population[10], e.population[11], true);
  e.runTrial();
  CHECK(!e.advance());  // not with a half-empty nest
  const std::vector<int> born = e.fillNest();
  CHECK(born.size() == 11 && e.nestFull());
  bool ok = true;
  for (int id : born) {
    const Creature* c = e.get(id);
    ok = ok && e.get(c->parentA)->selected && e.get(c->parentB)->selected && c->parentA != c->parentB;
  }
  CHECK(ok);
  CHECK(e.advance() && e.generation == 2 && e.population.size() == 12 && e.nest.empty());
  CHECK(e.inPopulation(mine));
  CHECK(!e.trialDone);
}

TEST_CASE(evolution_follows_the_trial) {
  Evolution race = evo(21), winter = evo(21);
  winter.trial = kTough;
  const Genes start = race.geneAverage(race.population);
  const double startSpeed = avgStat(race, kSpeed), startTough = avgStat(winter, kTough);
  for (int n = 0; n < 30; ++n) {
    race.stepGeneration();
    winter.stepGeneration();
  }
  const Genes r = race.geneAverage(race.population), w = winter.geneAverage(winter.population);
  CHECK(race.generation == 31 && race.history.size() == 30);
  CHECK(avgStat(race, kSpeed) > startSpeed + 15.0);
  CHECK(avgStat(winter, kTough) > startTough + 15.0);
  CHECK(r[kLeg] > start[kLeg] + 0.15);   // race: longer legs
  CHECK(w[kLeg] < start[kLeg] - 0.10);   // winter: shorter legs
  CHECK(w[kSize] > r[kSize] + 0.25);     // winter bodies are bigger
  CHECK(race.history[29].avg > race.history[0].avg + 12.0);
}

TEST_CASE(family_tree) {
  Evolution e = evo(11);
  const std::vector<int> p = e.population;
  const int c1 = e.breedPair(p[0], p[1], true);
  const int c2 = e.breedPair(p[2], p[3], true);
  const int kid = e.breedPair(c1, c2, true);
  const auto rows = e.ancestors(kid, 2);
  CHECK(rows[0] == std::vector<int>{kid});
  CHECK((rows[1] == std::vector<int>{c1, c2}));
  CHECK((rows[2] == std::vector<int>{p[0], p[1], p[2], p[3]}));
  CHECK(e.get(kid)->generation == 3);
  CHECK(e.childrenOf(p[0]) == std::vector<int>{c1} && e.childrenOf(c1) == std::vector<int>{kid});
  const auto founder = e.ancestors(p[0], 2);
  CHECK((founder[1] == std::vector<int>{0, 0}) && (founder[2] == std::vector<int>{0, 0, 0, 0}));
}

TEST_CASE(save_and_load_continue_the_same) {
  Evolution a = evo(13);
  a.breedPair(a.population[0], a.population[5], true);
  for (int n = 0; n < 3; ++n) a.stepGeneration();
  Evolution b;
  CHECK(b.fromJson(a.toJson()));
  CHECK(b.generation == a.generation && b.population == a.population && b.creatureCount() == a.creatureCount());
  a.stepGeneration();
  b.stepGeneration();
  bool same = a.population == b.population;
  for (int id : a.population) same = same && a.get(id)->genes == b.get(id)->genes && a.get(id)->name == b.get(id)->name;
  CHECK(same);
  CHECK(!Evolution().fromJson("{\"format\":\"other\"}"));
  CHECK(!Evolution().fromJson("not json"));
}

// The same numbers as the Godot version (BreedLab/tests/run_tests.gd, _test_golden).
TEST_CASE(golden_numbers_match_the_godot_version) {
  Evolution e = evo(7);
  e.breedPair(e.population[0], e.population[1], true);
  for (int n = 0; n < 5; ++n) e.stepGeneration();
  double total = 0.0;
  for (int id : e.population)
    for (double g : e.get(id)->genes) total += g;
  const Creature* champ = e.get(e.history[4].champion);
  std::printf("  golden: genes=%.9f best=%.9f champion=%d %s creatures=%zu\n", total, e.history[4].best, champ->id,
              champ->name.c_str(), e.creatureCount());
  CHECK_NEAR(total, 91.783924103, 1e-6);
  CHECK_NEAR(e.history[4].best, 72.431195552, 1e-6);
  CHECK(champ->id == 57);
  CHECK(champ->name == "クラ");
  CHECK(e.creatureCount() == 72);
}

// ---------------------------------------------------------------- the lab screen and its node

#include "devibe/breeding/breeding_lab.h"
#include "devibe/nodes/class_db.h"
#include "devibe/nodes/node.h"

namespace {
// Runs the lab like the editor does (60 frames a second) until it stops being busy.
int runUntilIdle(BreedingLab& lab, int maxFrames, std::set<int>* phases = nullptr) {
  int frames = 0;
  while (lab.busy() && frames < maxFrames) {
    if (phases) phases->insert(static_cast<int>(lab.phase));
    lab.step(1.0f / 60.0f);
    ++frames;
  }
  return frames;
}
void click(BreedingLab& lab, glm::vec2 at) {
  LabPointer p;
  p.position = at;
  p.down = p.pressed = true;
  lab.pointer(p);
  p.down = p.pressed = false;
  p.released = true;
  lab.pointer(p);
}
}  // namespace

TEST_CASE(lab_pairs_breeds_and_compares) {
  BreedingLab lab;
  const int a = lab.evo.population[2], b = lab.evo.population[7];
  lab.onCreatureClicked(a);
  CHECK(lab.pairA == a && lab.pairB == 0 && !lab.canBreed());
  lab.onCreatureClicked(b);
  CHECK(lab.pairB == b && lab.canBreed());
  lab.onCreatureClicked(a);  // clicking A again takes it out
  CHECK(lab.pairA == b && lab.pairB == 0);
  lab.onCreatureClicked(a);
  const int kid = lab.breedSelected();
  const Creature* c = lab.evo.get(kid);
  CHECK(c && lab.evo.nest.size() == 1 && c->byPlayer && c->parentA == lab.pairA && c->parentB == lab.pairB);
  CHECK(lab.cmpChild == kid && lab.focus == kid);
  lab.clearPair();
  lab.focusCreature(kid);
  lab.compareFamily();
  CHECK(lab.cmpA == c->parentA && lab.cmpB == c->parentB && lab.cmpChild == kid && lab.tab == BreedingLab::Tab::Pair);
  // the same names as the Godot version with the default seed
  CHECK(lab.evo.get(a)->name == "キユキ" && lab.evo.get(b)->name == "ナモテ");
}

TEST_CASE(lab_runs_a_generation_through_all_phases) {
  BreedingLab lab;
  lab.onCreatureClicked(lab.evo.population[0]);
  lab.onCreatureClicked(lab.evo.population[1]);
  const int kid = lab.breedSelected();
  lab.speedIndex = 2;
  lab.startCycle();
  CHECK(lab.busy() && lab.phase == BreedingLab::Phase::Trial);
  CHECK(!lab.canBreed());  // no pairing during the change of generations
  std::set<int> phases;
  runUntilIdle(lab, 600, &phases);
  CHECK(!lab.busy() && lab.evo.generation == 2 && lab.evo.nest.empty());
  CHECK(phases.count(1) && phases.count(2) && phases.count(3) && phases.count(4));  // trial, select, breed, born
  CHECK(lab.evo.inPopulation(kid));
  CHECK(lab.busyElapsed > 0.0f && lab.evo.history.size() == 1);
  CHECK(lab.actors().size() == 12 && lab.actors()[0].id == lab.evo.population[0]);  // the ranch shows the new generation
  CHECK(lab.pairA == 0 && lab.pairB == 0);

  lab.speedIndex = 3;
  lab.toggleAuto();
  for (int i = 0; i < 120; ++i) lab.step(1.0f / 60.0f);
  CHECK(lab.autoEvolve && lab.evo.generation >= 5);
  lab.toggleAuto();
  runUntilIdle(lab, 600);
  const int stoppedAt = lab.evo.generation;
  for (int i = 0; i < 30; ++i) lab.step(1.0f / 60.0f);
  CHECK(!lab.autoEvolve && !lab.busy() && lab.evo.generation == stoppedAt);
}

TEST_CASE(lab_pointer_clicks_buttons_and_creatures) {
  BreedingLab lab;
  lab.step(1.0f / 60.0f);
  click(lab, {1050.0f, 95.0f});  // the "家系図" tab
  CHECK(lab.tab == BreedingLab::Tab::Tree);
  click(lab, {970.0f, 28.0f});  // the trial "寒い冬"
  CHECK(lab.evo.trial == 2);
  // a creature in the ranch: its middle (the ranch starts at 18, 70)
  const BreedingLab::Actor& actor = lab.actors()[0];
  click(lab, glm::vec2{18.0f, 70.0f} + actor.pos + glm::vec2{0.0f, -20.0f});
  CHECK(lab.pairA != 0);
  click(lab, {690.0f, 492.0f});  // "次の世代へ"
  CHECK(lab.busy());
  lab.speedIndex = 3;
  runUntilIdle(lab, 600);
  CHECK(lab.evo.generation == 2);
  click(lab, {70.0f, 630.0f});  // the first champion: the family tree centers on it
  CHECK(lab.focus == lab.evo.history[0].champion && lab.tab == BreedingLab::Tab::Tree);
  click(lab, {1218.0f, 28.0f});  // "リセット" keeps the trial
  CHECK(lab.evo.generation == 1 && lab.evo.history.empty() && lab.evo.trial == 2);
}

TEST_CASE(lab_commands) {
  BreedingLab lab;
  std::string out;
  CHECK(lab.command("pick 2", out) && lab.command("pick 7", out) && lab.command("breed", out));
  CHECK(lab.evo.nest.size() == 1);
  CHECK(lab.command("focus child", out) && lab.command("family", out));
  CHECK(!lab.command("pick 99", out));
  CHECK(lab.command("skip 4", out) && lab.evo.generation == 5);
  CHECK(lab.command("tab evo", out) && lab.tab == BreedingLab::Tab::Evo);
  CHECK(!lab.command("no-such", out));
  CHECK(lab.command("clear", out) && !lab.command("breed", out));  // nothing picked
}

TEST_CASE(node_runs_the_lab_in_play) {
  registerModule();
  registerModule();  // twice is fine
  const devibe::nodes::ClassInfo* info = devibe::nodes::ClassDB::instance().find("BreedingLab2D");
  CHECK(info && info->module == "breeding");
  devibe::nodes::SceneTree tree("Node2D", "Scene");
  devibe::nodes::Node* node = tree.create("BreedingLab2D", &tree.root(), "Lab");
  CHECK(node != nullptr);
  if (!node) return;
  node->set("trial", 2);
  node->set("speed", 3);
  BreedingRunner runner;
  std::string out;
  CHECK(!runner.command(tree, "status", out));  // not playing yet
  runner.start(tree);
  CHECK(runner.active() && runner.lab().evo.trial == 2 && runner.lab().speedIndex == 3);
  CHECK(runner.command(tree, "pick 0", out) && runner.command(tree, "pick 1", out) && runner.command(tree, "breed", out));
  CHECK(node->getInt("nest_count") == 1 && node->getInt("creature_count") == 13);
  CHECK(runner.command(tree, "next", out));
  int generations = 0;
  for (int i = 0; i < 300 && node->getInt("generation") < 2; ++i) generations += static_cast<int>(runner.step(tree, 1.0f / 60.0f).size());
  CHECK(node->getInt("generation") == 2 && generations == 1);
  CHECK(node->getFloat("best_score") > 0.0f);
  runner.pointer(tree, {970.0f, 28.0f}, true, true, false);  // a click through the node's place on the canvas
  CHECK(runner.lab().evo.trial == 2);
  runner.pointer(tree, {726.0f, 28.0f}, true, true, false);
  CHECK(runner.lab().evo.trial == 0);
  runner.stop();
  CHECK(!runner.active());
  CHECK(runner.step(tree, 1.0f / 60.0f).empty());
}
