// Failed checks for test-engine-checks.py, which links this without base: a check
// without a message must not need its logging.
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ucontext.h>
#include <unistd.h>

#include "base/check.h"
#include "base/check_deref.h"
#include "base/check_op.h"
#include "base/notreached.h"

// CHECK_DEREF() takes its caller's place, though it does not print it here.
base::Location::Location(const char* function, const char* file, int line,
                         const void* address)
    : function_name_(function), file_name_(file), line_number_(line),
      program_counter_(address) {}
base::Location base::Location::Current(const char* function, const char* file,
                                       int line) {
  return Location(function, file, line, nullptr);
}

namespace {

volatile int g_zero = 0;
int g_evaluated = 0;

bool Evaluate(bool result) {
  ++g_evaluated;
  return result;
}

// Two checks of one function, which must stop at two addresses.
[[gnu::noinline]] void TwoChecks(int value) {
  CHECK(value != 1);
  CHECK(value != 2) << "dropped " << Evaluate(true);
}

void OnSignal(int number, siginfo_t*, void* context) {
  auto* state = static_cast<ucontext_t*>(context);
#if defined(__APPLE__)
  unsigned long address = state->uc_mcontext->__ss.__pc;
#elif defined(__x86_64__)
  unsigned long address = state->uc_mcontext.gregs[REG_RIP];
#else
  unsigned long address = state->uc_mcontext.pc;
#endif
  char text[64];
  int size = snprintf(text, sizeof(text), "%d %lx %d\n", number, address,
                      g_evaluated);
  _exit(write(1, text, size) == size ? 0 : 1);
}

}  // namespace

int main(int argc, char** argv) {
  struct sigaction action = {};
  action.sa_flags = SA_SIGINFO;
  action.sa_sigaction = OnSignal;
  for (int number : {SIGTRAP, SIGILL, SIGABRT, SIGSEGV}) {
    sigaction(number, &action, nullptr);
  }
  const char* which = argc > 1 ? argv[1] : "";
  int* null = g_zero ? &g_evaluated : nullptr;
  if (!strcmp(which, "pass")) {
    CHECK(Evaluate(true));
    CHECK_EQ(g_zero, 0);
    DCHECK(Evaluate(false));
    if (g_zero == 0)
      CHECK(Evaluate(true));
    else
      NOTREACHED();
    printf("%d\n", CHECK_DEREF(&g_evaluated));
    return 0;
  }
  if (!strcmp(which, "first")) TwoChecks(1);
  if (!strcmp(which, "second")) TwoChecks(2);
  if (!strcmp(which, "check")) CHECK(Evaluate(false));
  if (!strcmp(which, "check_op")) CHECK_NE(g_zero, 0);
  if (!strcmp(which, "check_deref")) printf("%d\n", CHECK_DEREF(null));
  if (!strcmp(which, "notreached")) NOTREACHED();
  return 3;
}
