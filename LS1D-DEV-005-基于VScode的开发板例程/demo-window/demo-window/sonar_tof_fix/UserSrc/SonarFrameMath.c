#include "SonarFrameMath.h"

static int32_t abs32(int32_t v) { return v < 0 ? -v : v; }

/* Consecutive self-consistent frames needed to leave AMBIG. */
#define SONAR_RELOCK_FRAMES 3u

/* Signed 15.17 * 125000 ps. Exact integer rounding, including negative start. */
int32_t SonarTicksToPs(int32_t ticks)
{
    int64_t v = (int64_t)ticks * 15625;
    if (v < 0) return -(int32_t)((-v + 8192) >> 14);
    return (int32_t)((v + 8192) >> 14);
}

static int32_t median(int32_t *v, unsigned n)
{
    unsigned i, j;
    for (i = 1; i < n; ++i) {
        int32_t x = v[i];
        for (j = i; j && v[j - 1] > x; --j) v[j] = v[j - 1];
        v[j] = x;
    }
    return v[n / 2];
}

void SonarCalculate(const int32_t start_ticks[2],
                    const int32_t end_ticks[2][SONAR_HITS], SonarFrameMath *out)
{
    unsigned d, i;
    out->flags = 0;
    for (d = 0; d < 2; ++d) {
        /* Six validated TOFs <= 500e6 ps fit in uint32_t (sum <= 3e9). */
        uint32_t sum = 0;
        int32_t gaps[SONAR_HITS - 1], lo = 0, hi = 0;
        uint32_t bad = d ? SONAR_BAD_B : SONAR_BAD_F;
        out->start[d] = SonarTicksToPs(start_ticks[d]);
        if (out->start[d] < -SONAR_MAX_PS || out->start[d] > SONAR_MAX_PS)
            out->flags |= SONAR_RANGE;
        for (i = 0; i < SONAR_HITS; ++i) {
            int64_t tof;
            out->end[d][i] = SonarTicksToPs(end_ticks[d][i]);
            tof = (int64_t)out->end[d][i] - out->start[d];
            if (tof < SONAR_MIN_PS || tof > SONAR_MAX_PS) out->flags |= SONAR_RANGE;
            /* Difference can exceed int32 on corrupt input; never narrow that value. */
            out->tof[d][i] = (tof < 0 || tof > SONAR_MAX_PS) ? 0 : (int32_t)tof;
            if (i >= SONAR_TRIM && i < SONAR_HITS - SONAR_TRIM)
                sum += (uint32_t)out->tof[d][i];
        }
        out->mean[d] = (int32_t)(sum / SONAR_USED);
        out->mean_end[d] = out->mean[d] + out->start[d];
        /* Preserve the exact start/end identities in the serial protocol. */
        out->period[d] = 0;
        out->residual_pp[d] = 0;
        if (out->flags & SONAR_RANGE) continue;
        for (i = 1; i < SONAR_HITS; ++i)
            gaps[i - 1] = out->tof[d][i] - out->tof[d][i - 1];
        out->period[d] = median(gaps, SONAR_HITS - 1);
        if (out->period[d] < SONAR_PERIOD_MIN_PS || out->period[d] > SONAR_PERIOD_MAX_PS) {
            out->flags |= bad;
            continue;
        }
        for (i = 0; i < SONAR_HITS; ++i) {
            int32_t r = out->tof[d][i] - out->tof[d][0] - (int32_t)i * out->period[d];
            if (r < lo) lo = r;
            if (r > hi) hi = r;
        }
        out->residual_pp[d] = hi - lo;
        if (hi - lo > SONAR_STEP_PS) out->flags |= bad;
    }
    if (out->flags & SONAR_RANGE) {
        out->mean[0] = out->mean[1] = 0;
        out->dtof = out->dtof_end = 0;
    } else {
        out->dtof = out->mean[1] - out->mean[0];
        out->dtof_end = out->mean_end[1] - out->mean_end[0];
    }
}

void SonarTrackReset(SonarTracker *t)
{
    t->anchor[0] = t->anchor[1] = 0;
    t->count = t->locked = t->ambiguous = 0;
}

/* A step is ambiguous, not evidence of an exact integer-cycle correction.
 * Never relock automatically to a different branch after N rejected frames. */
uint32_t SonarTrack(SonarTracker *t, const SonarFrameMath *f)
{
    unsigned d, same = 1;
    if (f->flags) { if (!t->locked) t->count = 0; return f->flags; }
    if (t->ambiguous) {
        /* Recovery: a branch that persists for SONAR_RELOCK_FRAMES consecutive
         * frames is the real signal again, so re-lock instead of staying
         * stuck in AMBIG until the next power cycle. */
        for (d = 0; d < 2; ++d)
            if (abs32(f->mean[d] - t->anchor[d]) > SONAR_STEP_PS) same = 0;
        if (!same) {
            t->anchor[0] = f->mean[0];
            t->anchor[1] = f->mean[1];
            t->count = 1;
            return SONAR_BRANCH;
        }
        if (t->count < SONAR_RELOCK_FRAMES) ++t->count;
        if (t->count >= SONAR_RELOCK_FRAMES) {
            t->ambiguous = 0;
            t->locked = 1;
            return 0;
        }
        return SONAR_BRANCH;
    }
    if (t->count) {
        for (d = 0; d < 2; ++d) {
            if (abs32(f->mean[d] - t->anchor[d]) > SONAR_STEP_PS) {
                if (t->locked) { t->ambiguous = 1; return SONAR_BRANCH; }
                t->count = 0;
                break;
            }
        }
    }
    t->anchor[0] = f->mean[0];
    t->anchor[1] = f->mean[1];
    if (t->count < 3) ++t->count;
    t->locked = t->count >= 3;
    return t->locked ? 0 : SONAR_WARMUP;
}
