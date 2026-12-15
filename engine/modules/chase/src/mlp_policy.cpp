#include "devibe/chase/mlp_policy.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

namespace devibe::chase {

namespace {
bool fail(std::string* error, const std::string& text) {
  if (error) *error = text;
  return false;
}
std::vector<float> numbers(const nlohmann::json& j) {
  std::vector<float> out;
  if (!j.is_array()) return out;
  out.reserve(j.size());
  for (const auto& v : j) out.push_back(v.is_number() ? v.get<float>() : 0.0f);
  return out;
}
}  // namespace

bool MlpPolicy::load(const std::filesystem::path& path, std::string* error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    const std::u8string u = path.u8string();
    return fail(error, "ポリシーの JSON が見つかりません: " + std::string(u.begin(), u.end()));
  }
  std::stringstream ss;
  ss << f.rdbuf();
  return loadFromText(ss.str(), error);
}

bool MlpPolicy::loadFromText(const std::string& text, std::string* error) {
  layers_.clear();
  tests_.clear();
  const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return fail(error, "JSON として読めません");
  const int obsSize = j.value("obs_size", 0);
  const int actionSize = j.value("action_size", 0);
  const auto layers = j.find("layers");
  if (obsSize <= 0 || actionSize <= 0 || layers == j.end() || !layers->is_array() || layers->empty())
    return fail(error, "obs_size / action_size / layers がありません");
  std::vector<Layer> built;
  int expectedIn = obsSize;
  for (const auto& l : *layers) {
    Layer layer;
    layer.in = l.value("in", 0);
    layer.out = l.value("out", 0);
    layer.tanh = l.value("act", std::string{"linear"}) == "tanh";
    layer.w = numbers(l.value("w", nlohmann::json::array()));
    layer.b = numbers(l.value("b", nlohmann::json::array()));
    // a size that does not fit would read past the arrays, so refuse it here
    if (layer.in != expectedIn || layer.out <= 0 ||
        layer.w.size() != static_cast<std::size_t>(layer.in) * static_cast<std::size_t>(layer.out) ||
        layer.b.size() != static_cast<std::size_t>(layer.out))
      return fail(error, "層の大きさが合いません");
    expectedIn = layer.out;
    built.push_back(std::move(layer));
  }
  if (expectedIn != actionSize) return fail(error, "最後の層の大きさが action_size と違います");
  layers_ = std::move(built);
  obsSize_ = obsSize;
  actionSize_ = actionSize;
  if (const auto t = j.find("test_cases"); t != j.end() && t->is_array())
    for (const auto& c : *t) tests_.push_back({numbers(c.value("obs", nlohmann::json::array())), numbers(c.value("action", nlohmann::json::array()))});
  return true;
}

std::vector<float> MlpPolicy::forward(const float* obs) const {
  std::vector<float> x(obs, obs + obsSize_), y;
  for (const Layer& l : layers_) {
    y.assign(static_cast<std::size_t>(l.out), 0.0f);
    for (int o = 0; o < l.out; ++o) {
      float sum = l.b[static_cast<std::size_t>(o)];
      const float* row = l.w.data() + static_cast<std::size_t>(o) * static_cast<std::size_t>(l.in);
      for (int i = 0; i < l.in; ++i) sum += row[i] * x[static_cast<std::size_t>(i)];
      y[static_cast<std::size_t>(o)] = l.tanh ? std::tanh(sum) : sum;
    }
    x.swap(y);
  }
  for (float& v : x) v = std::clamp(v, -1.0f, 1.0f);
  return x;
}

float MlpPolicy::verifyTestCases() const {
  if (tests_.empty() || !loaded()) return -1.0f;
  float worst = 0.0f;
  for (const TestCase& c : tests_) {
    if (c.obs.size() != static_cast<std::size_t>(obsSize_)) return 1e9f;
    const std::vector<float> a = forward(c.obs.data());
    for (std::size_t i = 0; i < std::min(a.size(), c.action.size()); ++i) worst = std::max(worst, std::fabs(a[i] - c.action[i]));
  }
  return worst;
}

}  // namespace devibe::chase
