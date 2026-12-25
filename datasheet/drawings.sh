#!/bin/bash
# Draw the schematic sheets and board layers for the appendices.
# Usage: drawings.sh <build dir>   (run by build.sh)
set -euo pipefail
NAME=Power-5v-12v-24v
B=$1
T=$B/drawings
rm -rf "$T"
mkdir -p "$T" "$B/img"
rm -f "$B"/img/sch_*.png "$B"/img/pcb_*.png

echo "Drawing the schematic sheets"
kicad-cli sch export pdf --no-background-color \
    -o "$T/sch.pdf" ../$NAME.kicad_sch >/dev/null
pdftoppm -r 300 -png "$T/sch.pdf" "$T/sch"
for f in "$T"/sch-*.png; do
    n=$(basename "$f" .png)
    n=$((10#${n#sch-}))
    magick "$f" -trim +repage -bordercolor white -border 12 \
        -colors 64 "PNG8:$B/img/sch_$n.png"
done

echo "Drawing the board layers"
layer() {  # image, layers, options...
    local out=$1 layers=$2
    shift 2
    kicad-cli pcb export pdf --mode-single --scale 1 "$@" \
        -l "$layers" -o "$T/$out.pdf" "$B/board.kicad_pcb" >/dev/null
    pdftoppm -r 600 -png -singlefile "$T/$out.pdf" "$T/$out"
    magick "$T/$out.png" -trim +repage -bordercolor white -border 8 \
        -colors 64 "PNG8:$B/img/pcb_$out.png"
}
layer assembly F.Mask,F.Silkscreen,Edge.Cuts --black-and-white
layer f_cu F.Cu,Edge.Cuts
layer in1_cu In1.Cu,Edge.Cuts
layer in2_cu In2.Cu,Edge.Cuts
layer b_cu B.Cu,Edge.Cuts
