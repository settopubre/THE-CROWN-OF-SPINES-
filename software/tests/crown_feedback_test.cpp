// Closed-loop check: Luna reads the 6 crests, Mars speeds up the section that drops.
#include "crown_feedback.h"
#include "crown_flow.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

int main() {
    CrownFlow f; crown_flow_default(&f, 0.01);
    const double v0 = 0.5;                                   // nominal piston speed, m/s
    double sp[CROWN_PISTONS]; for (double& s : sp) s = v0;
    const double q = crown_flow_piston_q(&f, sp);
    const double p_in = 200.0;                               // Pa gauge at the inlet
    double peak[CROWN_RIDGES], dp[CROWN_RIDGES];
    crown_flow_ridges(&f, q, p_in, peak, dp);

    CrownFeedback fb;
    crown_feedback_init(&fb, peak, 0.5 * f.rho * v0 * v0, 2.5); // scale = nominal piston head

    // Plant: crest pressure from the flow model, minus a disturbance at ridge 4, plus the head of the
    // pistons sweeping that section at gain g (stagnation head 0.5 rho v^2 relative to nominal).
    const double lose4 = 6.0;                                // Pa lost at ridge 4 (fouling, leak)
    double p[CROWN_RIDGES], gain[CROWN_RIDGES];
    const double dt = 0.05;
    for (int step = 0; step < 400; ++step) {
        for (int i = 0; i < CROWN_RIDGES; ++i) {
            double g = fb.gain[i];
            p[i] = peak[i] + 0.5 * f.rho * v0 * v0 * (g * g - 1.0) - (i == 3 ? lose4 : 0.0);
        }
        CHECK(crown_feedback_step(&fb, p, dt, gain) == 0);
        if (std::getenv("FBTRACE") && step % 10 == 0) std::printf("%d p4=%.2f g=%.3f\n", step, p[3], gain[3]);
        if (step == 0) {
            CHECK(gain[3] > 1.0);                            // ridge 4 reacts at once
            for (int i = 0; i < CROWN_RIDGES; ++i) if (i != 3) CHECK(gain[i] == 1.0);
        }
    }
    std::printf("ridge 4: pressure %.2f Pa (reference %.2f), gain %.2f\n", p[3], peak[3], gain[3]);
    CHECK(gain[3] > 1.005 && gain[3] <= 2.5);
    CHECK(std::fabs(p[3] - peak[3]) < 0.5 * lose4);          // deficit at least halved
    for (int i = 0; i < CROWN_RIDGES; ++i) if (i != 3) CHECK(gain[i] == 1.0);

    // Recovery: remove the disturbance and the gain must fall back to 1.
    for (int step = 0; step < 600; ++step) {
        for (int i = 0; i < CROWN_RIDGES; ++i) p[i] = peak[i] + 0.5 * f.rho * v0 * v0 * (fb.gain[i] * fb.gain[i] - 1.0);
        crown_feedback_step(&fb, p, dt, gain);
    }
    CHECK(gain[3] < 1.0005);

    // Bad input leaves the gains alone.
    double before = fb.gain[3]; p[2] = NAN;
    CHECK(crown_feedback_step(&fb, p, dt, gain) == -1 && fb.gain[3] == before);
    p[2] = peak[2];
    CHECK(crown_feedback_step(&fb, p, 0.0, gain) == -1);

    // Bypass tubes leak flow and so reduce the ridge loss at the same piston flow.
    double a[CROWN_RIDGES], b[CROWN_RIDGES];
    double with = crown_flow_ridges(&f, q, 200.0, a, b);
    double none = crown_flow_ridges(&f, q, 0.0, a, b);
    CHECK(crown_flow_bypass_q(&f, 200.0) > 0.0 && with < none);
    std::puts("PASS: ridge 4 drop is compensated, gains relax, bad input rejected, bypass leaks");
    return 0;
}
