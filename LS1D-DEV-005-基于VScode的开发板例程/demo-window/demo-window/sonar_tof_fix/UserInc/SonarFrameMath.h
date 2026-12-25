#ifndef SONAR_FRAME_MATH_H
#define SONAR_FRAME_MATH_H

#ifdef _LS1D6_H_
/* Vendor ls1d.h defines int8_t as plain char, conflicting with libc stdint. */
typedef signed long long int64_t;
#else
#include <stdint.h>
#endif

#define SONAR_HITS 12
#define SONAR_TRIM 3
#define SONAR_USED (SONAR_HITS - 2 * SONAR_TRIM)
#define SONAR_MIN_PS 10000000L
#define SONAR_MAX_PS 500000000L
/* Diagnostic limits, not a calibrated acoustic period or zero offset. */
#define SONAR_STEP_PS 300000L
#define SONAR_PERIOD_MIN_PS 700000L
#define SONAR_PERIOD_MAX_PS 1300000L
#define SONAR_WARMUP 1u
#define SONAR_BAD_F 2u
#define SONAR_BAD_B 4u
#define SONAR_BRANCH 8u
#define SONAR_RANGE 16u

typedef struct {
    int32_t start[2], end[2][SONAR_HITS], tof[2][SONAR_HITS];
    int32_t mean[2], mean_end[2], dtof, dtof_end;
    int32_t period[2], residual_pp[2];
    uint32_t flags;
} SonarFrameMath;

typedef struct {
    int32_t anchor[2];
    uint8_t count, locked, ambiguous;
} SonarTracker;

int32_t SonarTicksToPs(int32_t ticks);
void SonarCalculate(const int32_t start_ticks[2],
                    const int32_t end_ticks[2][SONAR_HITS], SonarFrameMath *out);
void SonarTrackReset(SonarTracker *tracker);
uint32_t SonarTrack(SonarTracker *tracker, const SonarFrameMath *frame);

#endif
