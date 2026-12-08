#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include "SonarFrameMath.h"

static int32_t ticks(int32_t ps) { return (int32_t)((int64_t)ps * 131072 / 125000); }
static void fixture(int32_t start[2], int32_t ends[2][SONAR_HITS], int32_t shift_b)
{
    unsigned d, i;
    start[0] = ticks(-20000); start[1] = ticks(30000);
    for (d = 0; d < 2; ++d)
        for (i = 0; i < SONAR_HITS; ++i)
            ends[d][i] = ticks(60000000 + i * 964000 + (d ? shift_b : 0)) + start[d];
}
int main(void)
{
    int32_t st[2], end[2][SONAR_HITS];
    SonarFrameMath f;
    SonarTracker tracker;
    unsigned i;
    assert(SonarTicksToPs(131072) == 125000);
    assert(SonarTicksToPs(-131072) == -125000);
    assert(SonarTicksToPs(INT_MIN) == -2048000000);
    fixture(st, end, 100000);
    SonarCalculate(st, end, &f);
    assert(f.flags == 0 && f.start[0] < 0);
    assert(f.mean[0] >= 65301998 && f.mean[0] <= 65302002);
    assert(f.dtof >= 99998 && f.dtof <= 100002);
    assert(f.dtof == f.mean[1] - f.mean[0]);
    assert(f.dtof_end - f.dtof == f.start[1] - f.start[0]);
    /* First hit changes must not silently replace the middle-six mean. */
    end[1][0] += ticks(964000);
    SonarCalculate(st, end, &f);
    assert(f.flags & SONAR_BAD_B);
    assert(f.dtof >= 99998 && f.dtof <= 100002);
    /* One lost cycle in the middle of the train is detected. */
    fixture(st, end, 100000);
    for (i = 6; i < SONAR_HITS; ++i) end[1][i] += ticks(964000);
    SonarCalculate(st, end, &f);
    assert(f.flags & SONAR_BAD_B);
    /* A whole shifted train still has good spacing: temporal guard must catch it. */
    fixture(st, end, 100000);
    SonarCalculate(st, end, &f);
    SonarTrackReset(&tracker);
    assert(SonarTrack(&tracker, &f) == SONAR_WARMUP);
    assert(SonarTrack(&tracker, &f) == SONAR_WARMUP);
    assert(SonarTrack(&tracker, &f) == 0);
    fixture(st, end, 1064000);
    SonarCalculate(st, end, &f);
    assert(f.flags == 0);
    for (i = 0; i < 20; ++i) assert(SonarTrack(&tracker, &f) & SONAR_BRANCH);
    assert(f.dtof > 1063998); /* No modulo folding or invented correction. */
    fixture(st, end, 100000);
    SonarCalculate(st, end, &f);
    assert(SonarTrack(&tracker, &f) & SONAR_BRANCH); /* Explicit restart required. */
    SonarTrackReset(&tracker);
    assert(SonarTrack(&tracker, &f) == SONAR_WARMUP);
    /* Reverse-flow sign and a negative whole-cycle jump. */
    fixture(st, end, -100000);
    SonarCalculate(st, end, &f);
    assert(f.dtof < 0 && f.flags == 0);
    SonarTrackReset(&tracker);
    for (i = 0; i < 3; ++i) SonarTrack(&tracker, &f);
    fixture(st, end, -1064000);
    SonarCalculate(st, end, &f);
    assert(SonarTrack(&tracker, &f) & SONAR_BRANCH);
    /* Corrupt signed extremes must fail without wraparound acceptance. */
    fixture(st, end, 100000);
    st[0] = INT_MIN; end[0][5] = INT_MAX;
    SonarCalculate(st, end, &f);
    assert((f.flags & SONAR_RANGE) && f.mean[0] == 0 && f.mean[1] == 0);
    puts("PASS: signed conversion, paired means, identities, per-hit/whole-train slips, latch, reverse flow, corrupt input");
    return 0;
}
