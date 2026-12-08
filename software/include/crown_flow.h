#ifndef CROWN_FLOW_H
#define CROWN_FLOW_H

#define CROWN_PISTONS 8
#define CROWN_RIDGES 6

/* Lumped external-flow model: water moves axially through the annulus between
 * the corrugated stator (outside surface) and a confining radius r_out, and
 * passes the ridges in series. All lengths in metres, SI units. */
typedef struct {
    double r_crest, r_trough, r_out;  /* stator radii at ridge peak / valley, confinement radius */
    double pitch;                     /* axial distance between ridge peaks */
    double piston_r;                  /* piston radius */
    double rho, mu;                   /* water density, dynamic viscosity */
} CrownFlow;

/* Geometry ratios taken from the Nomad model (crest 3.56, trough 2.23, pitch
 * 2.21, piston radius about 0.5 scene units). scale_m is metres per scene unit;
 * r_out is an assumption (1.35 x crest radius) because the model has no shroud. */
void crown_flow_default(CrownFlow* f, double scale_m);

/* Volume flow driven by the 8 pistons of one Crown from piston speeds (m/s). */
double crown_flow_piston_q(const CrownFlow* f, const double speed[CROWN_PISTONS]);

/* Series loss over the 6 ridges for flow q (m^3/s). peak_p[i] is the pressure at
 * the crest of ridge i (where Luna reads); dp[i] is the net loss of ridge i.
 * Returns the total loss. p_in is the pressure entering ridge 1. */
double crown_flow_ridges(const CrownFlow* f, double q, double p_in,
                         double peak_p[CROWN_RIDGES], double dp[CROWN_RIDGES]);

#endif
