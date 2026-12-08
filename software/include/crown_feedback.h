#ifndef CROWN_FEEDBACK_H
#define CROWN_FEEDBACK_H

#define CROWN_FB_RIDGES 6

#ifdef __cplusplus
extern "C" {
#endif

/* Luna -> Mars loop. Luna supplies the 6 ridge-crest pressures; each ridge whose
 * pressure falls below its reference gets a piston speed gain above 1, which Mars
 * applies while the wave is on that section. Gains relax back to 1 once the
 * pressure recovers. */
typedef struct {
    double ref[CROWN_FB_RIDGES];    /* target crest pressure per ridge */
    double gain[CROWN_FB_RIDGES];   /* current speed gain, 1 .. gain_max */
    double integ[CROWN_FB_RIDGES];  /* integral of pressure deficit (anti-windup clamped) */
    double kp, ki;                  /* per unit of (deficit / scale) and per second */
    double scale;                   /* pressure scale that normalises the deficit */
    double deadband;                /* deficits below this are ignored (same units as pressure) */
    double gain_max;                /* upper limit on the speed gain */
    double slew;                    /* largest gain change per second */
} CrownFeedback;

void crown_feedback_init(CrownFeedback* fb, const double ref[CROWN_FB_RIDGES], double scale, double gain_max);
/* One fixed step of dt seconds. Writes the 6 gains to gain_out (may be NULL). Returns 0, or -1 on bad input
 * (non-finite pressure or dt <= 0); on error the gains are left unchanged. */
int crown_feedback_step(CrownFeedback* fb, const double p[CROWN_FB_RIDGES], double dt, double gain_out[CROWN_FB_RIDGES]);

#ifdef __cplusplus
}
#endif
#endif
