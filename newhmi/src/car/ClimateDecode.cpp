#include "ClimateDecode.h"
#include <stdio.h>

QString tempFromLevel(int level, int centreCode)
{
    static const int halfSteps[] = { -14, -12, -10, -8, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 8, 10, 12, 14 };
    if (level == 0)
        return "LO";
    if (level == 22)
        return "HI";
    if (level < 0 || level > 22 || centreCode < 0 || centreCode > 7)
        return QString();
    return QString::number(18 + centreCode + halfSteps[level - 1] / 2.0);
}

int climateSelfTest()
{
    // vendor curve around centre 21 (634 = 3); levels 6/8/11/14 were also seen on the car
    const char *want[] = { "LO", "14", "18.5", "19.5", "21", "22.5", "25", "28", "HI" };
    const int levels[] = { 0, 1, 6, 8, 11, 14, 18, 21, 22 };
    for (int i = 0; i < 9; ++i)
        if (tempFromLevel(levels[i], 3) != want[i]) {
            fprintf(stderr, "selftest: level %d gave %s, want %s\n", levels[i], qPrintable(tempFromLevel(levels[i], 3)), want[i]);
            return 1;
        }
    fprintf(stderr, "selftest: ok\n");
    return 0;
}
