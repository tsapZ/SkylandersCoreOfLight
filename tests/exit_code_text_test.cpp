// exit_code_text.h's tests: a Linux game killed by a signal gets the signal's name, Windows codes
// keep their words, and a Windows code with a Linux-looking number gets none.

#include <cstdio>
#include <cstring>

#include "exit_code_text.h"

using coreoflight::ExitCodeIsBusError;
using coreoflight::ExitCodeKind;
using coreoflight::ExitCodeSignal;

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

static bool Is(const char* a, const char* b) { return std::strcmp(a, b) == 0; }

int main() {
  // Linux: 128 + the signal (#135: 0x87, a bus error).
  CHECK(Is(ExitCodeSignal(0x87, true), "SIGBUS"));
  CHECK(Is(ExitCodeKind(0x87, true), ", a bus error (SIGBUS)"));
  CHECK(Is(ExitCodeSignal(0x86, true), "SIGABRT"));
  CHECK(Is(ExitCodeSignal(0x8B, true), "SIGSEGV"));
  CHECK(Is(ExitCodeSignal(0x89, true), "SIGKILL"));
  CHECK(ExitCodeIsBusError(0x87, true));
  // An ordinary exit code on Linux says nothing.
  CHECK(Is(ExitCodeSignal(1, true), ""));
  CHECK(Is(ExitCodeKind(2, true), ""));
  CHECK(!ExitCodeIsBusError(0x86, true));
  // Windows: the NTSTATUS words, and no signal names for the same numbers.
  CHECK(Is(ExitCodeKind(0xC0000005, false), ", an access violation"));
  CHECK(Is(ExitCodeKind(0xC0000135, false), ", a DLL missing"));
  // Windows' code integrity refused the exe (#181): its own words and the crash box's hint, Windows only.
  CHECK(std::strstr(ExitCodeKind(0xC0E90002, false), "Smart App Control") != nullptr);
  CHECK(coreoflight::ExitCodeIsIntegrityBlock(0xC0E90002, false));
  CHECK(!coreoflight::ExitCodeIsIntegrityBlock(0xC0E90002, true));
  CHECK(!coreoflight::ExitCodeIsIntegrityBlock(0xC0000005, false));
  CHECK(Is(ExitCodeSignal(0x87, false), ""));
  CHECK(Is(ExitCodeKind(0x87, false), ""));
  CHECK(!ExitCodeIsBusError(0x87, false));
  // The graphics device lost under the game: the line of the game's log, with each renderer; other ends say nothing.
  CHECK(coreoflight::LogSaysGraphicsLost("[error] [gpu] [t1] D3D12 device removed: HRESULT 0x887A0005 - DEVICE_REMOVED\n"
                                         "[error] [core] [t1] Crash: abort on thread 1\n"));
  CHECK(coreoflight::LogSaysGraphicsLost("[error] [gpu] [t1] Graphics device lost\n"));
  CHECK(!coreoflight::LogSaysGraphicsLost("[error] [core] [t1] Crash: exception C0000005, read of guest 00000000\n"));
  CHECK(!coreoflight::LogSaysGraphicsLost("[info] [gpu] [t1] DRED (Device Removed Extended Data) enabled\n"));
  CHECK(!coreoflight::LogSaysGraphicsLost(""));
  CHECK(coreoflight::LogSaysNoDirectX12("[error] [core] [t1] Failed to get an adapter supporting Direct3D 12 with the "
                                        "feature level of at least 11_0\n"));
  CHECK(!coreoflight::LogSaysNoDirectX12("[error] [gpu] [t1] Graphics device lost\n"));
  CHECK(!coreoflight::LogSaysNoDirectX12(""));
  // An NTSTATUS on Linux is no signal either.
  CHECK(Is(ExitCodeKind(0xC0000005, true), ""));

  if (g_failures) {
    std::fprintf(stderr, "%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("exit_code_text: all checks passed\n");
  return 0;
}
