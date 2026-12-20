// Pure decoding of climate signal values (no D-Bus): unit-tested by selfTest (NACHMI_SELFTEST, test/climate-check.sh).
#pragma once
#include <QtCore/qstring.h>

// Set temperature for a level of ids 645/647, as the vendor app computes it in °C
// (CTemperatureFunctionLogic::calculateTempInCelcius*): level 11 is the centre C = 18 + value of id 634,
// 0.5 °C steps from level 6 to 17, 1 °C steps outside; 0 = LO, 22 = HI. Returns the status-line text.
// shortcut: Celsius only (the vendor also has a Fahrenheit table); add it if a car is set to °F.
QString tempFromLevel(int level, int centreCode);

// Checks tempFromLevel against the vendor curve; prints "selftest: ok" or the first mismatch. Returns 0 if ok.
int climateSelfTest();
