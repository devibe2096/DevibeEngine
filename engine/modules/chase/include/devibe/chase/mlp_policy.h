#pragma once
// A learned policy (Stable-Baselines3 PPO's MLP) read from JSON and run here in plain C++.
// No ONNX or Python at run time: a 26 -> 64 -> 64 -> 2 network is a few thousand multiply-adds
// (well under 0.1 ms). The JSON is written by tools/chase_rl/export_policy.py and has the same
// shape as the Godot version's (rl_chase_mlp.gd):
//
//   { "obs_size": 26, "action_size": 2, "obs_version": 1,
//     "layers": [ { "in": 26, "out": 64, "act": "tanh", "w": [out*in, row-major], "b": [out] }, ... ],
//     "test_cases": [ { "obs": [...], "action": [...] }, ... ] }   // Python's answers, to check against
//
// Hidden layers use tanh, the last one is linear; the action is clamped to [-1, 1] (the same as
// SB3's deterministic action for a Box(-1, 1) action space).

#include <filesystem>
#include <string>
#include <vector>

namespace devibe::chase {

class MlpPolicy {
 public:
  // Reads a JSON file. False (with `error`) when it is missing or its shape does not fit.
  bool load(const std::filesystem::path& path, std::string* error = nullptr);
  bool loadFromText(const std::string& json, std::string* error = nullptr);
  bool loaded() const { return !layers_.empty(); }

  int obsSize() const { return obsSize_; }
  int actionSize() const { return actionSize_; }
  // obs must have obsSize() numbers; returns actionSize() numbers in [-1, 1].
  std::vector<float> forward(const float* obs) const;
  // The largest difference from the test cases in the JSON (-1 when it has none).
  float verifyTestCases() const;
  std::size_t testCaseCount() const { return tests_.size(); }

 private:
  struct Layer {
    int in = 0, out = 0;
    bool tanh = false;
    std::vector<float> w, b;
  };
  struct TestCase {
    std::vector<float> obs, action;
  };
  std::vector<Layer> layers_;
  std::vector<TestCase> tests_;
  int obsSize_ = 0, actionSize_ = 0;
};

}  // namespace devibe::chase
