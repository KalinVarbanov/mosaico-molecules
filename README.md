# Molecules for ESP-Mosaico

57 everyday molecules on the 480×480 ESP-Mosaico screen: hormones, food,
medicines, mind-altering substances, household chemicals and the gases of the
air. Pick one from the catalogue, turn it with a finger or by tilting the
board, and read what it does, how it is built and how it was discovered.

![Molecules](release/images/cover.jpg)

| | |
| --- | --- |
| ![Catalogue](release/images/02_catalog.png) | ![Five views](release/images/03_views.png) |
| ![Drag or tilt](release/images/04_turn.png) | ![Facts](release/images/05_facts.png) |

> For learning and curiosity. The texts are short summaries, not medical advice.

## Features

| Screen | What it shows |
| --- | --- |
| Catalogue | Tiles with a 3D thumbnail, name and formula; group by category, origin, size or elements; swipe between groups |
| Molecule | Shaded 3D model: ball & stick, space filling, sticks, skeleton (no H) or 2D skeletal formula; tap an atom for its element and bonds; element legend |
| Facts · About | What it does, categories, where it is found, three facts |
| Facts · Structure | 2D formula, molar mass, atoms, bonds, rings, stereocentres, rotatable bonds, shape, functional groups, fat or water (XLogP), systematic name |
| Facts · History | Year of discovery and a short story |

Structures and properties come from PubChem (public domain).

## Hardware

ESP-Mosaico (ESP32-S31) with Vibe Mode 0.2 or later. Uses the BMI270 IMU for
tilt, the vibration motor for ticks and the AI button for back. No modules or
network.

## Usage

| Input | Action |
| --- | --- |
| Tap the pill at the top | Next grouping (Category, Origin, Size, Elements) |
| Tap a chip / swipe the grid sideways | Select a group / previous or next group |
| Tap a tile | Open the molecule |
| Drag on the molecule | Rotate it (it keeps spinning; auto-spin after 2.5 s) |
| Tilt the board | Rotate it (±30° of tilt turns it ±60°; the pose on opening is level) |
| Tap an atom | Element bubble, other elements dimmed |
| Double tap | Reset orientation and tilt level |
| ‹ › at the sides | Previous / next molecule in the list |
| View button (top right) | View style and the "Tilt to rotate" switch |
| Tap FACTS or swipe up from the bottom | Facts page; swipe sideways between tabs |
| Back button, AI button, swipe down at the top of Facts | Back |

Settings (grouping, view style, tilt on/off) are kept in NVS.

## Install a release

From the project folder (`esp-mosaico-vibe/projects/molecules`):

```sh
python ../../mosaico.py iris system-update --bundle release/molecules-1.0.0.irisfw
```

Use System Update for the first install.

## Build from source

From the workspace root (`esp-mosaico-vibe`):

```sh
python mosaico.py project sim --project projects/molecules --interactive
python mosaico.py iris system-update --project projects/molecules
```

Simulator seeding (environment variables of the host backend):
`MOL_SIM_GROUPING=0..3`, `MOL_SIM_GROUP=<n>`, `MOL_SIM_VIEW=0..4`,
`MOL_SIM_OPEN=<key>`, `MOL_SIM_TAB=0..2`, `MOL_SIM_TILT=x,y`, `MOL_SIM_BENCH=1`.
Set `MOL_BENCHMARK` to 1 in `main/main.c` to log frames per second and render
times on the device.

Regenerate data, fonts and scene (Python; Pillow for fonts and scene):

```sh
python components/app_moldata/tools/pubchem/build_molecules.py   # downloads PubChem, writes data/molecules.json
python components/app_moldata/tools/gen_moldata.py
python components/app_molecules/tools/gen_fonts.py
python components/app_molecules/tools/gen_scene.py
```

The host render test (`components/app_molecules/test/render_test.c`) paints
every screen to PPM files, times every molecule in every view and checks every
text against the glyph sets of its fonts.

## Components

- `components/app_molecules`: portable UI controller (one full-screen GSP
  canvas), rasteriser, molecule renderer, fonts, PC backend, render test.
- `components/app_moldata`: generated molecule catalogue (structures + texts).
- `components/app_device`: AI button, motor, BMI270 tilt, NVS settings.
- `components/app_display`: BSP-to-GSP display and touch.
- `main`: startup and composition only.
- `tools/store_shots`: store images rendered by the app's own code.
- `tools/ideas`: IDEA Center package notes (`mosaico-ideas.json`).

Dependency direction: `main -> app_molecules -> app_moldata`,
`main -> app_device -> app_molecules (hook types) / BSP`, `main -> app_display`.

## License

Apache-2.0. Inter font: SIL Open Font License 1.1
(`components/app_molecules/tools/fonts/OFL.txt`). Molecule structures and
properties: PubChem, public domain. Facts and history texts written for this app.
