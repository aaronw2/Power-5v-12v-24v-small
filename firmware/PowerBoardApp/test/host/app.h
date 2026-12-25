#pragma once
#include <Arduino.h>
struct AppLock { AppLock(); ~AppLock(); };
void appLog(const char *fmt, ...);
