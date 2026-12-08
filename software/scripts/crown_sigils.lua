-- Deterministic controller for the two-Crown practice simulation, not hardware.
local M = {}
local Controller = {}
Controller.__index = Controller

M.grids = {saturn = 3, jupiter = 4, mars = 5, sol = 6, venus = 7, mercury = 8, luna = 9}
local phase_valve = {SUCK = "INLET", TRAP = "SEALED", RELEASE = "OUTLET", SENSATION = "OUTLET"}
local valid_valve = {INLET = true, SEALED = true, OUTLET = true}

local function finite(n)
    return type(n) == "number" and n == n and math.abs(n) < math.huge
end

function M.new(config)
    local c = {}
    for _, key in ipairs({"dt", "gap_min", "gap_trap", "gap_open", "gap_max", "pressure_min",
                          "pressure_max", "release_pressure", "ack_ticks", "phase_ticks", "sense_ticks"}) do
        assert(finite(config[key]), "Invalid sigil config: " .. key)
        c[key] = config[key]
    end
    assert(c.dt > 0 and c.gap_min > 0 and c.gap_min < c.gap_trap and c.gap_trap < c.gap_open
           and c.gap_open < c.gap_max, "Invalid gap or tick bounds")
    assert(c.pressure_min >= 0 and c.pressure_min < c.release_pressure and
           c.release_pressure < c.pressure_max, "Invalid pressure bounds")
    for _, key in ipairs({"ack_ticks", "phase_ticks", "sense_ticks"}) do
        assert(c[key] >= 1 and c[key] % 1 == 0, "Invalid tick count: " .. key)
    end
    return setmetatable({c = c, saturn = "READY", jupiter = "WAITING", sol = "IDLE",
                         mars = "HOLD", venus = "SEALED", mercury = "IDLE", luna = "IDLE",
                         cycle = 0, valve_id = 0}, Controller)
end

local function paired(s)
    return type(s) == "table" and type(s.sinner) == "table" and type(s.saint) == "table"
        and s.sinner.online == true and s.saint.online == true
end

local function sample_issue(c, s)
    if not paired(s) then return "PAIR_LOST" end
    if not (finite(s.gap) and finite(s.pressure) and finite(s.q_sinner) and finite(s.q_saint)
            and valid_valve[s.sinner.valve] and valid_valve[s.saint.valve]) then
        return "INVALID_FEEDBACK"
    end
    if s.gap < c.gap_min or s.gap > c.gap_max then return "GAP_LIMIT" end
    if s.pressure < c.pressure_min or s.pressure > c.pressure_max then return "PRESSURE_LIMIT" end
end

local function valves_are(s, mode)
    return s.sinner.valve == mode and s.saint.valve == mode
end

local function both_ack(s, mode, id)
    return valves_are(s, mode) and s.sinner.valve_id == id and s.saint.valve_id == id
end

-- Mercury acknowledges a Venus command only for the current request, at both ends.
function Controller:request_valves(mode, force)
    if force or mode ~= self.venus then
        self.venus, self.valve_id = mode, self.valve_id + 1
        self.mercury, self.ack_age = "WAITING", 0
    end
end

function Controller:enter(phase, force)
    self.sol, self.mars, self.age = phase, "HOLD", 0
    self:request_valves(phase_valve[phase], force)
end

function Controller:halt(state, reason)
    self.saturn, self.reason = state, reason
    self.sol, self.mars, self.luna = "IDLE", "HOLD", "IDLE"
    self:request_valves("SEALED", true)
    self.mercury = reason == "ACK_TIMEOUT" and "EXPIRED" or "IDLE"
end

function Controller:snapshot()
    local report
    if self.report then
        report = {}
        for key, value in pairs(self.report) do report[key] = value end
    end
    local target = self.mars == "EXPAND" and self.c.gap_open or
                   self.mars == "COMPRESS" and self.c.gap_trap or nil
    return {saturn = self.saturn, jupiter = self.jupiter, sol = self.sol, mars = self.mars, gap_target = target,
            venus = self.venus, mercury = self.mercury, luna = self.luna, valve_id = self.valve_id,
            cycle = self.cycle, reason = self.reason, report = report}
end

-- Input per fixed step: common gap/pressure, signed end flows (positive inward),
-- and a measured valve state plus its applied request ID for each Crown.
function Controller:step(event, s)
    assert(event == "tick" or event == "start" or event == "stop" or event == "reset", "Unknown event")
    self.jupiter = paired(s) and "PAIRED" or "WAITING"

    if event == "stop" then
        if self.saturn == "READY" or self.saturn == "ACTIVE" then self:halt("STOPPED", "STOP") end
        return self:snapshot()
    end
    if event == "reset" then
        if (self.saturn == "FAULT" or self.saturn == "STOPPED") and not sample_issue(self.c, s)
           and both_ack(s, "SEALED", self.valve_id) then
            self.saturn, self.reason, self.mercury = "READY", nil, "ACKED"
        end
        return self:snapshot()
    end
    if event == "start" then
        if self.saturn ~= "READY" then return self:snapshot() end
        local issue = sample_issue(self.c, s)
        if not issue and not both_ack(s, "SEALED", self.valve_id) then issue = "START_NOT_SEALED" end
        if issue then self:halt("FAULT", issue)
        else
            self.saturn = "ACTIVE"
            self.peak, self.out_sinner, self.out_saint = s.pressure, 0, 0
            self:enter("SUCK", true)
        end
        return self:snapshot()
    end
    if self.saturn ~= "ACTIVE" then return self:snapshot() end

    local c = self.c
    local issue = sample_issue(c, s)
    if issue then self:halt("FAULT", issue); return self:snapshot() end
    self.peak = math.max(self.peak, s.pressure)
    local ack = both_ack(s, self.venus, self.valve_id)
    if not ack then
        if self.mercury == "ACKED" then self:halt("FAULT", "VALVE_ACK_LOST")
        else
            self.ack_age = self.ack_age + 1
            if self.ack_age >= c.ack_ticks then self:halt("FAULT", "ACK_TIMEOUT") end
        end
        return self:snapshot()
    end
    self.mercury = "ACKED"
    self.age = self.age + 1

    if self.sol == "SUCK" then
        if s.gap >= c.gap_open then self:enter("TRAP")
        else self.mars = "EXPAND" end
    elseif self.sol == "TRAP" then
        if s.gap <= c.gap_trap then self:enter("RELEASE")
        else self.mars = "COMPRESS" end
    else
        self.out_sinner = self.out_sinner + math.max(0, -s.q_sinner) * c.dt
        self.out_saint = self.out_saint + math.max(0, -s.q_saint) * c.dt
        self.luna = "SAMPLING"
        if self.sol == "RELEASE" and s.pressure <= c.release_pressure then
            self:enter("SENSATION") -- Keep the same open outlets and valve request ID.
        elseif self.sol == "SENSATION" and self.age >= c.sense_ticks then
            self.cycle = self.cycle + 1
            self.report = {cycle = self.cycle, peak_pressure = self.peak, residual_pressure = s.pressure,
                           sinner_discharge = self.out_sinner, saint_discharge = self.out_saint}
            self.luna = "RECORDED"
            self.peak, self.out_sinner, self.out_saint = s.pressure, 0, 0
            self:enter("SUCK")
        end
    end

    if self.sol ~= "SENSATION" and self.age >= c.phase_ticks then
        self:halt("FAULT", "PHASE_TIMEOUT")
    end
    return self:snapshot()
end

return M
