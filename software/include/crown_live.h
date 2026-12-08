#ifndef CROWN_LIVE_H
#define CROWN_LIVE_H

#include "crown_flow.h"
#include "crown_feedback.h"

#ifdef __cplusplus
extern "C" {
#endif

struct lua_State;

/* Live Crown pair: the Lua sigil controller (Mars drive, Luna readout) running against a lumped plant.
 * Each step: plant -> Luna reads the 6 crest pressures -> C++ feedback -> gains -> Mars wave -> piston strokes. */
typedef struct {
    struct lua_State* L;
    CrownFlow flow;
    CrownFeedback fb;
    int ref;                       /* Lua registry reference to the controller */
    double dt;
    double gap, p_ch;              /* common gap (scene units), chamber pressure (Pa) */
    double loss[CROWN_RIDGES];     /* injected pressure loss per ridge (Pa) */
    double crest[CROWN_RIDGES];    /* Luna: crest pressures */
    double target[2][CROWN_PISTONS]; /* Mars: stroke fraction 0..1 for sinner, saint */
    double stroke[2][CROWN_PISTONS]; /* smoothed for display */
    double gain[CROWN_RIDGES];
    int ridge, cycle, started, faults;     /* ridge the wave is on (1..6, 0 when idle) */
    char sol[16], mars[16], saturn[16], reason[24], valve[16];
    double valve_id;
} CrownLive;

/* script_path is crown_sigils.lua. Returns 0 on success. */
int crown_live_init(CrownLive* cl, const char* script_path);
void crown_live_close(CrownLive* cl);
/* Advance one fixed tick of cl->dt seconds. A faulted controller is reset and restarted. */
int crown_live_step(CrownLive* cl);
/* Smooth the displayed strokes by real time dt (seconds). */
void crown_live_smooth(CrownLive* cl, double dt);
/* Inject (or clear, with 0) a pressure loss in Pa at ridge 1..6. */
void crown_live_set_loss(CrownLive* cl, int ridge, double pa);

#ifdef __cplusplus
}
#endif
#endif
