#include <cstdarg>
#include <cstring>
#include <string>
#include <vector>

#include "test.h"

namespace testing {

namespace {

struct Case {
  const char* name;
  void (*fn)();
};

std::vector<Case>& Cases() {
  static std::vector<Case> cases;
  return cases;
}

int g_checks = 0;
int g_failures_in_test = 0;
std::vector<std::string> g_notes;

}  // namespace

void Register(const char* name, void (*fn)()) { Cases().push_back({name, fn}); }

void CountCheck() { ++g_checks; }

void Fail(const char* file, int line, const char* what) {
  ++g_failures_in_test;
  const char* slash = std::strrchr(file, '/');
  std::printf("    FAILED %s:%d: %s\n", slash ? slash + 1 : file, line, what);
}

void Note(const char* format, ...) {
  char buf[512];
  va_list args;
  va_start(args, format);
  std::vsnprintf(buf, sizeof(buf), format, args);
  va_end(args);
  g_notes.push_back(buf);
}

}  // namespace testing

int main(int argc, char** argv) {
  using namespace testing;
  const char* filter = argc > 1 ? argv[1] : nullptr;
  int run = 0, failed = 0;
  for (const Case& c : Cases()) {
    if (filter && !std::strstr(c.name, filter)) continue;
    g_failures_in_test = 0;
    g_notes.clear();
    c.fn();
    ++run;
    if (g_failures_in_test) ++failed;
    std::printf("%s %s\n", g_failures_in_test ? "FAIL" : "ok  ", c.name);
    for (const std::string& n : g_notes) std::printf("       %s\n", n.c_str());
  }
  std::printf("\n%d tests, %d checks, %d failed\n", run, g_checks, failed);
  return failed ? 1 : 0;
}
