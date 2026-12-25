// PowerBoardApp - low-level safety: the ULP (RTC co-processor) monitor, the
// power cut run from the task-watchdog interrupt, and the RTC watchdog.
// Written in C (safety_ll.c) because the ULP macros need C99 initializers.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Why the power was cut. Kept in RTC memory, so it survives a watchdog or
// software reset and the next boot can report it.
enum {
  SAFETY_TRIP_NONE = 0,
  SAFETY_TRIP_HEARTBEAT = 1,  // ULP: the main program stopped running
  SAFETY_TRIP_TEMP = 2,       // ULP: TMP102 ALERT (shutdown temperature)
  SAFETY_TRIP_WATCHDOG = 3,   // task watchdog interrupt, just before reset
  SAFETY_TRIP_MANUAL = 4,     // emergency stop command
};

typedef struct {
  uint8_t en5, en12, en36;  // rail enables (RTC GPIOs, 0..21)
  uint8_t cs, mosi, sck;    // DRV81646 chain (RTC GPIOs, 0..21)
  uint8_t alert;            // TMP102 ALERT, active low (RTC GPIO)
  uint8_t drvDevices;       // chips in the chain
} safety_pins_t;

// ---- ULP monitor ----
// Stops the ULP and reads what it left in RTC memory. Call first thing.
void safetyLlStop(void);
bool safetyLlDataValid(void);  // RTC memory holds our data (not power-on)
uint16_t safetyLlTrip(void);   // SAFETY_TRIP_*
uint16_t safetyLlMisses(void); // heartbeat periods missed in a row
// Loads and starts the ULP program. periodMs: how often it runs;
// hbLimit: missed heartbeats before it cuts the power; hotLimit: ALERT
// readings in a row before it cuts 12 V and 36 V. Returns false if the
// program did not fit or the ULP could not start.
bool safetyLlStart(const safety_pins_t *p, uint32_t periodMs, uint16_t hbLimit,
                   uint16_t hotLimit);
bool safetyLlRunning(void);
int safetyLlProgramWords(void);
void safetyLlHeartbeat(void);           // call from the main loop
void safetyLlGrace(uint16_t periods);   // allow one long stall
void safetyLlClearTrip(void);
// +12V is up (or not): the ULP and safetyLlCutNow() only clock the
// DRV81646 frame while it is.
void safetyLlDriversPowered(bool on);

// ---- Power cut ----
// Switches every DRV81646 output off (one SPI frame), then the 36 V, 12 V
// and (with cut5v) 5 V rails, and holds the enables low through the RTC
// IO mux, so they stay off across a watchdog or software reset. Safe to
// call from an interrupt. reason: SAFETY_TRIP_* (NONE = clean restart).
void safetyLlCutNow(uint16_t reason, bool cut5v);
// Only the second half: rails off and held (the caller has already
// switched the outputs off through the SPI driver).
void safetyLlHoldRails(uint16_t reason, bool cut5v);
// Hands the pads back to the GPIO matrix. Set the digital levels first.
void safetyLlRelease(void);
// The task watchdog interrupt cuts the power only while armed.
void safetyLlArmIsr(bool on);

// ---- RTC watchdog: resets the whole chip if the program stops ----
void safetyLlRwdtStart(uint32_t ms);
void safetyLlRwdtFeed(void);
void safetyLlRwdtStop(void);

#ifdef __cplusplus
}
#endif
