// Google Maps's EV energy model (nachmi-aa sensor 23, notes/projection-vehicle-data.md §10-15): the consumption
// formulas of scripts/make-ev-model.py, and the model file written again with the two numbers our HMI learns from the
// car (Energy::lossFit). Keep the formulas the same as the script's: with its own numbers rewrite() gives the script's
// file byte for byte (test/ev-check.sh).
#pragma once
#include <QtCore/qbytearray.h>
#include <QtCore/qstring.h>

namespace EvModel {
double wheelPower(double v);                             // W at the wheels at v m/s (road load), never below 0
double drivetrainLoss(double v, double p, double share); // W lost at v m/s and wheel power p; share of p
double auxPower(double t, double perK);                  // W besides driving at outside t °C; perK below 18 °C
// The model file `in` with its drivetrain loss table (field 3) and auxiliary power table (7) worked out again; every
// other field as it was. False: not a model in the layout make-ev-model.py writes (out untouched).
bool rewrite(const QByteArray &in, double share, double perK, QByteArray &out);
// rewrite() on the file at path (nachmi-aa's ev-model.bin; no file: Maps EV routing is off, nothing to do). Logs.
void update(const QString &path, double share, double perK, double km);
bool selfTest();
}
