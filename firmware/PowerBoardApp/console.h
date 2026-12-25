// PowerBoardApp - menu on the USB Serial/JTAG port ("JTAG UART")
//
// Open the board's USB port in any serial terminal (Arduino Serial Monitor,
// screen, PuTTY; the baud rate doesn't matter) and press Enter.
#pragma once
#include <Arduino.h>

void consoleBegin();   // early in setup()
void consoleBanner();  // at the end of setup()
void consoleLoop();
