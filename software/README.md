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

## Other build targets

With no model argument and no named drop-in file, the engine starts the original demo. Use `./3dai_engine --demo` from `software/` to open it explicitly.

`make -C software graph` builds the graph CLI. `make -C software all` additionally builds the separate Bubble Tea terminal UI and requires Go 1.20 or later. R and Ollama are not required to view assets.
