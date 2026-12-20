// Log lines on stderr: "<hh:mm:ss.zzz> <area>: <text>". nachmi.cmd saves them (NACHMI-hmi.out) and the tests grep
// them, so the formats are part of the interface.
#pragma once
#include <QtCore/qdatetime.h>
#include <QtCore/qstring.h>
#include <stdio.h>

inline QString stamp() { return QTime::currentTime().toString("hh:mm:ss.zzz"); }

inline void logLine(const char *area, const QString &text)
{
    fprintf(stderr, "%s %s: %s\n", qPrintable(stamp()), area, qPrintable(text));
}
