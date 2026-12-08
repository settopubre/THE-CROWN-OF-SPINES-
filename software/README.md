# Crown of Spines 3D engine

The desktop engine runs on Linux with X11 and OpenGL 3.3 (including XWayland with GLX). On Debian or Ubuntu, install the build dependencies:

```sh
sudo apt install build-essential libx11-dev libgl-dev libglx-dev liblua5.3-dev libbullet-dev
```

From the repository root:

```sh
make -C software engine
./software/3dai_engine "models/shapr3d_export_2026-11-02_13h46m.stl"
```

## Add your model

Put your new export in `models/` as `crown-of-spines.stl` or `crown-of-spines.obj` and run `./software/3dai_engine` from the repository root. If both named files exist, STL wins. You can also pass the path to any supported file, including a path with spaces.

The asset opens centered and fitted to the window. **Left-drag** orbits, **wheel up/down** zooms in/out, **F** fits the model again, and **Esc** closes the viewer. Asset mode does not start the demo's AI, physics, or bridge services.

- **STL:** Binary or ASCII. The viewer displays it Z-up, as for the included Shapr3D export.
- **OBJ:** Geometry only, displayed Y-up. Export triangulated OBJ if it contains concave faces. Materials and textures are not loaded by the viewer.

Centering and scaling are for display only; the source file is not changed.

## Two-Crown sigil controller

Run the headless prototype from the repository root with `make -C software sigil-test` (Lua 5.3 interpreter). It exercises the controller against simulated feedback, without a mesh, display, physics solver, or hardware connection.

The seven names and grid sizes identify the machines; the roles below are the proposed prototype mapping. Numbered cells and drawn sigil paths are not used to calculate physics or trigger transitions.

| Sigil | Responsibility |
| --- | --- |
| Saturn (3×3) | Supervisor: ready, active, stopped, or latched fault. Stop and fault override all motion. |
| Jupiter (4×4) | Pair interlock: Sinner and Saint must both be online. |
| Sol (6×6) | Parent cycle: Suck → Trap → Release → Sensation → Suck. |
| Mars (5×5) | Pair motion: hold, expand, or compress. Both ends share one gap target. While compressing it also drives the 8 pistons of each Crown as a lobe that circles the ring once per ridge and steps ridge 1 to 6. The Saint runs half a lap behind the Sinner. |
| Venus (7×7) | Requests inlet, sealed, or outlet mode for both ends. |
| Mercury (8×8) | Waits for both valve acknowledgments for the current request ID; detects stale, missing, or lost feedback. |
| Luna (9×9) | Reads the 6 ridge crests on the outside of the stator (never the core). Records the peak and residual pressure, the peak at each ridge, and discharge from each end at the end of the cycle. |

Sol starts each phase with Mars holding. Trap cannot compress until both Crowns report their valves sealed for the current request. Release holds the gap and opens the outlets; pressure reaching the release threshold advances to Sensation, which keeps the outlets open for a configured number of ticks. A stop or fault requests hold/sealed in the simulation. Recovery requires valid feedback, both fresh seal acknowledgments, a manual reset, and then a separate start.

### Engine adapter contract

`scripts/crown_sigils.lua` exports `new(config)`, which returns a controller with `:step(event, sample)` and `:snapshot()`. Initialize the virtual valves sealed with request ID `0`. Call `start`, then `tick` once per fixed simulation step. Use `stop` to interrupt and `reset` only for deliberate recovery.

- **Sample:** `gap`, `ridge_pressure` (6 values, one per ridge crest; the controller uses their maximum as the pressure), `q_sinner`, and `q_saint` (positive flow is inward), plus `sinner` and `saint` records with `online`, measured `valve`, and applied `valve_id`. The adapter must echo the request ID only after that end has actually applied the requested valve mode.
- **Commands:** Apply `pistons.sinner` and `pistons.saint` (8 stroke fractions 0 to 1 each; `ridge` is the ridge the wave is on) and `mars`/`gap_target` as mirrored kinematic movement (or hold); apply `venus` with its `valve_id` to both ends. Feed the resulting measurements back on the next step. Do not advance the physics on `start`, `stop`, or `reset` alone.
- **Configuration:** `dt` (seconds); four ordered gap values `gap_min < gap_trap < gap_open < gap_max`; `pressure_min < release_pressure < pressure_max` on the same absolute scale; and integer `ack_ticks`, `phase_ticks`, `sense_ticks`, `ridge_ticks` (ticks per lap of the piston wave). For an SI adapter, use metres, pascals, and cubic metres per second, giving discharge in cubic metres. The tests use normalized fixture values, not operating limits.

The mesh, valve behavior, and pressure solver belong in the adapter. The controller does not render a scene, determine physical safety limits, or claim that a real chamber is depressurized when it requests hold/sealed.

## Crown pair model and ridge pressure loss

`tools/nom_to_obj.py INPUT.nom models/crown-pair.obj models/crown-pair.geometry.json` reads a Nomad Sculpt project (needs numpy, scipy, lz4) and writes one OBJ with the stator axis along X, plus a geometry summary. The engine opens `models/crown-pair.obj` automatically. The OBJ and `.nom` are git-ignored; regenerate the OBJ from the project. From `2-Crowns-1-lattice.nom` the converter found one corrugated stator with 6 ridges and, at each end, 8 piston stations of 3 tubes each (48 tubes). Scene units are arbitrary.

`src/crown_flow.c` is a lumped model: the 8 pistons give Q = (sum of piston speeds) x piston area; water passes the 6 ridges in series through the annulus between the stator and a confining radius; each ridge loses (K_contraction + K_expansion) x (rho/2) v_crest^2 plus Darcy-Weisbach wall friction over one wave. `make -C software flow-test` checks it, and Lua can call `engine_crown_flow(q, p_in)` for the 6 crest pressures. The confining radius, scale, and loss coefficients are assumptions, not measurements; validate with CFD or a bench test.

## Other build targets

With no model argument and no named drop-in file, the engine starts the original demo. Use `./3dai_engine --demo` from `software/` to open it explicitly.

`make -C software graph` builds the graph CLI. `make -C software all` additionally builds the separate Bubble Tea terminal UI and requires Go 1.20 or later. R and Ollama are not required to view assets.
