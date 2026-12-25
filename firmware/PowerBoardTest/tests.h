// PowerBoardTest - test sequence
#pragma once
#include <Arduino.h>

enum TestState : uint8_t { T_NOT_RUN, T_RUNNING, T_PASS, T_FAIL, T_SKIPPED };

struct TestDef {
  const char *id;  // short name used by the console / web
  const char *name;
  uint32_t color;    // LED colour while the test runs
  bool interactive;  // needs an operator (skipped by "quick")
  bool (*run)(String &msg);
};

struct TestResult {
  TestState state;
  uint32_t ms;
  String msg;
};

#define LED_IDLE 0x101010
#define LED_PASS 0x00FF00
#define LED_FAIL 0xFF0000

extern const TestDef TESTS[];
extern const int TEST_COUNT;
extern TestResult results[];

// index = -1 runs all tests in order. Returns false if a run is already active.
bool testsStart(int index, bool includeInteractive, bool stopOnFail);
bool testsBusy();
int testsCurrent();           // index of the running test, -1 if none
const String &testsPrompt();  // operator instruction for interactive tests
int testsFindId(const String &id);

// log lines go to Serial and to a ring buffer shown on the web page
void logf(const char *fmt, ...);
String logText();
