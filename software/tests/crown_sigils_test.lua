local sigils = dofile("scripts/crown_sigils.lua")
local config = {dt = 0.1, gap_min = 1, gap_trap = 2, gap_open = 4, gap_max = 5,
                pressure_min = 0.5, pressure_max = 4, release_pressure = 1.2,
                ack_ticks = 3, phase_ticks = 8, sense_ticks = 2, ridge_ticks = 2}

-- Same pressure at all 6 ridge crests unless a test sets them individually.
local function crest(s, v) s.ridge_pressure = {v, v, v, v, v, v} end

local function fixture()
    local function end_state() return {online = true, valve = "SEALED", valve_id = 0} end
    local c = sigils.new(config)
    local s = {gap = config.gap_trap, q_sinner = 0, q_saint = 0, sinner = end_state(), saint = end_state()}
    crest(s, 1.0)
    return c, s
end

local function ack(s, out, which)
    for _, name in ipairs({"sinner", "saint"}) do
        if not which or name == which then
            s[name].valve, s[name].valve_id = out.venus, out.valve_id
        end
    end
end

local function near(a, b) assert(math.abs(a - b) < 1e-10) end
local function safe(out, state, reason)
    assert(out.saturn == state and out.sol == "IDLE" and out.mars == "HOLD"
           and out.venus == "SEALED" and out.reason == reason)
end

local function run_cycle(c, s, out, left, right, trace)
    assert(out.sol == "SUCK" and out.venus == "INLET" and out.mars == "HOLD")
    local function show()
        if trace then print(out.sol .. " | Mars " .. out.mars .. " | Venus " .. out.venus) end
    end
    ack(s, out, "sinner")
    out = c:step("tick", s)
    assert(out.mars == "HOLD" and out.mercury == "WAITING")
    ack(s, out, "saint")
    out = c:step("tick", s)
    assert(out.mars == "EXPAND" and out.gap_target == config.gap_open)
    show()
    s.gap = config.gap_open
    out = c:step("tick", s)
    assert(out.sol == "TRAP" and out.venus == "SEALED" and out.mars == "HOLD")
    ack(s, out, "sinner")
    s.saint.valve = "SEALED" -- Correct position but stale request ID may not unlock Mars.
    out = c:step("tick", s)
    assert(out.mars == "HOLD" and out.mercury == "WAITING")
    ack(s, out, "saint")
    out = c:step("tick", s)
    assert(out.mars == "COMPRESS" and out.gap_target == config.gap_trap)
    show()
    s.gap = config.gap_trap
    s.ridge_pressure = {2.0, 2.5, 3.0, 2.8, 2.2, 1.8}
    out = c:step("tick", s)
    assert(out.sol == "RELEASE" and out.venus == "OUTLET" and out.mars == "HOLD")
    show()
    local outlet_id = out.valve_id
    ack(s, out)
    s.q_sinner, s.q_saint = left, right
    out = c:step("tick", s)
    assert(out.sol == "RELEASE" and out.luna == "SAMPLING")
    crest(s, 1.1)
    out = c:step("tick", s)
    assert(out.sol == "SENSATION" and out.valve_id == outlet_id and out.mercury == "ACKED")
    show()
    out = c:step("tick", s)
    assert(out.sol == "SENSATION")
    crest(s, 1.05)
    out = c:step("tick", s)
    assert(out.sol == "SUCK" and out.luna == "RECORDED" and out.valve_id ~= outlet_id)
    near(out.report.peak_pressure, 3.0)
    near(out.report.ridge_peaks[1], 2.0); near(out.report.ridge_peaks[3], 3.0); near(out.report.ridge_peaks[6], 1.8)
    near(out.report.residual_pressure, 1.05)
    near(out.report.sinner_discharge, -left * config.dt * 4)
    near(out.report.saint_discharge, -right * config.dt * 4)
    if trace then
        print(("Luna cycle %d | peak %.2f | residual %.2f | discharge Sinner %.2f / Saint %.2f")
            :format(out.cycle, out.report.peak_pressure, out.report.residual_pressure,
                    out.report.sinner_discharge, out.report.saint_discharge))
    end
    return out
end

do
    local c, s = fixture()
    local out = c:step("start", s)
    assert(out.jupiter == "PAIRED" and out.saturn == "ACTIVE")
    out = run_cycle(c, s, out, -1, -1, true)
    near(out.report.sinner_discharge, out.report.saint_discharge)
    assert(out.cycle == 1)
    out = run_cycle(c, s, out, -0.5, -1.5, true)
    assert(out.cycle == 2 and out.report.sinner_discharge < out.report.saint_discharge)
    out.report.peak_pressure = 99 -- Snapshots cannot overwrite Luna's report.
    near(c:snapshot().report.peak_pressure, 3)
end

do
    local c, s = fixture()
    local out = c:step("start", s)
    assert(c:step("start", s).valve_id == out.valve_id)
    ack(s, out, "sinner")
    for _ = 1, config.ack_ticks do out = c:step("tick", s) end
    safe(out, "FAULT", "ACK_TIMEOUT")
    assert(out.mercury == "EXPIRED")
    safe(c:step("start", s), "FAULT", "ACK_TIMEOUT")
    safe(c:step("reset", s), "FAULT", "ACK_TIMEOUT")
    ack(s, out)
    assert(c:step("reset", s).saturn == "READY")
    assert(c:step("start", s).saturn == "ACTIVE")
end

local function fail_with(change, reason)
    local c, s = fixture()
    local out = c:step("start", s)
    ack(s, out)
    assert(c:step("tick", s).mars == "EXPAND")
    change(s)
    safe(c:step("tick", s), "FAULT", reason)
end

fail_with(function(s) s.saint.online = false end, "PAIR_LOST")
fail_with(function(s) crest(s, 5) end, "PRESSURE_LIMIT")
fail_with(function(s) crest(s, 0.25) end, "PRESSURE_LIMIT")
fail_with(function(s) s.gap = 0.5 end, "GAP_LIMIT")
fail_with(function(s) s.q_saint = 0 / 0 end, "INVALID_FEEDBACK")
fail_with(function(s) s.ridge_pressure[4] = 0 / 0 end, "INVALID_FEEDBACK")
fail_with(function(s) s.ridge_pressure = {1, 1, 1} end, "INVALID_FEEDBACK")
fail_with(function(s) s.saint.valve = "OUTLET" end, "VALVE_ACK_LOST")

do
    local c, s = fixture()
    s.sinner.valve = "INLET"
    safe(c:step("start", s), "FAULT", "START_NOT_SEALED")
end

do
    local c, s = fixture()
    local out = c:step("start", s)
    ack(s, out)
    for _ = 1, config.phase_ticks do out = c:step("tick", s) end
    safe(out, "FAULT", "PHASE_TIMEOUT")
end

do
    local c, s = fixture()
    local out = c:step("start", s)
    ack(s, out)
    s.gap = config.gap_open
    out = c:step("tick", s)
    ack(s, out)
    assert(c:step("tick", s).mars == "COMPRESS")
    out = c:step("stop") -- Stop does not depend on sensor feedback.
    safe(out, "STOPPED", "STOP")
    safe(c:step("tick", s), "STOPPED", "STOP")
    ack(s, out)
    assert(c:step("reset", s).saturn == "READY")
end

-- Mars drives 8 pistons per Crown as a wave that steps one ridge per lap, in order 1..6.
do
    local cfg = {}
    for k, v in pairs(config) do cfg[k] = v end
    cfg.phase_ticks = 100
    local c = sigils.new(cfg)
    local _, s = fixture()
    local out = c:step("start", s)
    ack(s, out); out = c:step("tick", s)                  -- both acks, Mars EXPAND
    assert(out.mars == "EXPAND")
    for k = 1, 8 do assert(out.pistons.sinner[k] == 0) end
    s.gap = cfg.gap_open
    out = c:step("tick", s); ack(s, out); out = c:step("tick", s)
    assert(out.mars == "COMPRESS" and out.ridge == 1)
    local seen, lobe = {}, {}
    for _ = 1, 6 * cfg.ridge_ticks do
        assert(#out.pistons.sinner == 8 and #out.pistons.saint == 8)
        seen[#seen + 1] = out.ridge
        local best = 1
        for k = 2, 8 do if out.pistons.sinner[k] > out.pistons.sinner[best] + 1e-9 then best = k end end
        lobe[#lobe + 1] = best
        for k = 1, 8 do                                       -- Saint is half a lap behind
            near(out.pistons.saint[k], out.pistons.sinner[(k + 3) % 8 + 1])
        end
        out = c:step("tick", s)
    end
    local order = {}
    for i = 1, #seen, cfg.ridge_ticks do order[#order + 1] = seen[i] end
    assert(table.concat(order, ",") == "1,2,3,4,5,6")
    assert(lobe[1] == 1 and lobe[1 + cfg.ridge_ticks] == 1)  -- lobe returns to piston 1 each lap
    assert(lobe[2] ~= lobe[1])                                -- and travels between laps
    c:step("stop")
    assert(c:snapshot().mars == "HOLD")
end

-- Luna -> Mars: a pressure drop at ridge 4 speeds the wave up while it is on ridge 4.
local function compress_run(feedback, drop)
    local cfg = {}
    for k, v in pairs(config) do cfg[k] = v end
    cfg.phase_ticks, cfg.ridge_ticks, cfg.feedback = 100, 4, feedback
    local c = sigils.new(cfg)
    local _, s = fixture()
    s.ridge_pressure = {2, 2, 2, 2 - (drop or 0), 2, 2}
    local out = c:step("start", s)
    ack(s, out); out = c:step("tick", s)
    s.gap = cfg.gap_open
    out = c:step("tick", s); ack(s, out); out = c:step("tick", s)
    assert(out.mars == "COMPRESS" or out.saturn == "FAULT")
    local ticks = {0, 0, 0, 0, 0, 0}
    for n = 1, 6 * cfg.ridge_ticks * 4 do                       -- one full pass over ridges 1..6
        if out.saturn ~= "ACTIVE" or (n > 1 and out.ridge == 1 and ticks[6] > 0) then break end
        ticks[out.ridge] = ticks[out.ridge] + 1
        out = c:step("tick", s)
    end
    return out, ticks
end

do
    local calls = 0
    local function law(p, dt) -- stand-in for the C++ loop: gain rises with the deficit below 2
        calls = calls + 1
        local g = {}
        for i = 1, 6 do g[i] = 1 + math.max(0, 2 - p[i]) * 2.5 end
        return g
    end
    local out, base = compress_run(nil, 0.4)
    assert(base[4] == base[1] and out.ridge_gain[4] == 1)             -- no feedback, no speed-up
    out, base = compress_run(law, 0)
    assert(base[4] == base[1])                                         -- no drop, no speed-up
    out, base = compress_run(law, 0.4)
    near(out.ridge_gain[4], 2); near(out.ridge_gain[1], 1)
    assert(base[4] < base[1] and base[1] == base[2])                   -- ridge 4 passes faster, others unchanged
    assert(calls > 0)
    out = compress_run(function() return {1, 1, 1, 9, 1, 1} end, 0)   -- gain above gain_max is rejected
    safe(out, "FAULT", "INVALID_FEEDBACK")
    out = compress_run(function() return nil end, 0)
    safe(out, "FAULT", "INVALID_FEEDBACK")
end

assert(sigils.grids.saturn == 3 and sigils.grids.jupiter == 4 and sigils.grids.mars == 5
       and sigils.grids.sol == 6 and sigils.grids.venus == 7 and sigils.grids.mercury == 8
       and sigils.grids.luna == 9)
print("PASS: cycle, 8-piston ridge wave, 6-crest readout, Luna-to-Mars ridge feedback, pair synchronization, limits, timeouts, stop and reset")
