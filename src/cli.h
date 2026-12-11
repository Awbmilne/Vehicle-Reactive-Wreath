#pragma once
#include <Arduino.h>

void cliPoll(uint32_t now);      // read serial input and run complete command lines
void cliHandleChar(char c, uint32_t now); // feed one received character (cliPoll uses this; so do tests)
bool cliHoldLeds(uint32_t now);  // true while a command is being typed (LED refresh paused)
bool cliLogEnabled();
void cliPrintSignals();          // one-line summary of the inputs and decoded state
