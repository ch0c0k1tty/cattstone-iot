// A tiny check helper for the hub's test programs. No test framework needed.
#ifndef MITTY_HUB_TESTS_CHECK_H_
#define MITTY_HUB_TESTS_CHECK_H_

#include <cstdio>
#include <functional>

namespace mitty_check {

inline int& Failures() {
  static int failures = 0;
  return failures;
}

inline int& Checks() {
  static int checks = 0;
  return checks;
}

inline void Run(const char* name, const std::function<void()>& body) {
  const int before = Failures();
  body();
  std::printf("%s %s\n", Failures() == before ? "ok  " : "FAIL", name);
}

inline int Finish() {
  std::printf("\n%d checks, %d failed\n", Checks(), Failures());
  return Failures() == 0 ? 0 : 1;
}

}  // namespace mitty_check

#define CHECK(cond)                                                 \
  do {                                                              \
    ++mitty_check::Checks();                                        \
    if (!(cond)) {                                                  \
      ++mitty_check::Failures();                                    \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                               \
  } while (0)

#endif  // MITTY_HUB_TESTS_CHECK_H_
