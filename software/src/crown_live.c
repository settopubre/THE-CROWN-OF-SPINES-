#include "crown_live.h"
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define V0 0.5          /* nominal piston speed, m/s */
#define P_BASE 20.0     /* Pa at the open gap */
#define P_SPAN 130.0    /* extra Pa when compressed to the trap gap */
#define P_END 5.0       /* residual after release */
#define GAP_RATE 1.0    /* scene units per second */

static int l_feedback(lua_State* L) {
    CrownLive* cl = lua_touserdata(L, lua_upvalueindex(1));
    double p[CROWN_RIDGES], g[CROWN_RIDGES];
    luaL_checktype(L, 1, LUA_TTABLE);
    for (int i = 0; i < CROWN_RIDGES; ++i) {
        lua_rawgeti(L, 1, i + 1);
        p[i] = lua_tonumber(L, -1);
        lua_pop(L, 1);
    }
    if (crown_feedback_step(&cl->fb, p, luaL_checknumber(L, 2), g) != 0) return luaL_error(L, "bad pressure");
    lua_createtable(L, CROWN_RIDGES, 0);
    for (int i = 0; i < CROWN_RIDGES; ++i) { lua_pushnumber(L, g[i]); lua_rawseti(L, -2, i + 1); }
    return 1;
}

static void set_str(char* dst, size_t n, const char* s) { snprintf(dst, n, "%s", s ? s : ""); }

int crown_live_init(CrownLive* cl, const char* path) {
    memset(cl, 0, sizeof(*cl));
    cl->L = luaL_newstate();
    if (!cl->L) return -1;
    luaL_openlibs(cl->L);
    if (luaL_loadfile(cl->L, path) != 0 || lua_pcall(cl->L, 0, 1, 0) != 0) {
        fprintf(stderr, "crown_live: %s\n", lua_tostring(cl->L, -1));
        crown_live_close(cl);
        return -1;
    }
    lua_getfield(cl->L, -1, "new");
    cl->dt = 1.0 / 60.0;
    crown_flow_default(&cl->flow, 0.01);
    double ref[CROWN_RIDGES] = {1, 1, 1, 1, 1, 1};
    crown_feedback_init(&cl->fb, ref, 100.0, 3.0);
    for (int i = 0; i < CROWN_RIDGES; ++i) cl->gain[i] = 1.0;
    cl->gap = 2.0; cl->p_ch = P_BASE;
    set_str(cl->valve, sizeof cl->valve, "SEALED");
    /* config table: M.new(config) */
    lua_createtable(cl->L, 0, 16);
    lua_pushlightuserdata(cl->L, cl);
    lua_pushcclosure(cl->L, l_feedback, 1);
    lua_setfield(cl->L, -2, "feedback");
    const struct { const char* k; double v; } cfg[] = {
        {"dt", 1.0 / 60.0}, {"gap_min", 1}, {"gap_trap", 2}, {"gap_open", 4}, {"gap_max", 5},
        {"pressure_min", 1}, {"pressure_max", 400}, {"release_pressure", 40},
        {"ack_ticks", 5}, {"phase_ticks", 600}, {"sense_ticks", 60}, {"ridge_ticks", 20}, {"gain_max", 3}};
    for (size_t i = 0; i < sizeof cfg / sizeof *cfg; ++i) { lua_pushnumber(cl->L, cfg[i].v); lua_setfield(cl->L, -2, cfg[i].k); }
    if (lua_pcall(cl->L, 1, 1, 0) != 0) {
        fprintf(stderr, "crown_live: %s\n", lua_tostring(cl->L, -1));
        crown_live_close(cl);
        return -1;
    }
    cl->ref = luaL_ref(cl->L, LUA_REGISTRYINDEX);
    lua_settop(cl->L, 0);
    return 0;
}

void crown_live_close(CrownLive* cl) {
    if (cl->L) lua_close(cl->L);
    cl->L = NULL;
}

void crown_live_set_loss(CrownLive* cl, int ridge, double pa) {
    if (ridge >= 1 && ridge <= CROWN_RIDGES) cl->loss[ridge - 1] = pa;
}

/* Crest pressures for chamber pressure p_ch. Each ridge's piston section adds head 0.5 rho v^2 (g^2 - 1)
 * for its gain g; loss[] is subtracted. This is a stand-in plant, not CFD. */
static void plant_crests(const CrownLive* cl, const double gain[CROWN_RIDGES], int with_loss, double out[CROWN_RIDGES]) {
    double speed[CROWN_PISTONS], peak[CROWN_RIDGES], dp[CROWN_RIDGES];
    for (int k = 0; k < CROWN_PISTONS; ++k) speed[k] = V0 * cl->target[0][k];
    crown_flow_ridges(&cl->flow, crown_flow_piston_q(&cl->flow, speed), cl->p_ch, peak, dp);
    for (int i = 0; i < CROWN_RIDGES; ++i)
        out[i] = peak[i] + 0.5 * cl->flow.rho * V0 * V0 * (gain[i] * gain[i] - 1.0) - (with_loss ? fmin(cl->loss[i], 0.4 * cl->p_ch) : 0.0);
}

static void push_end(lua_State* L, const char* valve, double id) {
    lua_createtable(L, 0, 3);
    lua_pushboolean(L, 1); lua_setfield(L, -2, "online");
    lua_pushstring(L, valve); lua_setfield(L, -2, "valve");
    lua_pushnumber(L, id); lua_setfield(L, -2, "valve_id");
}

static const char* field_str(lua_State* L, int t, const char* key) {
    lua_getfield(L, t, key);
    const char* s = lua_tostring(L, -1);
    lua_pop(L, 1);
    return s;
}

static int call_step(CrownLive* cl, const char* event, double q) {
    lua_State* L = cl->L;
    lua_rawgeti(L, LUA_REGISTRYINDEX, cl->ref);
    lua_getfield(L, -1, "step");
    lua_pushvalue(L, -2);
    lua_pushstring(L, event);
    lua_createtable(L, 0, 8);
    lua_pushnumber(L, cl->gap); lua_setfield(L, -2, "gap");
    lua_pushnumber(L, q); lua_setfield(L, -2, "q_sinner");
    lua_pushnumber(L, q); lua_setfield(L, -2, "q_saint");
    lua_createtable(L, CROWN_RIDGES, 0);
    for (int i = 0; i < CROWN_RIDGES; ++i) { lua_pushnumber(L, cl->crest[i]); lua_rawseti(L, -2, i + 1); }
    lua_setfield(L, -2, "ridge_pressure");
    push_end(L, cl->valve, cl->valve_id); lua_setfield(L, -2, "sinner");
    push_end(L, cl->valve, cl->valve_id); lua_setfield(L, -2, "saint");
    if (lua_pcall(L, 3, 1, 0) != 0) {
        fprintf(stderr, "crown_live: %s\n", lua_tostring(L, -1));
        lua_settop(L, 0);
        return -1;
    }
    int out = lua_gettop(L);
    const char* mars = field_str(L, out, "mars");
    set_str(cl->sol, sizeof cl->sol, field_str(L, out, "sol"));
    set_str(cl->mars, sizeof cl->mars, mars);
    set_str(cl->saturn, sizeof cl->saturn, field_str(L, out, "saturn"));
    set_str(cl->reason, sizeof cl->reason, field_str(L, out, "reason"));
    const char* v = field_str(L, out, "venus");
    if (v) { set_str(cl->valve, sizeof cl->valve, v); }
    lua_getfield(L, out, "valve_id"); cl->valve_id = lua_tonumber(L, -1); lua_pop(L, 1);
    lua_getfield(L, out, "cycle"); cl->cycle = (int)lua_tointeger(L, -1); lua_pop(L, 1);
    lua_getfield(L, out, "ridge"); cl->ridge = lua_isnil(L, -1) ? 0 : (int)lua_tointeger(L, -1); lua_pop(L, 1);
    lua_getfield(L, out, "ridge_gain");
    for (int i = 0; i < CROWN_RIDGES; ++i) { lua_rawgeti(L, -1, i + 1); cl->gain[i] = lua_tonumber(L, -1); lua_pop(L, 1); }
    lua_pop(L, 1);
    lua_getfield(L, out, "pistons");
    const char* ring[2] = {"sinner", "saint"};
    for (int r = 0; r < 2; ++r) {
        lua_getfield(L, -1, ring[r]);
        for (int k = 0; k < CROWN_PISTONS; ++k) { lua_rawgeti(L, -1, k + 1); cl->target[r][k] = lua_tonumber(L, -1); lua_pop(L, 1); }
        lua_pop(L, 1);
    }
    lua_settop(L, 0);
    return 0;
}

int crown_live_step(CrownLive* cl) {
    const double dt = cl->dt;
    /* Plant: gap follows Mars, chamber pressure follows the gap and the valves. */
    if (!strcmp(cl->mars, "EXPAND")) cl->gap = fmin(cl->gap + GAP_RATE * dt, 5.0);
    else if (!strcmp(cl->mars, "COMPRESS")) cl->gap = fmax(cl->gap - GAP_RATE * dt, 1.0);
    if (!strcmp(cl->valve, "INLET")) cl->p_ch += (P_BASE - cl->p_ch) * (1.0 - exp(-dt / 0.15));
    else if (!strcmp(cl->valve, "OUTLET")) cl->p_ch += (P_END - cl->p_ch) * (1.0 - exp(-dt / 0.4));
    else if (!strcmp(cl->mars, "COMPRESS")) cl->p_ch = P_BASE + P_SPAN * (4.0 - cl->gap) / 2.0;
    /* Luna reads the crests; the healthy profile at the same chamber pressure is the reference. */
    const double unity[CROWN_RIDGES] = {1, 1, 1, 1, 1, 1};
    plant_crests(cl, unity, 0, cl->fb.ref);
    plant_crests(cl, cl->gain, 1, cl->crest);
    for (int i = 0; i < CROWN_RIDGES; ++i) cl->crest[i] = fmax(cl->crest[i], 0.0);
    double q = !strcmp(cl->valve, "OUTLET") ? -1e-6 * cl->p_ch : 0.0;
    if (!cl->started || !strcmp(cl->saturn, "FAULT") || !strcmp(cl->saturn, "STOPPED")) {
        const char* ev = !cl->started ? "start" : "reset";
        if (cl->started) ++cl->faults;
        int rc = call_step(cl, ev, q);
        if (rc == 0 && !strcmp(cl->saturn, "READY")) rc = call_step(cl, "start", q);
        if (rc == 0 && !strcmp(cl->saturn, "ACTIVE")) cl->started = 1;
        if (!cl->started && rc == 0 && strcmp(cl->saturn, "FAULT") == 0) {
            fprintf(stderr, "crown_live: start refused (%s)\n", cl->reason);
            return -1;
        }
        return rc;
    }
    return call_step(cl, "tick", q);
}

void crown_live_smooth(CrownLive* cl, double dt) {
    double a = 1.0 - exp(-dt / 0.08);
    for (int r = 0; r < 2; ++r)
        for (int k = 0; k < CROWN_PISTONS; ++k) cl->stroke[r][k] += (cl->target[r][k] - cl->stroke[r][k]) * a;
}
