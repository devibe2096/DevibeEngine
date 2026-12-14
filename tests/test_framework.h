#pragma once
// Tiny test helper: each test file is its own program, run by CTest.

#include <cmath>
#include <cstdio>
#include <vector>

namespace devibe::test {

struct TestCase {
  const char* name;
  void (*fn)();
};

inline std::vector<TestCase>& allTests() {
  static std::vector<TestCase> tests;
  return tests;
}
inline int& failureCount() {
  static int count = 0;
  return count;
}
struct Register {
  Register(const char* name, void (*fn)()) { allTests().push_back({name, fn}); }
};

}  // namespace devibe::test

#define TEST_CASE(name)                                                  \
  static void name();                                                    \
  static ::devibe::test::Register register_##name(#name, &name);         \
  static void name()

#define CHECK(cond)                                                                 \
  do {                                                                              \
    if (!(cond)) {                                                                  \
      std::printf("    FAILED at %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
      ++::devibe::test::failureCount();                                             \
    }                                                                               \
  } while (0)

#define CHECK_NEAR(a, b, eps)                                                       \
  do {                                                                              \
    const double va = static_cast<double>(a), vb = static_cast<double>(b);          \
    if (std::fabs(va - vb) > (eps)) {                                               \
      std::printf("    FAILED at %s:%d: %s = %f, expected %f\n", __FILE__, __LINE__, \
                  #a, va, vb);                                                      \
      ++::devibe::test::failureCount();                                             \
    }                                                                               \
  } while (0)

int main() {
  int failedTests = 0;
  for (const auto& t : ::devibe::test::allTests()) {
    const int before = ::devibe::test::failureCount();
    t.fn();
    const bool ok = ::devibe::test::failureCount() == before;
    if (!ok) ++failedTests;
    std::printf("[%s] %s\n", ok ? "OK" : "NG", t.name);
  }
  std::printf("%zu tests, %d failed\n", ::devibe::test::allTests().size(), failedTests);
  return failedTests == 0 ? 0 : 1;
}
