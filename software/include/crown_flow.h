#ifndef CROWN_FLOW_H
#define CROWN_FLOW_H

#define CROWN_PISTONS 8
#define CROWN_RIDGES 6

#ifdef __cplusplus
extern "C" {

#endif

/* Lumped external-flow model: water moves axially through the annulus between
 * the corrugated stator (outside surface) and a confining radius r_out, and
 * passes the ridges in series. All lengths in metres, SI units. */
typedef struct {
    double r_crest, r_trough, r_out;  /* stator radii at ridge peak / valley, confinement radius */
    double pitch;                     /* axial distance between ridge peaks */
    double piston_r;                  /* main piston tube radius (primary flow) */
    double bypass_r, bypass_cd;       /* 0.25-unit tube per station: bypass/feedback channel, discharge coeff. */
    double rho, mu;                   /* water density, dynamic viscosity */
} CrownFlow;

/* Geometry from the Nomad model (crest 3.56, trough 2.23, pitch 2.21, main tube
 * 0.5, bypass tube 0.25 scene units) and the builder's values: shroud radius 4.5
 * scene units, 1 scene unit = scale_m metres (use 0.01). */
void crown_flow_default(CrownFlow* f, double scale_m);

/* Volume flow driven by the 8 pistons of one Crown from piston speeds (m/s). */
double crown_flow_piston_q(const CrownFlow* f, const double speed[CROWN_PISTONS]);

/* Flow leaving through the 8 bypass tubes at inlet gauge pressure p_in (orifice law). */
double crown_flow_bypass_q(const CrownFlow* f, double p_in);

/* Series loss over the 6 ridges for piston flow q (m^3/s); the bypass leak is subtracted first. peak_p[i] is the pressure at
 * the crest of ridge i (where Luna reads); dp[i] is the net loss of ridge i.
 * Returns the total loss. p_in is the pressure entering ridge 1. */
double crown_flow_ridges(const CrownFlow* f, double q, double p_in,
                         double peak_p[CROWN_RIDGES], double dp[CROWN_RIDGES]);

#ifdef __cplusplus
}
#endif

#endif
