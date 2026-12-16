#pragma once
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>

namespace cps2_test {

inline int &failureCount() {
  static int count = 0;
  return count;
}

inline void checkFail(const char *expr, const char *file, int line) {
  std::fprintf(stderr, "FAIL: %s (%s:%d)\n", expr, file, line);
  ++failureCount();
}

} // namespace cps2_test

#define TEST_CHECK(cond)                                                       \
  do {                                                                         \
    if (!(cond)) {                                                             \
      ::cps2_test::checkFail(#cond, __FILE__, __LINE__);                       \
    }                                                                          \
  } while (false)

#define TEST_THROWS(stmt)                                                      \
  do {                                                                         \
    bool threw = false;                                                        \
    try {                                                                      \
      stmt;                                                                    \
    } catch (const std::exception &) {                                         \
      threw = true;                                                            \
    }                                                                          \
    if (!threw) {                                                              \
      ::cps2_test::checkFail("expected throw: " #stmt, __FILE__, __LINE__);    \
    }                                                                          \
  } while (false)
