#!/usr/bin/env python3
"""Estimate the loss in each part for each load case.

Usage: loads.py <build dir>
Writes loads_<case>.json (watts per part) and cases.json (descriptions).

Sense resistors, the input switch and the connector are I2R. Converter
losses have a part that grows with the load and a fixed part (FIXED) from
switching, gate drive and the inductor cores. The fixed part is set so the
efficiency at the expected load fits the makers' curves: 5 V about 89 % at
0.35 A (TPS552892-Q1 figure 6-2, 20 V in, auto PFM: MODE is tied to GND, so
the fixed part of U601 and L601 shrinks at light load, see PFM below),
12 V about 95 % at 1 to 2 A (TPS55289-Q1 figure 5-6, 12 V out, 20 V in,
read to +-1.5 %; the MOSFETs are inside U301) and 36 V 94 % (LM51261A-Q1
figures 8-11 and 8-12, adjusted to 20 V in, 36 V out and 260 kHz).
How the 12 V loss splits between U301 and L301 is an estimate.
"""
import json
import sys

VIN = 20.0  # USB PD contract
I_CONTRACT = 5.0  # highest USB PD current

# Case: 5 V, 12 V and 36 V output current in A, ESP32 loss in W.
CASES = {
    # 5 V: 4 eye LEDs at 60 mA, case blower 0.35 A (Delta KDB0305HA3-00C1J
    # at full speed, typical), status LED 0.01 A.
    # 7 fans at 180 mA, 4 motors at 100 mA.
    "expected": (0.60, 1.26, 0.4, 0.5),
    # Every rail at its current limit.
    "maximum": (3.85, 2.0, 1.55, 0.6),
    # The expected load with the earlier blower, the Wakefield-Vette
    # DB0300305H1A-BT0 (0.10 A): only for its heat maps.
    "expected_wakefield": (0.35, 1.26, 0.4, 0.5),
}

# Loss in W whenever the rail is on, on top of the terms in losses()
FIXED = {
    "U601": 0.11, "L601": 0.04,
    "U301": 0.30, "L301": 0.20,
    "Q405": 0.14, "Q401": 0.06, "L401": 0.10,
}
# Rail: output voltage, parts of its converter
RAILS = {
    "+5V": (5, "U601 L601 R609"),
    "+12V": (12, "U301 L301 R313"),
    "+36V": (36, "U401 Q401 Q405 L401 R402"),
}


def losses(i5, i12, i36, esp):
    """Return ({part: W}, input W, input A)."""
    p = {}
    # 5 V buck-boost in auto PFM: below about 1 A it skips cycles, and the
    # fixed loss falls to 10 % at no load (figure 6-2 against figure 6-1)
    pfm = min(1.0, 0.1 + 0.9 * i5)
    p["U601"] = 0.2 * pfm + 0.15 * i5 + 0.0333 * i5**2
    p["L601"] = 0.0256 * i5**2
    p["R609"] = 0.013 * i5**2
    # 12 V buck-boost, TPS55289-Q1 with its own MOSFETs (Q301 and Q302
    # are now the small I2C switches). Switching and conduction in U301,
    # winding in L301; their fixed parts are in FIXED. 0.87 W at 1.26 A
    # and 1.26 W at 2 A with R313, which is 95 %.
    p["U301"] = 0.15 * i12 + 0.06 * i12**2
    p["L301"] = 0.03 * i12**2
    p["R313"] = 0.024 * i12**2
    # 36 V boost; Q405 is the low-side MOSFET, Q401 the sync FET
    k = i36 / 1.2
    iin36 = 36 * i36 / 0.94 / VIN
    p["Q405"] = 0.9 * k**1.46
    p["Q401"] = 0.6 * k**1.58
    p["L401"] = 0.12 + 0.037 * iin36**2
    p["R402"] = 0.010 * iin36**2
    p["U401"] = 0.13 + 0.14 * i36
    for ref, w in FIXED.items():
        p[ref] += w * (pfm if ref in ("U601", "L601") else 1)
    # Low-side drivers
    p["U501"] = 0.04 * i12**2
    p["U502"] = 0.07 * i36**2
    # 3.3 V supply, ESP32 and status LED
    p["U203"] = 0.14 * esp
    p["L201"] = 0.04 * esp
    p["U201"] = esp
    p["D201"] = 0.05
    # Input: the charger can't supply more than the contract
    pin = 5 * i5 + 12 * i12 + 36 * i36 + sum(p.values())
    iin = min(pin / VIN, I_CONTRACT)
    p["U101"] = 0.030 * iin**2
    p["J101"] = 0.018 * iin**2
    return {r: round(w, 3) for r, w in p.items()}, pin, iin


if __name__ == "__main__":
    build = sys.argv[1]
    info = {}
    for case, rails in CASES.items():
        p, pin, iin = losses(*rails)
        with open(f"{build}/loads_{case}.json", "w") as f:
            json.dump(p, f, indent=1)
        info[case] = {
            "loads": "5 V %.4g A, 12 V %.3g A, 36 V %.3g A, ESP32 %.1f W"
            % rails,
            "loss": round(sum(p.values()), 1),
            "pin": round(pin),
            "iin": round(iin, 1),
            "rails": {},
        }
        for (rail, (volts, parts)), amps in zip(RAILS.items(), rails):
            out = volts * amps
            loss = sum(p[r] for r in parts.split())
            info[case]["rails"][rail] = {
                "amps": amps, "out": round(out, 2), "loss": round(loss, 2),
                "eff": round(100 * out / (out + loss)),
            }
        print(case, info[case])
    with open(f"{build}/cases.json", "w") as f:
        json.dump(info, f, indent=1)
