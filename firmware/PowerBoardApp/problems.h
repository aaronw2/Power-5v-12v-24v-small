// PowerBoardApp - the problem log: faults, warnings, failed actions and
// restarts after a crash or a safety trip, kept on the FAT partition across
// restarts until cleared. Each problem also goes into the event log.
//
// Flash is written by the web task, never by loop(). The same warning (its
// text without the numbers) is kept again after PROBLEM_REPEAT_MS at the
// soonest, and at most PROBLEM_MAX_PER_HOUR problems are kept an hour, so a
// flapping condition can't wear the flash out. Latched faults are always
// kept (within the hourly limit).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

enum ProblemLevel : uint8_t { PB_WARN, PB_ERROR, PB_FAIL, PB_SHORT };

void problemsBegin();  // early in setup(): counts the start
// Any task. problem(): into the event log and the problem log.
void problem(ProblemLevel lv, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
// Into the problem log only; false if held back as a repeat. repeats:
// false = hold back the same problem for PROBLEM_REPEAT_MS.
bool problemRecord(ProblemLevel lv, const char *text, bool repeats);
uint32_t problemKey(const char *text);  // the text without its numbers

void problemsSaveIfDirty();  // web task: new problems to flash, clearing
void problemsFlush();        // write now, before a deliberate restart
void problemsClear();        // the whole log, flash too
void problemsSetClock(uint32_t unixTime);  // from the page: dates the problems

void problemsJson(JsonDocument &d);     // GET problems. Not under the AppLock.
void problemsStatusJson(JsonObject o);  // "problems" in the status
String problemsText();                  // console. Not under the AppLock.
