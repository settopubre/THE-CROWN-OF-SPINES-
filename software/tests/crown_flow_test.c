#include "crown_flow.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

int main(void) {
    CrownFlow f; crown_flow_default(&f, 0.01); /* 1 scene unit = 1 cm */
    double speed[CROWN_PISTONS], peak[CROWN_RIDGES], dp[CROWN_RIDGES];
    for (int k = 0; k < CROWN_PISTONS; ++k) speed[k] = 0.5;
    double q = crown_flow_piston_q(&f, speed);
    CHECK(fabs(q - 8 * 3.14159265358979 * 0.005 * 0.005 * 0.5) < 1e-12);

    double total = crown_flow_ridges(&f, q, 0.0, peak, dp);
    double sum = 0;
    for (int i = 0; i < CROWN_RIDGES; ++i) { sum += dp[i]; CHECK(dp[i] > 0); CHECK(peak[i] < 0); }
    CHECK(fabs(sum - total) < 1e-9 * fabs(total));        /* series: ridge losses add */
    CHECK(fabs(dp[0] - dp[5]) < 1e-9 * dp[0]);            /* identical ridges */

    double total2 = crown_flow_ridges(&f, 2 * q, 0.0, peak, dp);
    CHECK(total2 > 3.0 * total && total2 < 4.2 * total);  /* about quadratic in Q */
    CHECK(crown_flow_ridges(&f, 0.0, 5.0, peak, dp) == 0.0 && peak[3] == 5.0);

    crown_flow_ridges(&f, q, 0.0, peak, dp);
    printf("Q = %.3e m^3/s, total loss over 6 ridges = %.1f Pa\n", q, total);
    for (int i = 0; i < CROWN_RIDGES; ++i)
        printf("ridge %d: peak pressure %.1f Pa, net loss %.1f Pa\n", i + 1, peak[i], dp[i]);
    puts("PASS: piston flow, series ridge loss, quadratic scaling, zero flow");
    return 0;
}
