# Datasheet scripts

These scripts build `Power-5v-12v-24v_Datasheet.odt` from the PCB:

    ./build.sh

All output goes to `build/`, including a PDF copy. The script doesn't
replace the datasheet in the project folder, so edits made there in
LibreOffice are safe. To publish a new build:

    cp build/Power-5v-12v-24v_Datasheet.{odt,pdf} ..

Both files are in git. The PDF adds about 24 MB to the repository each
time it changes, so commit it only for a release.

The PCB itself is only read. The zones are filled in a copy. `build/`
can be deleted at any time.

| File | Purpose |
|------|---------|
| `build.sh` | Runs every step |
| `make_odt.py` | Document text, tables and styles |
| `drawings.sh` | Schematic sheets and board layers (appendices) |
| `figs.py` | Close-ups, connector map, pinout drawing, block diagram |
| `thermal_model.py` | Board temperature model |
| `thermal_plot.py` | Temperature maps |
| `temps.py` | Component temperature table |
| `loads.py` | Load cases and the loss in each part |

Needs KiCad 10, LibreOffice, ImageMagick, poppler-utils, and Python with
numpy, scipy, matplotlib and Pillow.

## What to update by hand

- **Text and tables:** `make_odt.py` holds its own copy of the pinouts,
  ratings and settings. It doesn't read the schematic or `../README.md`.
- **Schematic sheets:** the sheet titles in Appendix A are typed in.
  Update `SHEETS` in `make_odt.py` if sheets are added or reordered.
- **Temperature text:** the conclusions in section 11 and the ambient
  limits in section 3.1 are typed in.
- **Loads:** set the rail currents in `loads.py`. The maps, tables and
  load descriptions follow.
- **Board size or position:** `figs.py` has the board edges in render
  pixels and the crop areas in mm. `thermal_model.py` has the board
  edges in mm.
