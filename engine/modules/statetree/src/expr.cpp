#include "devibe/statetree/expr.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace devibe::statetree {

namespace {

using Op = Expr::Node::Op;

bool nameStart(unsigned char c) { return std::isalpha(c) || c == '_' || c >= 0x80; }
bool nameChar(unsigned char c) { return nameStart(c) || std::isdigit(c); }

class Parser {
 public:
  Parser(const std::string& s, std::vector<Expr::Node>& out) : s_(s), out_(out) {}

  int parseAll(std::string& error) {
    const int root = parseOr();
    skip();
    if (error_.empty() && pos_ < s_.size()) fail("「" + s_.substr(pos_, 12) + "」が読めません");
    error = error_;
    return error_.empty() ? root : -1;
  }

 private:
  void skip() {
    while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) ++pos_;
  }
  bool eat(const char* tok) {
    skip();
    const std::size_t n = std::char_traits<char>::length(tok);
    if (s_.compare(pos_, n, tok) != 0) return false;
    // a word operator must not be the start of a longer name ("order" is not "or")
    if (nameChar(static_cast<unsigned char>(tok[0])) && pos_ + n < s_.size() &&
        nameChar(static_cast<unsigned char>(s_[pos_ + n])))
      return false;
    pos_ += n;
    return true;
  }
  void fail(const std::string& what) {
    if (error_.empty()) error_ = what + "（" + std::to_string(pos_ + 1) + " 文字目）";
  }
  int add(Expr::Node n) {
    out_.push_back(std::move(n));
    return static_cast<int>(out_.size()) - 1;
  }
  int binary(Op op, int a, int b) {
    Expr::Node n;
    n.op = op;
    n.a = a;
    n.b = b;
    return add(std::move(n));
  }

  int parseOr() {
    int a = parseAnd();
    while (error_.empty() && (eat("||") || eat("or"))) a = binary(Op::Or, a, parseAnd());
    return a;
  }
  int parseAnd() {
    int a = parseCompare();
    while (error_.empty() && (eat("&&") || eat("and"))) a = binary(Op::And, a, parseCompare());
    return a;
  }
  int parseCompare() {
    const int a = parseAdd();
    // two-letter operators first
    static constexpr struct {
      const char* tok;
      Op op;
    } kOps[] = {{"<=", Op::Le}, {">=", Op::Ge}, {"==", Op::Eq}, {"!=", Op::Ne}, {"<", Op::Lt}, {">", Op::Gt}};
    for (const auto& o : kOps)
      if (error_.empty() && eat(o.tok)) return binary(o.op, a, parseAdd());
    return a;
  }
  int parseAdd() {
    int a = parseMul();
    while (error_.empty()) {
      if (eat("+")) a = binary(Op::Add, a, parseMul());
      else if (eat("-")) a = binary(Op::Sub, a, parseMul());
      else break;
    }
    return a;
  }
  int parseMul() {
    int a = parseUnary();
    while (error_.empty()) {
      if (eat("*")) a = binary(Op::Mul, a, parseUnary());
      else if (eat("/")) a = binary(Op::Div, a, parseUnary());
      else break;
    }
    return a;
  }
  int parseUnary() {
    skip();
    // "!" but not "!="
    if (pos_ < s_.size() && s_[pos_] == '!' && !(pos_ + 1 < s_.size() && s_[pos_ + 1] == '=')) {
      ++pos_;
      return binary(Op::Not, parseUnary(), -1);
    }
    if (eat("not")) return binary(Op::Not, parseUnary(), -1);
    if (eat("-")) return binary(Op::Neg, parseUnary(), -1);
    return parsePrimary();
  }
  int parsePrimary() {
    skip();
    if (pos_ >= s_.size()) {
      fail("式が途中で終わっています");
      return -1;
    }
    const unsigned char c = static_cast<unsigned char>(s_[pos_]);
    if (c == '(') {
      ++pos_;
      const int inner = parseOr();
      if (!eat(")")) fail("「)」がありません");
      return inner;
    }
    if (std::isdigit(c) || c == '.') {
      const char* begin = s_.c_str() + pos_;
      char* end = nullptr;
      const float v = std::strtof(begin, &end);
      if (end == begin) {
        fail("数が読めません");
        return -1;
      }
      pos_ += static_cast<std::size_t>(end - begin);
      Expr::Node n;
      n.number = v;
      return add(std::move(n));
    }
    if (nameStart(c)) {
      const std::size_t start = pos_;
      while (pos_ < s_.size() && nameChar(static_cast<unsigned char>(s_[pos_]))) ++pos_;
      std::string word = s_.substr(start, pos_ - start);
      Expr::Node n;
      if (word == "true") {
        n.number = 1.0f;
      } else if (word == "false") {
        n.number = 0.0f;
      } else {
        n.op = Op::Name;
        n.name = std::move(word);
      }
      return add(std::move(n));
    }
    fail("「" + s_.substr(pos_, 1) + "」は使えません");
    return -1;
  }

  const std::string& s_;
  std::vector<Expr::Node>& out_;
  std::size_t pos_ = 0;
  std::string error_;
};

}  // namespace

bool Expr::parse(const std::string& text, std::string* error) {
  nodes_.clear();
  root_ = -1;
  text_.clear();
  const bool blank = std::all_of(text.begin(), text.end(), [](char c) { return std::isspace(static_cast<unsigned char>(c)); });
  if (blank) return true;
  std::vector<Node> parsed;
  std::string err;
  const int root = Parser(text, parsed).parseAll(err);
  if (root < 0) {
    if (error) *error = err;
    return false;
  }
  nodes_ = std::move(parsed);
  root_ = root;
  text_ = text;
  return true;
}

float Expr::eval(const Lookup& lookup) const { return root_ < 0 ? 1.0f : evalNode(root_, lookup); }

float Expr::evalNode(int i, const Lookup& lookup) const {
  const Node& n = nodes_[static_cast<std::size_t>(i)];
  auto A = [&] { return evalNode(n.a, lookup); };
  auto B = [&] { return evalNode(n.b, lookup); };
  auto truth = [](bool v) { return v ? 1.0f : 0.0f; };
  switch (n.op) {
    case Op::Number: return n.number;
    case Op::Name: return lookup ? lookup(n.name) : 0.0f;
    case Op::Neg: return -A();
    case Op::Not: return truth(A() == 0.0f);
    case Op::Add: return A() + B();
    case Op::Sub: return A() - B();
    case Op::Mul: return A() * B();
    case Op::Div: {
      const float d = B();
      return d == 0.0f ? 0.0f : A() / d;  // no infinities in a game condition
    }
    case Op::Lt: return truth(A() < B());
    case Op::Le: return truth(A() <= B());
    case Op::Gt: return truth(A() > B());
    case Op::Ge: return truth(A() >= B());
    case Op::Eq: return truth(A() == B());
    case Op::Ne: return truth(A() != B());
    case Op::And: return truth(A() != 0.0f && B() != 0.0f);  // short circuit
    case Op::Or: return truth(A() != 0.0f || B() != 0.0f);
  }
  return 0.0f;
}

std::vector<std::string> Expr::names() const {
  std::vector<std::string> out;
  for (const Node& n : nodes_)
    if (n.op == Op::Name && std::find(out.begin(), out.end(), n.name) == out.end()) out.push_back(n.name);
  return out;
}

}  // namespace devibe::statetree
