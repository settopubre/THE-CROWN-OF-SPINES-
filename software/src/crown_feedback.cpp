#include "crown_feedback.h"
#include <algorithm>
#include <cmath>

extern "C" {

void crown_feedback_init(CrownFeedback* fb, const double ref[CROWN_FB_RIDGES], double scale, double gain_max) {
    for (int i = 0; i < CROWN_FB_RIDGES; ++i) {
        fb->ref[i] = ref[i];
        fb->gain[i] = 1.0;
        fb->integ[i] = 0.0;
    }
    fb->kp = 0.5;
    fb->ki = 2.0;
    fb->scale = scale > 0.0 ? scale : 1.0;
    fb->deadband = 0.02 * fb->scale;
    fb->gain_max = gain_max > 1.0 ? gain_max : 1.0;
    fb->slew = 4.0;
}

int crown_feedback_step(CrownFeedback* fb, const double p[CROWN_FB_RIDGES], double dt, double gain_out[CROWN_FB_RIDGES]) {
    if (!(dt > 0.0) || !std::isfinite(dt)) return -1;
    for (int i = 0; i < CROWN_FB_RIDGES; ++i)
        if (!std::isfinite(p[i])) return -1;
    const double span = fb->gain_max - 1.0;
    for (int i = 0; i < CROWN_FB_RIDGES; ++i) {
        double deficit = fb->ref[i] - p[i];                 /* positive = pressure drop */
        double e = deficit / fb->scale;
        if (deficit > 0.0 && deficit <= fb->deadband) e = 0.0;  /* ignore small drops */
        double ilim = span / (fb->ki > 0.0 ? fb->ki : 1.0);
        /* PI with the output floored at 1: the integral falls when pressure is above target, so gains relax. */
        fb->integ[i] = std::min(std::max(fb->integ[i] + e * dt, 0.0), ilim);
        double want = 1.0 + fb->kp * std::max(e, 0.0) + fb->ki * fb->integ[i];
        want = std::min(std::max(want, 1.0), fb->gain_max);
        double step = fb->slew * dt;
        fb->gain[i] += std::min(std::max(want - fb->gain[i], -step), step);
    }
    if (gain_out) std::copy(fb->gain, fb->gain + CROWN_FB_RIDGES, gain_out);
    return 0;
}

}
