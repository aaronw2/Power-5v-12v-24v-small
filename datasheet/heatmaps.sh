#!/bin/bash
# Heat maps only: the thermal part of build.sh, for this board.
# Writes build/img/heat_<load>_<cooling>.png and build/temps.json, and
# copies the maps to ../documents/images/ for the Markdown datasheet.
# The blower is modelled as an air stream: see section 11 of the datasheet.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
NAME=Power-5v-12v-24v
B=build
export PYTHONPATH=/usr/lib/kicad/lib/python3/dist-packages
export PYTHONDONTWRITEBYTECODE=1
mkdir -p $B/img ../documents/images

echo "Copying the board and filling its zones"
cp ../$NAME.kicad_pcb $B/board.kicad_pcb
cp ../$NAME.kicad_pro $B/board.kicad_pro
python3 - $B/board.kicad_pcb <<'EOF'
import sys
import pcbnew

board = pcbnew.LoadBoard(sys.argv[1])
pcbnew.ZONE_FILLER(board).Fill(board.Zones())
board.Save(sys.argv[1])
EOF

echo "Running the thermal model"
python3 loads.py $B
rm -f $B/*.npz $B/img/heat_*.png
describe() {  # case
    python3 -c "
import json, sys
c = json.load(open('$B/cases.json'))[sys.argv[1]]
print('%s; 20 V input, %s W loss' % (c['loads'], c['loss']))" "$1"
}
heatmap() {  # case, cooling, h, h_plate, title, description, [CFM, fan W]
    local case=$1 cool=$2 h=$3 plate=$4 title=$5 text=$6 cfm=${7:-} fan=${8:-}
    local lc=$case  # the loads: the Wakefield blower draws less at 5 V
    [[ $case == expected && $cool == plate_wf* ]] && lc=expected_wakefield
    python3 thermal_model.py $B/board.kicad_pcb \
        $B/${case}_$cool.npz "$h" $B/loads_$lc.json $plate $cfm $fan
    python3 thermal_plot.py $B/${case}_$cool.npz $B/board.kicad_pcb \
        $B/img/heat_${case}_$cool.png \
        "Estimated board temperature: $case load, $title" \
        "$text" "$(describe "$lc")"
}
PAD="via 2 mm (0.08 in) gap pad"
for c in expected maximum; do
    heatmap $c open 10 "" "open air" "open air, both faces"
    heatmap $c encl 5 "" "closed enclosure" \
        "closed shallow enclosure (h = 5 W/m²K per face)"
    heatmap $c plate_open 10 10 "aluminum plate" \
        "bottom on a 2 mm (0.08 in) Al plate $PAD, open air"
    heatmap $c plate_encl 5 10 "case, blower off" \
        "in the case on its 2 mm (0.08 in) Al plate $PAD, plate in air"
    # The blowers (see "The case blower" in thermal_model.py). Airflow in
    # the case: the Wakefield-Vette DB0300305H1A-BT0 is assumed to give
    # 0.42 CFM (0.70 in free air). The same case resistance on the Delta
    # KDB0305HA3-00C1J's P-Q curve (spec rev 02, page 4) gives 0.65 CFM.
    # Half airflow is half speed: 1/8 of the blower's power.
    W="in the case on its Al plate"
    heatmap $c plate_wf 5 10 "case, Wakefield blower" \
        "$W, Wakefield-Vette DB0300305H1A-BT0 blower at full speed: 0.42 CFM (assumed), h = 40 W/m²K under the stream" 0.42 0.5
    heatmap $c plate_wf_half 5 10 "case, Wakefield blower, half airflow" \
        "$W, Wakefield-Vette blower at half airflow: 0.21 CFM, h = 28 W/m²K under the stream" 0.21 0.06
    heatmap $c plate_delta 5 10 "case, Delta blower" \
        "$W, Delta KDB0305HA3-00C1J blower at full speed: 0.65 CFM (estimated), h = 50 W/m²K under the stream" 0.65 1.75
    heatmap $c plate_delta_half 5 10 "case, Delta blower, half airflow" \
        "$W, Delta blower at half airflow: 0.33 CFM, h = 35 W/m²K under the stream" 0.33 0.22
done
python3 temps.py $B
cp $B/img/heat_*.png ../documents/images/
echo "Done: $PWD/$B/img/heat_*.png, also in documents/images/"
