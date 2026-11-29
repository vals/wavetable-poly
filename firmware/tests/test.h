// A very small unit-test framework, so nothing has to be installed.
#ifndef WTP_TESTS_TEST_H_
#define WTP_TESTS_TEST_H_

#include <cmath>
#include <cstdio>

namespace testing {

void Register(const char* name, void (*fn)());
void Fail(const char* file, int line, const char* what);
void CountCheck();

struct Registrar {
  Registrar(const char* name, void (*fn)()) { Register(name, fn); }
};

// Prints a measured value under the current test, for the README.
void Note(const char* format, ...) __attribute__((format(printf, 1, 2)));

}  // namespace testing

#define TEST(name)                                           \
  static void name();                                        \
  static testing::Registrar registrar_##name(#name, name);   \
  static void name()

#define CHECK(cond)                                              \
  do {                                                           \
    testing::CountCheck();                                       \
    if (!(cond)) testing::Fail(__FILE__, __LINE__, #cond);       \
  } while (0)

#define CHECK_NEAR(a, b, tol)                                                     \
  do {                                                                            \
    testing::CountCheck();                                                        \
    const double check_a = static_cast<double>(a);                                \
    const double check_b = static_cast<double>(b);                                \
    if (!(std::fabs(check_a - check_b) <= static_cast<double>(tol))) {            \
      char check_msg[256];                                                        \
      std::snprintf(check_msg, sizeof(check_msg), "%s = %.9g, expected %s = %.9g +- %g", \
                    #a, check_a, #b, check_b, static_cast<double>(tol));          \
      testing::Fail(__FILE__, __LINE__, check_msg);                               \
    }                                                                             \
  } while (0)

#define CHECK_EQ(a, b)                                                            \
  do {                                                                            \
    testing::CountCheck();                                                        \
    const long long check_a = static_cast<long long>(a);                          \
    const long long check_b = static_cast<long long>(b);                          \
    if (check_a != check_b) {                                                     \
      char check_msg[256];                                                        \
      std::snprintf(check_msg, sizeof(check_msg), "%s = %lld, expected %s = %lld", #a, \
                    check_a, #b, check_b);                                        \
      testing::Fail(__FILE__, __LINE__, check_msg);                               \
    }                                                                             \
  } while (0)

#endif  // WTP_TESTS_TEST_H_
