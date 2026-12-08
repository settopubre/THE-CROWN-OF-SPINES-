#include "crown_live.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void run(CrownLive* cl, int ticks, double* max_gain4, double* min_crest, int* saw_compress) {
    for (int i = 0; i < ticks; ++i) {
        assert(crown_live_step(cl) == 0);
        if (cl->gain[3] > *max_gain4) *max_gain4 = cl->gain[3];
        for (int r = 0; r < 6; ++r) if (cl->crest[r] < *min_crest) *min_crest = cl->crest[r];
        if (!strcmp(cl->mars, "COMPRESS")) *saw_compress = 1;
    }
}

int main(void) {
    CrownLive cl;
    assert(crown_live_init(&cl, "scripts/crown_sigils.lua") == 0);
    double g = 1, minc = 1e9, peak = 0; int comp = 0, cycles0;
    run(&cl, 60 * 14, &g, &minc, &comp);   /* healthy: at least one full cycle */
    cycles0 = cl.cycle;
    assert(comp && cycles0 >= 1);
    assert(g < 1.001);                     /* no loss, so no gain */
    /* A cycle: strokes must have moved. */
    for (int i = 0; i < 60 * 8; ++i) { crown_live_step(&cl); for (int k = 0; k < 8; ++k) peak = fmax(peak, cl.target[0][k]); }
    assert(peak > 0.9);
    /* Ridge 4 loses 60 Pa: Mars gain at ridge 4 must rise above 1 and stay within gain_max. */
    crown_live_set_loss(&cl, 4, 60.0);
    g = 1; run(&cl, 60 * 14, &g, &minc, &comp);
    printf("ridge 4 gain with loss: %.3f, cycles %d, min crest %.1f Pa\n", g, cl.cycle, minc);
    assert(g > 1.05 && g <= 3.0);
    assert(cl.cycle > cycles0);
    printf("faults %d minc %.2f reason %s\n", cl.faults, minc, cl.reason); fflush(stdout);
    assert(cl.faults == 0);
    crown_live_close(&cl);
    puts("crown_live: PASS");
    return 0;
}
