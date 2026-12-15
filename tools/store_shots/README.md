# Store images

The five 1920×1080 store images and the 64×64 device icon in `release/images/`
are made from screens rendered by the app's own renderer and screen code (no
mock-ups).

From the project folder, with MSYS2 gcc and Python with Pillow. `esp_gsp.h`
only provides types; take it from the managed `espressif__esp-gsp` component
of any built project:

```sh
mkdir -p build/store_shots
A=components/app_molecules
gcc -O2 -Wall -I$A/include -I$A -Icomponents/app_moldata/include -I<esp-gsp>/include \
    tools/store_shots/shots.c $A/mol_ui.c $A/mol_render.c $A/mg_gfx.c $A/mg_fonts_data.c \
    components/app_moldata/mol_data.c -lm -o build/store_shots/shots.exe
build/store_shots/shots.exe build/store_shots
python tools/store_shots/make_assets.py build/store_shots release/images
```

`shots.c` writes 480×480 PPM screens (catalogue in every grouping, every view of
a few molecules, turned poses, a tapped atom, the facts pages).
`make_assets.py` masks them with the R60 screen corners, places them on device
faces and adds the headlines (Inter). The icon is a small ring molecule in the
app's element colours.
