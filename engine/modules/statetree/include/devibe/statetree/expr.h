#pragma once
// Module "statetree": the small condition language of the state tree.
//
//   distance < 260 && has_los        player_near || time > 2        !(hp <= 0)
//
// Numbers, true / false, names (parameters of the tree; unknown names are 0), ( ), + - * /,
// < <= > >= == !=, && (and), || (or), ! (not). Everything is a float; true is 1, false is 0, and a
// condition holds when the result is not 0. Names may be written in Japanese too (UTF-8).

#include <functional>
#include <string>
#include <vector>

namespace devibe::statetree {

class Expr {
 public:
  using Lookup = std::function<float(const std::string& name)>;

  // Reads `text`. Empty text is fine (an empty condition always holds). On a mistake returns false,
  // keeps nothing and writes what is wrong (in Japanese) to `error`.
  bool parse(const std::string& text, std::string* error = nullptr);
  bool empty() const { return root_ < 0; }
  const std::string& text() const { return text_; }
  float eval(const Lookup& lookup) const;
  // True when empty or the result is not 0.
  bool holds(const Lookup& lookup) const { return empty() || eval(lookup) != 0.0f; }
  // The parameter names it reads (each once, in order of first use).
  std::vector<std::string> names() const;

  struct Node {
    enum class Op : unsigned char { Number, Name, Neg, Not, Add, Sub, Mul, Div, Lt, Le, Gt, Ge, Eq, Ne, And, Or };
    Op op = Op::Number;
    float number = 0.0f;
    std::string name;
    int a = -1, b = -1;
  };

 private:
  float evalNode(int i, const Lookup& lookup) const;
  std::vector<Node> nodes_;
  int root_ = -1;
  std::string text_;
};

}  // namespace devibe::statetree
