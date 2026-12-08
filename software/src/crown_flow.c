#include "crown_flow.h"
#include <math.h>

void crown_flow_default(CrownFlow* f, double scale_m) {
    f->r_crest = 3.564 * scale_m;
    f->r_trough = 2.229 * scale_m;
    f->r_out = 4.5 * scale_m;
    f->pitch = 2.212 * scale_m;
    f->piston_r = 0.5 * scale_m;
    f->bypass_r = 0.25 * scale_m;
    f->bypass_cd = 0.6;
    f->rho = 998.0;
    f->mu = 1.0e-3;
}

double crown_flow_piston_q(const CrownFlow* f, const double speed[CROWN_PISTONS]) {
    double sum = 0.0;
    for (int k = 0; k < CROWN_PISTONS; ++k) sum += speed[k];
    return 3.14159265358979 * f->piston_r * f->piston_r * sum;
}

double crown_flow_bypass_q(const CrownFlow* f, double p_in) {
    if (p_in <= 0.0) return 0.0;
    return CROWN_PISTONS * f->bypass_cd * 3.14159265358979 * f->bypass_r * f->bypass_r *
           sqrt(2.0 * p_in / f->rho);
}

static double darcy(double re) {
    if (re < 1.0) return 64.0;
    return re < 2300.0 ? 64.0 / re : 0.316 * pow(re, -0.25); /* laminar / Blasius */
}

double crown_flow_ridges(const CrownFlow* f, double q, double p_in,
                         double peak_p[CROWN_RIDGES], double dp[CROWN_RIDGES]) {
    const double pi = 3.14159265358979;
    double leak = crown_flow_bypass_q(f, p_in);
    q = q > 0.0 ? (q > leak ? q - leak : 0.0) : q;
    double a_t = pi * (f->r_out * f->r_out - f->r_trough * f->r_trough); /* valley area */
    double a_c = pi * (f->r_out * f->r_out - f->r_crest * f->r_crest);   /* crest area */
    double dh_t = 2.0 * (f->r_out - f->r_trough), dh_c = 2.0 * (f->r_out - f->r_crest);
    double dh_m = 0.5 * (dh_t + dh_c), a_m = 0.5 * (a_t + a_c);
    double v_t = q / a_t, v_c = q / a_c, v_m = q / a_m;
    double wall = f->pitch * 1.2; /* wetted path over one wave: sinusoid arc length, about 1.2 x pitch */
    double ratio = a_c / a_t;
    double k_c = 0.5 * (1.0 - ratio), k_e = (1.0 - ratio) * (1.0 - ratio); /* sudden contraction / expansion */
    double re = f->rho * fabs(v_m) * dh_m / f->mu;
    double fric = darcy(re) * (wall / dh_m) * 0.5 * f->rho * v_m * fabs(v_m);
    double p = p_in, total = 0.0;
    for (int i = 0; i < CROWN_RIDGES; ++i) {
        double dyn_c = 0.5 * f->rho * v_c * fabs(v_c), dyn_t = 0.5 * f->rho * v_t * fabs(v_t);
        /* valley -> crest: Bernoulli drop, contraction loss, half the wall friction */
        peak_p[i] = p - (dyn_c - dyn_t) - k_c * dyn_c - 0.5 * fric;
        /* crest -> next valley: pressure recovery less expansion loss, half the friction */
        double next = peak_p[i] + (dyn_c - dyn_t) - k_e * dyn_c - 0.5 * fric;
        dp[i] = p - next;
        total += dp[i];
        p = next;
    }
    return total;
}
