#!/usr/bin/env python3
"""Build the Power-5v-12v-24v-small board datasheet as flat ODF (.fodt).

Usage: make_odt.py out.fodt <build dir>   (run by build.sh)
"""
import re
import base64, json, os, sys
from xml.sax.saxutils import escape
from PIL import Image
import numpy as np

D = sys.argv[2].rstrip('/') + '/'
OUT = sys.argv[1]
TEMPS = json.load(open(D + 'temps.json'))
# Load cases; expected_wakefield is only for the Wakefield blower's maps
ALL_CASES = json.load(open(D + 'cases.json'))
CASES = {k: ALL_CASES[k] for k in ('expected', 'maximum')}

body = []
auto_styles = []
_n = [0]


def nid(p):
    _n[0] += 1
    return f'{p}{_n[0]}'


def x(s):
    return escape(str(s))


LINK = re.compile(r'\[([^]]+)\]\((https?://[^)]+)\)')


def rich(s):
    """**bold** and [text](url) markup -> ODF."""
    m = LINK.search(str(s))
    if m:
        return (rich(s[:m.start()]) + f'<text:a xlink:type="simple" '
                f'xlink:href="{x(m[2])}">{x(m[1])}</text:a>'
                + rich(s[m.end():]))
    out, bold = [], False
    for i, part in enumerate(str(s).split('**')):
        if part:
            out.append(f'<text:span text:style-name="B">{x(part)}</text:span>'
                       if bold else x(part))
        bold = not bold
    return ''.join(out)


def H(level, t, style=None):
    style = style or f'Heading_20_{level}'
    body.append(f'<text:h text:style-name="{style}" '
                f'text:outline-level="{level}">{x(t)}</text:h>')


def P(t, style='Text_20_body'):
    body.append(f'<text:p text:style-name="{style}">{rich(t)}</text:p>')


def UL(items):
    li = ''.join(f'<text:list-item><text:p text:style-name="List_20_P">'
                 f'{rich(i)}</text:p></text:list-item>' for i in items)
    body.append(f'<text:list text:style-name="BulletList">{li}</text:list>')


def NOTE(t):
    P(t, 'Note')


PB_MARK = '\x00PB'


def PB():
    """New page. Marks the next element, which gets a break-before: an
    empty paragraph with a break after would leave a blank page whenever
    the page before it is full (see breaks())."""
    body.append(PB_MARK)


def breaks(items):
    """Turn PB marks into break-before on the following element."""
    out = []
    for i, e in enumerate(items):
        if e != PB_MARK:
            out.append(e)
            continue
        nxt = items[i + 1] if i + 1 < len(items) else ''
        if nxt.startswith('<text:h text:style-name="Heading_20_1"'):
            items[i + 1] = nxt.replace('Heading_20_1', 'H1Break', 1)
        elif nxt.startswith('<text:h text:style-name="Heading_20_2"'):
            items[i + 1] = nxt.replace('Heading_20_2', 'H2Break', 1)
        elif not re.match(r'<text:h text:style-name="(H2Break|H1Land|H1Port)',
                          nxt):
            out.append('<text:p text:style-name="BreakBefore"/>')
    return out


def TABLE(head, rows, widths, caption=None):
    tn = nid('Tbl')
    total = sum(widths)
    auto_styles.append(
        f'<style:style style:name="{tn}" style:family="table">'
        f'<style:table-properties style:width="{total:.2f}cm" '
        f'table:align="left" fo:margin-top="0.1cm" fo:margin-bottom="0.25cm"/>'
        f'</style:style>')
    cols = ''
    for i, w in enumerate(widths):
        cn = f'{tn}.C{i}'
        auto_styles.append(
            f'<style:style style:name="{cn}" style:family="table-column">'
            f'<style:table-column-properties style:column-width="{w:.2f}cm"/>'
            f'</style:style>')
        cols += f'<table:table-column table:style-name="{cn}"/>'

    def row(cells, hdr):
        cs = 'CellH' if hdr else 'CellB'
        ps = 'TH' if hdr else 'TD'
        r = ''
        for c in cells:
            lines = str(c).split('\n')
            ps_ = ''.join(f'<text:p text:style-name="{ps}">{rich(l)}</text:p>'
                          for l in lines)
            r += (f'<table:table-cell table:style-name="{cs}" '
                  f'office:value-type="string">{ps_}</table:table-cell>')
        return f'<table:table-row>{r}</table:table-row>'
    t = (f'<table:table table:name="{tn}" table:style-name="{tn}">{cols}'
         f'<table:table-header-rows>{row(head, True)}</table:table-header-rows>'
         + ''.join(row(r, False) for r in rows) + '</table:table>')
    if caption:
        body.append(
            f'<text:p text:style-name="Caption">{rich(caption)}</text:p>')
    body.append(t)


def IMG(fname, width_cm, caption=None):
    path = D + 'img/' + fname
    w, h = Image.open(path).size
    hcm = width_cm * h / w
    mime = 'image/png' if fname.endswith('.png') else 'image/jpeg'
    data = base64.b64encode(open(path, 'rb').read()).decode()
    fn = nid('Fig')
    cap = (f'<text:p text:style-name="Caption">{rich(caption)}</text:p>'
           if caption else '')
    body.append(
        f'<text:p text:style-name="Figure"><draw:frame draw:style-name="fr1" '
        f'draw:name="{fn}" text:anchor-type="as-char" '
        f'svg:width="{width_cm:.2f}cm" '
        f'svg:height="{hcm:.2f}cm" draw:z-index="0"><draw:image '
        f'draw:mime-type="{mime}"><office:binary-data>{data}'
        f'</office:binary-data></draw:image></draw:frame></text:p>{cap}')


def IMG2(f1, f2, w, cap1, cap2, maxh=9.0):
    """Two images side by side in a borderless table."""
    tn = nid('Pair')
    auto_styles.append(
        f'<style:style style:name="{tn}" style:family="table">'
        f'<style:table-properties style:width="17cm" table:align="center"/>'
        f'</style:style>')
    cells = ''
    for f, c in ((f1, cap1), (f2, cap2)):
        path = D + 'img/' + f
        iw, ih = Image.open(path).size
        ww = min(w, maxh * iw / ih)
        mime = 'image/png' if f.endswith('.png') else 'image/jpeg'
        data = base64.b64encode(open(path, 'rb').read()).decode()
        cells += (
            f'<table:table-cell table:style-name="CellN" '
            f'office:value-type="string">'
            f'<text:p text:style-name="Figure">'
            f'<draw:frame draw:style-name="fr1" draw:name="{nid("Fig")}" '
            f'text:anchor-type="as-char" svg:width="{ww:.2f}cm" '
            f'svg:height="{ww*ih/iw:.2f}cm">'
            f'<draw:image draw:mime-type="{mime}">'
            f'<office:binary-data>{data}</office:binary-data></draw:image>'
            f'</draw:frame></text:p><text:p text:style-name="Caption">{rich(c)}'
            f'</text:p></table:table-cell>')
    body.append(f'<table:table table:name="{tn}" table:style-name="{tn}">'
                f'<table:table-column table:number-columns-repeated="2"/>'
                f'<table:table-row>{cells}</table:table-row></table:table>')


# ---------------------------------------------------------------- content
REV, DATE = '1.1.0', '2026-12-21'
body.append('<text:p text:style-name="Title">Power-5v-12v-24v (small)'
            '</text:p>')
body.append('<text:p text:style-name="Subtitle">USB-C Power Delivery power, '
            'fan and motor controller board</text:p>')
body.append('<text:p text:style-name="Rev">Board datasheet · PCB revision '
            f'{REV} · Document date {DATE}</text:p>')
IMG('iso_w.jpg', 12.5)
NOTE('**Status: design data.** No board of this revision has been built or '
     'measured. Efficiency, heat and temperature figures are estimates and '
     'are marked as such.')


def inches(text):
    """Convert every "(x, y)" position in mm to inches."""
    return re.sub(r'\((\d+\.\d), (\d+\.\d)\)', lambda m: '(%.2f, %.2f)' % (
        float(m[1]) / 25.4, float(m[2]) / 25.4), text)


def add_inches(text):
    """Give each position in mm and inches."""
    return re.sub(r'\(\d+\.\d, \d+\.\d\)', lambda m: f'{m[0]} mm = '
                  f'{inches(m[0])} in', text.replace(' mm', '', 1))


def fahrenheit(c):
    return round(c * 9 / 5 + 32)


def cf(c):
    """Temperature in °C and °F."""
    return f'{round(c)} °C ({fahrenheit(c)} °F)'


# ------------------------------------------------ temperatures (temps.json)
# Columns of temps.json, as in temps.py
COOLS = ['open', 'encl', 'plate_open', 'plate_encl', 'plate_wf',
         'plate_wf_half', 'plate_delta', 'plate_delta_half']
FANS = ['plate_wf', 'plate_wf_half', 'plate_delta', 'plate_delta_half']
COLS = [(c, k) for c in ('expected', 'maximum') for k in COOLS]
AMBIENT = 25
# The blower runs (thermal_model.py): air the blower takes from the
# board (W), air rise at the exhaust (K), h under the stream (W/m2K).
AIR = {(c, k): np.load(D + f'{c}_{k}.npz')['air']
       for c in ('expected', 'maximum') for k in FANS}
FLOW = {k: float(np.load(D + f'expected_{k}.npz')['flow']) for k in FANS}
FANW = {k: float(np.load(D + f'expected_{k}.npz')['fan_w']) for k in FANS}


def col(case, cool):
    k = COLS.index((case, cool))
    return [(r, r['temps'][k][0], r['temps'][k][1]) for r in TEMPS]


def hottest(case, cool):
    """Hottest board temperature under any listed part, and that part."""
    r, tb, _ = max(col(case, cool), key=lambda e: e[1])
    return tb, r['ref']


def board_range(case, cool):
    """Coolest and hottest board temperature under the listed parts."""
    t = [tb for _, tb, _ in col(case, cool)]
    return min(t), max(t)


def margin(case, cool):
    """Smallest margin to a limit (K) and the part that sets it."""
    r, _, tj = min(col(case, cool), key=lambda e: e[0]['limit'] - e[2])
    return r['limit'] - tj, r


def over(case, cool):
    return [r['ref'] for r, _, tj in col(case, cool) if tj > r['limit']]


def max_ambient(case, cool):
    """Highest ambient with every part inside its limit: temperatures rise
    one-for-one with ambient in this model."""
    m, r = margin(case, cool)
    return AMBIENT + m, r


def span(case, cool):
    lo, hi = board_range(case, cool)
    return (f'{lo}–{hi} °C ({fahrenheit(lo)}–{fahrenheit(hi)} °F)')


COOL_NAME = {'open': 'open air', 'encl': 'closed enclosure',
             'plate_open': 'on the aluminum plate, open air',
             'plate_encl': 'in the case, blower off',
             'plate_wf': 'in the case, Wakefield blower',
             'plate_wf_half': 'in the case, Wakefield blower at half airflow',
             'plate_delta': 'in the case, Delta blower',
             'plate_delta_half': 'in the case, Delta blower at half airflow'}


def amb_cell(case, cool):
    a, r = max_ambient(case, cool)
    a = int(a)  # round down
    if a < AMBIENT:
        return '—', '—', f'**not allowed** even at 25 °C (77 °F): {r["ref"]}'
    return f'{a}', f'{fahrenheit(a)}', f'set by {r["ref"]} ({r["name"]})'


H(1, '1 Features')
UL([
    '**Input:** USB-C Power Delivery, 5–20 V, up to 5 A (100 W); contract '
    'chosen with an 8-way DIP switch (CYPD3177 sink controller)',
    '**Input protection:** NX20P5090 5 A VBUS switch with soft start, '
    'reverse blocking and a 23 V over-voltage lockout; TDS2211P surge clamp',
    '**Rails:** +3.3 V (TPS54202), +5 V buck-boost with a **3.85 A** limit '
    '(TPS552892-Q1), +12 V buck-boost with a **2 A** limit, set over I²C '
    '(TPS55289-Q1), +36 V boost, set over I²C (LM51261A-Q1)',
    '**Outputs:** four switched 12 V fan outputs and four switched 36 V motor '
    'outputs (two DRV81646), with current limit, over-temperature and '
    'open-load reporting; +5 V, +12 V and +36 V power outputs',
    '**MCU:** ESP32-S3-WROOM-1-N16R8 with 16 MB flash, 8 MB PSRAM, Wi-Fi and '
    'BLE, programmed over USB-C',
    '**I/O:** addressable LED output, four 5 V logic outputs, four '
    'analog/button/touch inputs, I²C and serial connectors',
    '**Blower:** 5 V connector with PWM speed control and tach',
    '**Monitoring:** current on +12V and +5V (INA3221), a board temperature '
    'sensor beside the 12 V supply (TMP102), status of every rail',
    '**ESD:** protection on the external connectors, except the J201 serial '
    'signals (§9)',
    '**Board:** 76.2 × 88.0 mm (3.00 × 3.46 in), 4 layers, laid out to pass '
    'heat to an aluminum plate under the board',
])

H(1, '2 Description')
P('The board takes its power from a USB-C PD charger. DIP switch SW101 sets '
  'the lowest voltage and the current it asks for. When the charger offers '
  'a match, the VBUS switch closes and feeds three converters. The ESP32-S3 '
  'has its own 3.3 V supply from the USB-C input, so it runs and can be '
  'programmed from any USB port, even without a PD contract.')
P('The 5 V and 12 V converters are buck-boost types, so they regulate from '
  'any contract between 5 V and 20 V; the 12 V rail needs 9 V or more. The '
  '5 V rail turns on by itself. The 12 V rail starts with its output off, '
  'at 5 V, until the firmware sets 12 V and the current limit over I²C. '
  'The 36 V boost starts at 24.1 V until the firmware sets 36 V.')
P('Positions in this document are (x, y) from the **top-left corner** of '
  'the board, component side up, USB-C connector on the left: x to the '
  'right, y down.')
IMG('block.png', 16.5, '**Figure 1.** Block diagram.')

PB()
H(1, '3 Specifications')
H(2, '3.1 Recommended operating conditions')
amb = {k: amb_cell(*k) for k in COLS}
TABLE(['Parameter', 'Min', 'Typ', 'Max', 'Unit', 'Notes'], [
    ['USB-C input voltage (VUSB)', '5', '15–20', '20', 'V',
     'USB PD fixed contracts; 9 V or more for the 12 V rail'],
    ['VBUS over-voltage lockout', '', '23', '', 'V', 'NX20P5090, internal'],
    ['USB-C input current', '', '3', '5', 'A',
     '5 A needs a 100 W charger and a 5 A cable'],
    ['Ambient, expected load, in the case, blower off', '0\n32', '25\n77',
     '\n'.join(amb[('expected', 'plate_encl')][:2]), '°C\n°F',
     'estimate (§11); ' + amb[('expected', 'plate_encl')][2]],
    ['Ambient, expected load, open air', '0\n32', '25\n77',
     '\n'.join(amb[('expected', 'open')][:2]), '°C\n°F',
     'estimate (§11); ' + amb[('expected', 'open')][2]],
    ['Ambient, maximum load, on the plate in open air', '0\n32', '25\n77',
     '\n'.join(amb[('maximum', 'plate_open')][:2]), '°C\n°F',
     'estimate (§11); ' + amb[('maximum', 'plate_open')][2]],
    ['Ambient, maximum load, in the case, blower off', '', '', '\n'.join(
        amb[('maximum', 'plate_encl')][:2]), '°C\n°F',
     'estimate (§11); ' + amb[('maximum', 'plate_encl')][2]],
    ['Ambient, expected load, in the case, Delta blower on', '0\n32',
     '25\n77', '\n'.join(amb[('expected', 'plate_delta')][:2]), '°C\n°F',
     'estimate (§11); ' + amb[('expected', 'plate_delta')][2]],
    ['Ambient, maximum load, in the case, Delta blower on', '', '',
     '\n'.join(amb[('maximum', 'plate_delta')][:2]), '°C\n°F',
     'estimate (§11); ' + amb[('maximum', 'plate_delta')][2]],
    ['Ambient, maximum load, in the case, Delta blower at half airflow', '',
     '', '\n'.join(amb[('maximum', 'plate_delta_half')][:2]), '°C\n°F',
     'estimate (§11); ' + amb[('maximum', 'plate_delta_half')][2]],
    ['ESP32-S3 module and USB-C connector', '', '', '85\n185', '°C\n°F',
     'operating limit'],
    ['Over-temperature alert (U209 on GPIO9)', '', '80\n176', '', '°C\n°F',
     'off again at 75 °C (167 °F)'],
    ['GPIO and J205 input voltage', '0', '', '3.3', 'V',
     'not 5 V tolerant'],
    ['J204 I/O voltage', '0', '', '5.0', 'V', 'NTS0104 B side'],
    ['36 V rail setting', '6', '36', '45', 'V',
     'VM TVS working voltage 48 V'],
], [5.4, 1.1, 1.3, 1.2, 1.1, 6.9])
NOTE('The ambient limits are model estimates (§11) and have not been '
     'measured; the blower\'s airflow in the case is assumed. They assume '
     'the rails at the stated load all the time.')

H(2, '3.2 Power rails')
TABLE(['Rail', 'Converter (ref)', 'Input', 'Output', 'Limit',
       'Recommended load'], [
    ['VBUS', 'NX20P5090 (U101)', 'VUSB', '= VUSB', '5 A',
     'the PD contract current'],
    ['+3V3', 'TPS54202 (U203)', 'VUSB', '3.30 V', '2 A',
     '0.5 A, of which 0.2 A external'],
    ['+5V', 'TPS552892-Q1 (U601)', 'VBUS', '5.00 V',
     '**3.85 A** typ (3.66–4.04 A)', '3 A in total'],
    ['+12V', 'TPS55289-Q1 (U301)', 'VBUS', '12.0 V, by I²C',
     '**2.0 A** typ (about 1.9–2.2 A)', '1.5 A in total'],
    ['+36V', 'LM51261A-Q1 (U401)', 'VBUS',
     '36 V, by I²C\n(24.1 V without firmware)', '**3.0 A** at the input',
     'see the next table'],
], [1.3, 3.4, 1.4, 3.2, 3.6, 4.1])
TABLE(['VBUS', 'Boost input at 3 A', 'Most current at 36 V (about 94 %)'], [
    ['9 V', '27 W', '0.7 A'], ['12 V', '36 W', '0.95 A'],
    ['15 V', '45 W', '1.2 A'], ['20 V', '60 W', '**1.55 A**']],
    [2.5, 4.0, 6.0])
UL([
    '**+5V:** auto PFM at light load; R609 (13 mΩ) sets a constant-current '
    'limit of 3.85 A typ. On a hard short the converter enters hiccup mode.',
    '**+12V:** R313 (24 mΩ) and the firmware set 48 mV / 24 mΩ = 2.0 A typ, '
    'in 20.8 mA steps; the chip\'s own default is 2.08 A. Part tolerance '
    'puts the limit at about 1.9–2.2 A, so plan for **1.5 A** continuous. '
    'Above the limit the voltage drops.',
    '**+36V is not 0 V when off.** The boost then passes VBUS through, so '
    'J401 and VM2 sit at about VBUS − 0.5 V.',
    '**Don\'t set +36V above 45 V.** The VM protection diodes have a 48 V '
    'working voltage.',
])

H(2, '3.3 Enable and status')
TABLE(['Rail', 'Enable', 'Status'], [
    ['VBUS', 'CYPD3177, automatic', '~USBC_PWR to GPIO8, low = on'],
    ['+3V3', 'always on', '—'],
    ['+5V', 'EN_5V, GPIO15, on by default', 'PG_5V to GPIO18'],
    ['+12V', 'EN_12V, GPIO7, then I²C; off by default',
     'PG_12 to GPIO21: a fault signal, not power good'],
    ['+36V', 'EN_36V, GPIO14, off by default', 'PG_36 to GPIO17'],
], [1.6, 7.0, 8.4])

H(2, '3.4 Typical power from USB-C')
TABLE(['Operating state', 'Input power', 'At 5 V', 'At 12 V', 'At 20 V'], [
    ['CPU only, Wi-Fi on', '0.7 W (1.6 W peak)', '140 mA', '60 mA', '35 mA'],
    ['CPU + 7 fans (15.1 W)', '16.7 W', '—', '1.4 A', '0.84 A'],
    ['CPU + fans + 4 motors (14.4 W)', '32.0 W', '—', '2.7 A', '1.6 A'],
    ['**Expected load:** the above, 4 eye LEDs and the blower',
     f"{CASES['expected']['pin']} W", '—', '2.9 A',
     f"{CASES['expected']['iin']} A"],
    ['Everything at its limits', 'about 100 W', '—', '—', '5 A'],
], [5.6, 3.4, 2.4, 2.4, 2.4], '**Table.** Estimated input power. Example '
    'loads: fans 0.18 A each at 12 V, motors 0.1 A each at 36 V (typical). '
    'The efficiency of each converter is in §11.')
NOTE('The CYPD3177 doesn\'t limit the current the board draws. Firmware must '
     'keep the total load inside the contract, or the charger turns VBUS off '
     '(the ESP32 keeps running from VUSB).')

PB()
H(1, '4 Board views')
IMG2('crop_top.jpg', 'bottom_w.jpg', 8.2, '**Figure 2.** Top side.',
     '**Figure 3.** Bottom side (mirrored view).', maxh=11.0)
NOTE('3D renders from the KiCad design. All components are on the top '
     'side; the bottom carries only the solder jumpers JP101, JP102, JP501 '
     'and JP502.')

PB()
H(1, '5 Major components')
TABLE(['Ref', 'Part', 'Function'], [
    ['U201', 'Espressif ESP32-S3-WROOM-1-N16R8', 'Controller, Wi-Fi, BLE'],
    ['U102', 'Infineon CYPD3177-24LQXQT', 'USB PD sink controller'],
    ['U101', 'NXP NX20P5090UKAZ', '5 A VBUS switch'],
    ['U203, L201', 'TI TPS54202DDCR, SRP7028CC-100M', '3.3 V supply'],
    ['U601, L601, R609', 'TI TPS552892QWRYQRQ1, MWSA0603S-4R7MT, '
     'PRL1632-R013-F-T1 (13 mΩ)', '5 V supply'],
    ['U301, L301, R313', 'TI TPS55289QWRYQRQ1, MWSA0603S-4R7MT, '
     'PRL1632-R024-F-T1 (24 mΩ)', '12 V supply'],
    ['U401, L401, R402', 'TI LM51261AQRHBRQ1, SRP1265A-220M, '
     'CSR1206FK10L0 (10 mΩ)', '36 V supply'],
    ['Q401, Q405', 'onsemi NTMFS5C670NLT1G', '36 V supply MOSFETs'],
    ['U501, U502', 'TI DRV81646PWPR', 'Fan and motor switches'],
    ['U302', 'TI INA3221AIRGVR', '+12V and +5V current monitor'],
    ['U209', 'TI TMP102AIDRLR', 'Temperature sensor'],
    ['U204', 'NXP NTS0104BQ', '3.3 V to 5 V level shifter'],
    ['Q601', 'BSS138', 'Blower PWM'],
    ['F201', 'Littelfuse 1206L075THYR', '0.75 A resettable fuse for J202 '
     'and J203'],
    ['C301, C302', 'Panasonic EEHZC1V470P', '47 µF 35 V'],
    ['C501, C502', 'Panasonic EEEFT1H470AP', '47 µF 50 V'],
    ['C610', 'Panasonic 16SVPF82M', '82 µF 16 V'],
], [3.2, 8.4, 5.4])

IMG2('crop_usb.jpg', 'crop_3v3.jpg', 8.2,
     '**Figure 4.** USB-C input: J101, DIP switch SW101, CYPD3177 (U102), '
     'NX20P5090 (U101), USB ESD (U202), status LEDs.',
     '**Figure 5.** 3.3 V supply: TPS54202 (U203) and L201, with BOOT '
     '(SW202) and RESET (SW201) above.')
IMG('crop_esp32.jpg', 13.0, '**Figure 6.** ESP32-S3 module (U201), level '
    'shifter U204 and the signal connectors J201 and J202–J205.')
IMG2('crop_12v.jpg', 'crop_5v.jpg', 8.2,
     '**Figure 7.** 12 V buck-boost: TPS55289-Q1 (U301), inductor L301, '
     'sense R313, current monitor INA3221 (U302) and TMP102 (U209).',
     '**Figure 8.** 5 V buck-boost: TPS552892-Q1 (U601), inductor L601, '
     'sense R609 and C610.')
IMG2('crop_36v.jpg', 'crop_drv.jpg', 8.2,
     '**Figure 9.** 36 V boost: LM51261A-Q1 (U401), MOSFETs Q401/Q405, '
     'inductor L401, input sense R402, output capacitors C412–C421.',
     '**Figure 10.** DRV81646 drivers U501 (fans, VM1) and U502 (motors, '
     'VM2), and the blower connector J602.')

PB()
H(1, '6 Connectors')
IMG('locator.png', 12.0, '**Figure 11.** Connector locations, top view. '
    'Squares mark pin 1. JP501/JP502 are on the back side.')
TABLE(['Family', 'Connectors', 'Mating parts', 'Rating'], [
    ['USB-C', 'J101', 'USB-C plug', '5 A (VBUS pins)'],
    ['Molex PicoBlade 1.25 mm (0.049 in)', 'J201, J202, J204, J205 '
     '(6-pin); J203 (3-pin)',
     'housing 51021-0600 / -0300, crimps 50079/50058', '1 A per pin'],
    ['JST SUR 0.8 mm (0.031 in), side entry (SM04B-SURS-TF)', 'J602 (4-pin)',
     'housing 04SUR-32S (IDC, 32 AWG)', '0.5 A, 30 V'],
    ['JST PH 2.0 mm (0.079 in), side entry', 'J301, J401, J501–J508, J601',
     'housing PHR-2, crimps SPH-002T-P0.5S', '2 A per pin, 100 V'],
], [3.8, 4.6, 5.2, 3.4])
UL(['**Pin 1:** the top pin on J202–J205, the left pin on J201 and '
    'J501–J508, and the **lower** pin on J301, J401, J601 and J602.'])

PB()
H(2, 'Pinout drawing')
IMG('pinout.png', 14.5, '**Figure 12.** Every pin of J201–J602, seen from '
    'the component side with the USB-C connector on the left. Pin 1 is '
    'square. Not to scale.')
CONN = [
    ('J101 — USB-C (power and programming)',
     'GCT USB4085-GF-A, left edge at (6.2, 20.4) mm.',
     ['Pin', 'Net', 'Function'],
     [['A1, A12, B1, B12', 'GND', 'Ground'],
      ['A4, A9, B4, B9', 'VUSB', 'VBUS power input, 5–20 V'],
      ['A5, B5', 'CC1, CC2', 'USB PD negotiation and plug direction, to the '
       'CYPD3177'],
      ['A6, B6', 'USB_PP', 'USB D+ to ESP32 GPIO20 (through U202)'],
      ['A7, B7', 'USB_PN', 'USB D− to ESP32 GPIO19 (through U202)'],
      ['A8, B8', 'SBU1/2', 'Not connected'],
      ['Shell', 'SHIELD', 'To GND through 1 MΩ and 100 nF in parallel']],
     [3.6, 2.6, 10.8],
     ['USB-CDC serial and JTAG for programming. If no port appears, hold '
      'BOOT (SW202), tap RESET (SW201), then release BOOT.']),
    ('J201 — Serial port (3.3 V logic only, normally unused)',
     'PicoBlade 6-pin at (54.2, 28.5) mm.',
     ['Pin', 'Net', 'Dir', 'Function'],
     [['1', 'DTR', 'in', 'Automatic reset and boot, with RTS (Q201)'],
      ['2', 'RTS', 'in', 'Automatic reset and boot, with DTR'],
      ['3', 'TXD0', 'in', 'Adapter TX to ESP32 U0RXD (GPIO44)'],
      ['4', 'RXD0', 'out', 'ESP32 U0TXD (GPIO43) to adapter RX'],
      ['5', 'GND', '—', 'Ground'],
      ['6', '+5V', 'out', 'Board 5 V; don\'t feed 5 V in here']],
     [1.4, 2.0, 1.4, 12.2],
     ['No ESD protection on the signals: add some if the cable leaves the '
      'case. J201 and Q201 are not fitted (6.12).']),
    ('J202 — I²C sensor port',
     'PicoBlade 6-pin at (72.4, 26.2) mm, right edge.',
     ['Pin', 'Net', 'Function'],
     [['1', 'FUSED_5V', '5 V through F201, shared with J203'],
      ['2', '+3V3', '3.3 V supply, 200 mA at most'],
      ['3', '~INT2', 'Active-low interrupt to GPIO38, 10 kΩ pull-up'],
      ['4', 'SCL', 'I²C clock (GPIO2), 33 Ω series, 2.2 kΩ pull-up to 3.3 V'],
      ['5', 'SDA', 'I²C data (GPIO1), 33 Ω series, 2.2 kΩ pull-up to 3.3 V'],
      ['6', 'GND', 'Ground']],
     [1.4, 2.2, 13.4],
     ['3.3 V bus, 100 or 400 kHz. Avoid the board\'s addresses (§8.1), '
      'and 0x10/0x44 with the light sensor board.']),
    ('J203 — Eye LEDs',
     'PicoBlade 3-pin at (72.4, 19.5) mm.',
     ['Pin', 'Net', 'Function'],
     [['1', 'STS_DO', '5 V data out, from DOUT of the status LED D201 '
       'through 100 Ω (R210)'],
      ['2', 'FUSED_5V', 'LED power through F201, shared with J202'],
      ['3', 'GND', 'Ground, for LED power and data']],
     [1.4, 2.2, 13.4],
     ['F201 holds 0.75 A at 20 °C (68 °F) and 0.49 A at 70 °C (158 °F). '
      'Remove power to reset it.',
      'Allow 60 mA per LED at full white, and keep to 5 LEDs when the '
      'board is hot. The status LED D201 is pixel 0, so the eye LEDs start '
      'at pixel 1.',
      '**Don\'t coat F201 with silicone conformal coating:** Littelfuse '
      'warns it can harm the fuse. Mask it.']),
    ('J204 — 5 V logic outputs',
     'PicoBlade 6-pin at (60.8, 14.6) mm.',
     ['Pin', 'Net', 'GPIO', 'Function'],
     [['1', '+5V', '—', '5 V supply out for LEDs or servos, 1 A at most'],
      ['2', 'IO41_H', '41', '5 V logic I/O 1: LED data or servo signal'],
      ['3', 'IO42_H', '42', '5 V logic I/O 2: LED data or servo signal'],
      ['4', 'IO39_H', '39', '5 V logic I/O 3: LED data or servo signal'],
      ['5', 'IO40_H', '40', '5 V logic I/O 4: LED data or servo signal'],
      ['6', 'GND', '—', 'Ground, for supply and signals']],
     [1.4, 2.2, 1.4, 12.0],
     ['NTS0104 auto-direction level shifter: fine for LED-strip data and '
      'servo PWM, too weak for loads over about 1 mA. Use a buffer for '
      'relays or long cables.']),
    ('J205 — Analog and button inputs (3.3 V maximum)',
     'PicoBlade 6-pin at (72.4, 9.1) mm.',
     ['Pin', 'Net', 'GPIO', 'ADC', 'Function'],
     [['1', '+3V3', '—', '—', '3.3 V supply out for pots or sensors'],
      ['2', 'IO3', '3', 'ADC1_CH2', 'Input 1: analog, touch, or button to '
       'GND'],
      ['3', 'IO4', '4', 'ADC1_CH3', 'Input 2: analog, touch, or button to '
       'GND'],
      ['4', 'IO5', '5', 'ADC1_CH4', 'Input 3: analog, touch, or button to '
       'GND'],
      ['5', 'IO6', '6', 'ADC1_CH5', 'Input 4: analog, touch, or button to '
       'GND'],
      ['6', 'GND', '—', '—', 'Ground: common side of all buttons']],
     [1.4, 2.0, 1.4, 2.6, 9.6],
     ['**Buttons:** connect each normally-open button from its input (pin 2, '
      '3, 4 or 5) **to GND (pin 6)**, and turn on the ESP32\'s internal '
      'pull-up (INPUT_PULLUP). A pressed button reads LOW.',
      '**Don\'t wire buttons to pin 1 (+3V3):** with the pull-up on, they do '
      'nothing. For cables over about 30 cm (12 in), add a 10 kΩ pull-up '
      'from the input to pin 1. Debounce for about 30 ms.',
      'All inputs are on ADC1 (usable with Wi-Fi). Never connect them to '
      '+5V.']),
    ('J601 / J301 / J401 — Power outputs',
     'JST PH 2-pin on the right edge: J601 at (69.9, 39.0), J301 at '
     '(69.9, 46.0), J401 at (69.9, 78.5) mm.',
     ['Connector', 'Pin', 'Net', 'Function'],
     [['J601', '1', '+5V', '5 V output. 2 A connector; rail limit 3.85 A, '
       'shared with J201–J204 and J602'],
      ['J601', '2', 'GND', 'Ground'],
      ['J301', '1', '+12V', '12 V output, live once EN_12V is high and the '
       'firmware has switched the TPS55289 output on. 2.0 A rail limit, '
       'shared with J501–J504'],
      ['J301', '2', 'GND', 'Ground'],
      ['J401', '1', '+36V', '36 V output, shared with J505–J508. About '
       'VBUS − 0.5 V while EN_36V is low'],
      ['J401', '2', 'GND', 'Ground']],
     [2.2, 1.2, 1.8, 11.8],
     ['These outputs are not switched by the DRV81646: they are live '
      'whenever their rail is on.']),
    ('J602 — 5 V blower',
     'JST SUR 4-pin (SM04B-SURS-TF), side entry, at the left edge: pins in '
     'a column at x 2.25 mm, pin 1 the lowest at (2.25, 77.9) mm, the '
     'mouth facing right. For the Delta KDB0305HA3-00C1J blower in the '
     'case: its 04SUR-32S plug fits as delivered, with the same pin order.',
     ['Pin', 'Net', 'Delta wire', 'Function'],
     [['1', '+5V', 'Red', 'Fan power, on whenever the 5 V rail is on'],
      ['2', 'GND', 'Black', 'Ground'],
      ['3', 'TACH_IN', 'Blue (FG)', 'Tach, 2 pulses per turn (about 417 Hz '
       'at 12,500 RPM), to GPIO47; 10 kΩ pull-up to 3.3 V'],
      ['4', 'FAN_PWM_OUT', 'Yellow (PWM)', 'Speed control. Q601 pulls it '
       'low, R616 pulls it up to 3.3 V']],
     [1.4, 3.4, 2.4, 9.8],
     ['**PWM:** GPIO45 drives Q601, so the signal is **inverted**: GPIO '
      'high slows the fan. Use 25 kHz (the Delta accepts 20–50 kHz). It '
      'needs 30 % duty or more to start.',
      '**Default:** the fan runs at full speed until the firmware takes '
      'over, and whenever the PWM wire is open. Library: '
      'firmware/libraries/FanControl.',
      '**Current:** the Delta draws 0.35 A typical, 0.50 A max, from the '
      'shared 5 V rail. J602 is rated 0.5 A: don\'t fit a larger fan.',
      '**Other fans:** 5 V 4-wire PWM, pin 3 tach, pin 4 PWM. The '
      'Wakefield DB0300305H1A-BT0 needs a 04SUR-32S plug (yellow tach to '
      'pin 3, blue PWM to pin 4). '
      '**Never connect a 5 V fan to J501–J504:** those are 12 V.']),
    ('J501–J508 — Fan and motor outputs',
     'JST PH 2-pin along the bottom edge (y = 81.7 mm = 3.22 in). Left to '
     'right: J504, J503, J502, J501 (fans), J508, J507, J506, J505 (motors).',
     ['Connector', 'Pin', 'Net', 'Function'],
     [row for a, vm, volts, load, drv in (
         (501, 'VM1', '+12 V', 'fan', 'U501'),
         (505, 'VM2', '+36 V', 'motor', 'U502')) for i in range(4)
      for row in (
          [f'J{a + i}', '1', vm, f'**{volts}** to {load} + (not switched)'],
          [f'J{a + i}', '2', f'OUT{i + 1}', f'**Switched ground** from '
           f'{load} − ({drv} OUT{i + 1})'])],
     [2.2, 1.2, 1.8, 11.8],
     ['Low-side switching: the + wire stays at VM and the driver switches '
      'the − wire. Current limit 2 A typ per channel (1.4–2.6 A); keep '
      'continuous current ≤ 1 A per channel.',
      '**Fans:** keep the 12 V total, J301 included, at **1.5 A or less**. '
      'Seven fans at 180 mA use 1.26 A, which leaves 0.24 A: one more of '
      'the same fans. Seven fans need outputs to be shared, for example '
      '2 + 2 + 2 + 1. Start the outputs one at a time, the single fan '
      'last.',
      'The 36 V motors typically draw 0.1 A each: on/off in one direction, '
      'for brushed motors and solenoids. Starting current is often 3–5 '
      'times higher, so start them one at a time.',
      'JP501 (back) selects VM1: pads 1–2 = +12 V (default), 2–3 = +36 V. '
      'JP502 selects VM2: pads 1–2 = +36 V (default), 2–3 = +12 V. Never '
      'bridge all three pads.']),
]
for title, where, head, rows, widths, notes in CONN:
    if title[:4] in ('J201', 'J205', 'J501'):  # keep the tables whole
        H(2, title, 'H2Break')
    else:
        H(2, title)
    P(add_inches(where) if re.search(r'\(\d+\.\d, ', where) else where)
    TABLE(head, rows, widths)
    if notes:
        UL(notes)

H(2, 'Where to buy the mating connectors')
DK = 'https://www.digikey.com/en/products/detail/'
AMZ = 'https://www.amazon.com/dp/'
KIT_PB = 'PicoBlade kit, pre-crimped wires'
CRIMP_PB = (f'[50079-8000]({DK}molex/0500798000/467822) or '
            f'[50058-8000]({DK}molex/0500588000/634442)')
TABLE(['Board connector', 'Kit', 'Housing', 'Crimp'], [
    ['J201, J202, J204, J205 (6-pin)', KIT_PB,
     f'[51021-0600]({DK}molex/0510210600/242846)', CRIMP_PB],
    ['J203 (3-pin)', KIT_PB,
     f'[51021-0300]({DK}molex/0510210300/242843)', CRIMP_PB],
    ['J602 (4-pin)', 'none: on the blower',
     f'[04SUR-32S]({DK}jst-sales-america-inc/04SUR-32S/3961423)',
     'none: IDC, 32 AWG'],
    ['J301, J401, J501–J508, J601', 'JST PH 2-pin kit',
     f'[PHR-2]({DK}jst-sales-america-inc/PHR-2/608607)',
     f'[SPH-002T-P0.5S]({DK}jst-sales-america-inc/SPH-002T-P0-5S/527359)'],
], [4.8, 4.8, 2.8, 4.6])
UL([
    f'**PicoBlade kit:** [{AMZ}B07S18D3RN]({AMZ}B07S18D3RN)',
    f'**JST PH 2-pin kit:** [{AMZ}B09DP9FZTX]({AMZ}B09DP9FZTX)',
    '**Don\'t go by the wire colors of a kit.** Check each wire against the '
    'pin tables before you connect power.',
    'The kits (Amazon) are compatible parts, not original Molex or JST. '
    'The housings and crimps are the original parts at DigiKey.',
    'One PicoBlade kit covers both sizes. Check that the listing includes '
    '6-pin housings. The JST PH kit needs a crimping tool.',
    'J602: the Delta blower comes with its 04SUR-32S plug (IDC: for a '
    'bare-wire fan, buy a ready-made SUR cable).',
    'Wire: 50079-8000 takes 26–28 AWG, 50058-8000 takes 28–32 AWG and '
    'SPH-002T-P0.5S takes 24–30 AWG. The 2 A rating of the PH connector '
    'needs 24 AWG.',
])

PB()
H(1, '7 Configuration')
H(2, '7.1 SW101: USB PD voltage and current')
P('Turn ON **one** switch from 1 to 5 and **one** from 6 to 8. The '
  'CYPD3177 reads SW101 only when the cable is plugged in, so unplug and '
  'replug after changing it. If more than one switch in a group is ON, the '
  'lower setting wins.')
TABLE(['Switch ON', 'Lowest voltage accepted', 'Notes'], [
    ['1', '5 V', 'Any charger; 12 V and motors weak'],
    ['2', '9 V', 'Minimum for the 12 V fan rail'],
    ['3', '**12 V**', '**Recommended**'],
    ['4', '15 V', 'Better for heavy motor loads'],
    ['5, or none of 1–5', '20 V', 'Only 20 V accepted'],
], [3.4, 4.0, 9.6], '**Table.** Switches 1–5, minimum voltage.')
TABLE(['Switch ON', 'Current asked for', 'Notes'], [
    ['6', '1 A', 'CPU and small loads'],
    ['7', '2 A', ''],
    ['8', '**3 A**', '**Recommended**; any cable'],
    ['none of 6–8', '5 A', '100 W charger and a 5 A cable'],
], [3.4, 4.0, 9.6], '**Table.** Switches 6–8, requested current.')
TABLE(['Use', 'SW101 ON', 'Charger'], [
    ['Programming / CPU only', '1, 6', 'Any USB port'],
    ['Fans only', '3, 8', '12 V or more, 3 A (≥ 36 W)'],
    ['Fans + motors', '3, 8 (or 4, 8)', '**15–20 V, 3 A (≥ 45 W)**'],
    ['Heavy motor load', 'all OFF', '20 V 5 A (100 W), 5 A cable'],
], [6.0, 3.5, 7.5], '**Table.** Recommended settings.')

H(2, '7.2 Buttons, LEDs and jumpers')
TABLE(['Ref', 'Position', 'Function'], [
    [r, inches_pos, f] for r, inches_pos, f in [
        (r, (f'{side}{pos} mm\n{inches(pos)} in'), f)
        for r, side, pos, f in [
            ('SW201', '', '(22.2, 29.6)', '**RESET**: pulls ESP32 EN low'),
            ('SW202', '', '(15.6, 29.6)', '**BOOT/PROG**: GPIO0 low; also a '
             'user button'),
            ('D101', '', '(2.3, 31.4)', 'Green: USB power present (JP101 '
             'bridged)'),
            ('D102', '', '(2.3, 33.1)', 'Blue: VBUS on (JP102 bridged)'),
            ('D103', '', '(2.3, 34.9)', 'Red: CYPD3177 FAULT, no PD '
             'contract'),
            ('D501', '', '(2.3, 36.6)', 'Red: ~PWR_SW_FAULT, a DRV81646 or '
             'INA3221 fault'),
            ('D201', '', '(2.4, 39.2)', 'RGB status LED (GPIO46), pixel 0 '
             'of the J203 chain'),
            ('JP101', 'back, ', '(7.9, 30.3)', 'Bridged: D101 shows VUSB'),
            ('JP102', 'back, ', '(7.9, 33.1)', 'Bridged: D102 shows VBUS'),
            ('JP501', 'back, ', '(14.0, 71.3)', 'VM1 for J501–J504: 1–2 = '
             '12 V (default), 2–3 = 36 V'),
            ('JP502', 'back, ', '(28.0, 71.3)', 'VM2 for J505–J508: 1–2 = '
             '36 V (default), 2–3 = 12 V'),
        ]]
], [1.8, 4.2, 11.0])
NOTE('**Never bridge all three pads of JP501 or JP502:** that joins 12 V to '
     '36 V.')

H(1, '8 Interfaces')
H(2, '8.1 I²C bus (SDA GPIO1, SCL GPIO2, 2.2 kΩ to 3.3 V)')
TABLE(['Address', 'Device', 'Ref', 'Notes'], [
    ['0x08', 'CYPD3177 PD sink', 'U102', 'Interrupt on GPIO48'],
    ['0x40', 'INA3221 current monitor', 'U302', '+12V across R313, +5V '
     'across R609; alerts on ~PWR_SW_FAULT'],
    ['0x48', 'TMP102 temperature', 'U209', 'Alert on GPIO9'],
    ['0x60', 'LM51261A-Q1 boost', 'U401', 'Answers only while EN_36V is '
     'high'],
    ['0x74', 'TPS55289-Q1 buck-boost', 'U301', 'Answers only while EN_12V '
     'is high'],
    ['0x10, 0x44', 'VEML7700, STS4L', 'external', 'Light sensor board'],
], [2.2, 4.6, 2.0, 8.2])
H(2, '8.2 Light sensor board (light-sensor2)')
P('A 17.0 × 7.9 mm (0.67 × 0.31 in) accessory with a Vishay VEML7700 '
  'ambient light sensor and a Sensirion STS4L-AD1B temperature sensor, '
  '4.7 kΩ pull-ups and a 4-pin JST SH connector (Qwiic pinout). Neither '
  'sensor has an interrupt output; poll them from firmware.')
TABLE(['J202 pin', 'Signal', 'Sensor J1 pin'], [
    ['1', 'FUSED_5V', 'not connected'], ['2', '+3V3', '2'],
    ['3', '~INT2', 'not connected'], ['4', 'SCL', '4'], ['5', 'SDA', '3'],
    ['6', 'GND', '1']], [3.0, 3.0, 4.0], '**Table.** Cable from J202 '
    '(PicoBlade) to the sensor board J1 (JST SH).')
H(2, '8.3 SPI (DRV81646 daisy chain)')
P('GPIO11 (SDI) → U501 → U502 → GPIO13 (SDO); GPIO12 is the clock and '
  'GPIO10 the chip select. Each driver answers only while its VM supply is '
  'on. The shared open-drain ~PWR_SW_FAULT line (DRV81646 and INA3221) '
  'goes to GPIO16 and LED D501.')
H(2, '8.4 ESP32-S3 GPIO map')
TABLE(['GPIO', 'Net', 'Use'], [
    ['0', '~INT', 'BOOT button SW202, automatic programming'],
    ['1, 2', 'SDA, SCL', 'I²C'],
    ['3–6', 'IO3–IO6', 'J205 inputs'],
    ['7', 'EN_12V', '12 V enable'],
    ['8', '~USBC_PWR', 'Low = VBUS on'],
    ['9', '~TEMP', 'TMP102 alert'],
    ['10–13', 'CS, SDI, CLK, SDO', 'SPI to U501 and U502'],
    ['14', 'EN_36V', '36 V enable'],
    ['15', 'EN_5V', '5 V enable'],
    ['16', '~PWR_SW_FAULT', 'Output and current-monitor fault'],
    ['17, 18', 'PG_36, PG_5V', '36 V and 5 V status'],
    ['19, 20', 'USB D−, D+', 'USB-C'],
    ['21', 'PG_12', '12 V fault'],
    ['38', '~INT2', 'J202 interrupt'],
    ['39–42', 'IO39–IO42', 'J204, through the level shifter'],
    ['43, 44', 'U0TXD, U0RXD', 'Serial, J201'],
    ['45', 'FAN_PWM', 'Blower speed, inverted'],
    ['46', 'STATUS_LED', 'D201, then J203'],
    ['47', 'FAN_TACH', 'Blower tach'],
    ['48', '~INT3', 'CYPD3177 interrupt'],
], [2.2, 4.0, 10.8])
P('GPIO35–37 are used by the PSRAM. No pins are free. GPIO0–21 can be '
  'read and driven by the ESP32\'s low-power core, so the fault lines and '
  'the enables are there for a backup shutdown.')

PB()
H(1, '9 ESD and surge protection')
TABLE(['Connector', 'Lines', 'Protection'], [
    ['J101', 'CC1, CC2', 'In U102, ±8 kV contact. D104 is optional and not '
     'fitted'],
    ['J101', 'VBUS', 'D105 TDS2211P, and the 23 V lockout'],
    ['J101', 'D+, D−', 'U202 USBLC6-2SC6, ±8 kV contact'],
    ['J201', 'Signals', 'None. Add protection if the cable leaves the case'],
    ['J201', '+5V', 'D206 SMAJ5.0A'],
    ['J202', 'Signals', 'U206 D3V3XA4B10LP, ±12 kV contact'],
    ['J202', '+5V, +3V3', 'D203 PJSD05TS, D202 PJSD03TS'],
    ['J203', 'Data', 'D208 TPD1E05U06, ±12 kV contact'],
    ['J203', 'FUSED_5V', 'F201 and D205 PJSD05TS'],
    ['J204', 'Signals', 'U205 TPD4E05U06, ±12 kV contact'],
    ['J204', '+5V', 'D204 PJSD05TS'],
    ['J205', 'IO3–IO6, +3V3', 'U207 D3V3XA4B10LP, D207 SMAJ3.3CA'],
    ['J501–J504, J301', 'VM1', 'D504, D505 ESDSBLC48VLB, ±30 kV'],
    ['J505–J508, J401', 'VM2', 'D502, D503 ESDSBLC48VLB, ±30 kV'],
    ['J501–J508', 'Outputs', 'Clamp to VM and body diode in U501 and U502'],
], [3.8, 3.4, 9.8])
NOTE('J301 and J401 are protected by the VM diodes only while JP501 and '
     'JP502 are in their default positions.')

H(1, '10 Test points')
P('Use TP304, TP404 or TP603 as the ground reference. Measure +5V at J601 '
  'pin 1 and +3V3 at J205 pin 1.')
TABLE(['TP', 'Net', 'Position (mm)', 'Position (in)', 'Expected'], [
    [tp, net, pos, inches(pos), text] for tp, net, pos, text in [
    ['TP101', 'VUSB', '(8.8, 27.6)', '5 V, then the contract voltage'],
    ['TP102', 'VBUS', '(27.6, 17.4)', '0 V, then the contract voltage'],
    ['TP103', 'VBUS_FET_EN', '(24.5, 14.8)', '0 V = on'],
    ['TP104', 'FAULT', '(7.4, 34.8)', 'low = contract made'],
    ['TP201', '~RESET', '(57.7, 24.7)', '3.3 V'],
    ['TP301', 'PG_12', '(58.6, 44.5)', '3.3 V = no fault'],
    ['TP302', 'EN_12V', '(36.0, 51.3)', '3.3 V = on'],
    ['TP303', 'VOUT_12', '(50.3, 52.9)', '12.0 V plus load current × '
     '24 mΩ'],
    ['TP401', 'PG_36', '(66.9, 54.4)', '3.3 V = 36 V good'],
    ['TP402', '+36V', '(67.0, 57.6)', '36 V (24.1 V without firmware)'],
    ['TP403', 'EN_36V', '(38.8, 30.1)', '3.3 V = on'],
    ['TP501', '~PWR_SW_FAULT', '(8.5, 61.8)', '3.3 V = no fault'],
    ['TP601', 'PG_5V', '(56.8, 40.5)', '3.3 V = 5 V good'],
    ['TP602', 'EN_5V', '(34.6, 41.6)', '1.8 V or more = on'],
    ['TP304\nTP404\nTP603', 'GND',
     '(63.8, 44.5)\n(65.6, 51.6)\n(14.4, 7.7)', '0 V reference'],
]], [2.4, 3.2, 3.0, 3.0, 5.4])

PB()
H(1, '11 Thermal estimates')
NOTE('**All heat and temperature figures in this chapter are estimates** '
     'from datasheet curves and a simple model. None has been measured. '
     '**The blower\'s airflow in the case and its cooling are '
     'assumptions,** set out below.')
P('The temperatures come from a steady-state model of this board '
  '(datasheet/thermal_model.py). It rasterizes the copper on all four '
  'layers, solves in-plane heat spreading through copper and FR-4, and '
  'removes heat from both faces with a combined convection and radiation '
  'coefficient: 10 W/m²K per face in still open air, 5 W/m²K in a closed '
  'shallow enclosure. On the aluminum plate, the board sits 1.8 mm '
  '(0.07 in) above the 2 mm (0.08 in) plate of the case, joined by the '
  '64 × 47 mm (2.52 × 1.85 in) 3 W/mK gap pad, with no metal under the '
  'antenna; the plate gives off heat at 10 W/m²K. "In the case, blower off" '
  'is the board on its plate with 5 W/m²K on the top, for the closed '
  'cover. The blower columns add the blower\'s air stream (11.7). '
  'Ambient is 25 °C (77 °F); all temperatures rise one-for-one with '
  'ambient. Junction temperatures add the part\'s junction-to-board '
  'parameter (ψJB) times its loss to the board temperature under it: the '
  'datasheet value for the ICs and an assumed 2 K/W for the MOSFETs.')
TABLE(['Case', 'Loads', 'Input', 'Board loss'], [
    [c.capitalize(), v['loads'],
     f"≈ {v['pin']} W, {v['iin']} A at 20 V", f"{v['loss']} W"]
    for c, v in CASES.items()
], [2.2, 8.4, 4.0, 2.4], '**Table.** Load cases.')
P('**Expected** is seven 12 V fans at 180 mA (1.26 A), four 36 V motors '
  f"at 100 mA, and {CASES['expected']['rails']['+5V']['amps']:.2f} A at 5 V: "
  'four eye LEDs at full white (0.24 A), the case blower (Delta '
  'KDB0305HA3-00, 0.35 A typical at full speed) and the status LED. The '
  'Wakefield-Vette maps use 0.35 A at 5 V, because that blower draws only '
  '0.10 A. **Maximum** puts every rail at '
  f"its current limit at once. That takes about {CASES['maximum']['pin']} "
  'W, more than a 100 W charger can supply, so it is an upper bound. The '
  'input parts are calculated at the 5 A contract limit.')

# Where the heat is made, from loads_<case>.json (the model's input)
LOSS = {c: json.load(open(D + f'loads_{c}.json')) for c in CASES}
GROUPS = [
    ('12 V supply (U301, L301, R313)', 'U301 L301 R313'),
    ('5 V supply (U601, L601, R609)', 'U601 L601 R609'),
    ('ESP32-S3 (U201)', 'U201'),
    ('36 V MOSFET Q405', 'Q405'), ('36 V MOSFET Q401', 'Q401'),
    ('36 V inductor L401 and sense R402', 'L401 R402'),
    ('36 V controller U401', 'U401'),
    ('VBUS switch U101', 'U101'), ('USB-C connector J101', 'J101'),
    ('3.3 V supply (U203, L201)', 'U203 L201'),
    ('Fan switch U501', 'U501'), ('Motor switch U502', 'U502'),
    ('Status LED D201', 'D201'),
]
grows = []
for name, refs in GROUPS:
    w = [sum(LOSS[c].get(r, 0) for r in refs.split()) for c in CASES]
    grows.append((w[0], [name] + ['%.2f W' % v for v in w]))
assert {r for _, refs in GROUPS for r in refs.split()} == set(
    LOSS['expected']), 'a part with a loss is missing from GROUPS'
TABLE(['Part', 'Expected load', 'Maximum load'],
      [r for _, r in sorted(grows, key=lambda e: -e[0])] +
      [['**Board total**', f"**{CASES['expected']['loss']} W**",
        f"**{CASES['maximum']['loss']} W**"]],
      [8.4, 3.0, 3.0], '**Table.** Where the heat is made (datasheet/'
      'loads.py). 12 V: 95 % efficiency at 1–2 A (TPS55289-Q1 datasheet, '
      'Figure 5-6), ±1.5 %; most of that heat is in U301, which holds the '
      'MOSFETs.')
EFF = CASES['expected']['rails']
ESP_OUT, ESP_LOSS = 0.5, 0.09  # 3.3 V supply: U203 and L201, see loads.py
EFF_ROWS = [(EFF[rail]['loss'], [
    rail, name, f"{EFF[rail]['amps']} A", f"{EFF[rail]['out']:.1f} W",
    f"{EFF[rail]['loss']:.1f} W", f"**{EFF[rail]['eff']} %**"])
    for rail, name in (('+5V', 'TPS552892-Q1 (U601)'),
                       ('+12V', 'TPS55289-Q1 (U301)'),
                       ('+36V', 'LM51261A-Q1 (U401)'))
] + [(ESP_LOSS, ['+3V3', 'TPS54202 (U203)', '0.15 A', f'{ESP_OUT:.1f} W',
                 f'{ESP_LOSS:.1f} W',
                 f'**{round(100 * ESP_OUT / (ESP_OUT + ESP_LOSS))} %**'])]
TABLE(['Rail', 'Converter', 'Load', 'Output', 'Loss', 'Efficiency'],
      [r for _, r in sorted(EFF_ROWS, key=lambda e: -e[0])],
      [1.8, 5.0, 2.4, 2.6, 2.4, 2.8], '**Table.** Efficiency at the '
      'expected load, 20 V input (+3V3: from VUSB), from the makers\' curves.')

PB()
H(2, '11.1 Temperature maps')
P('All maps share one color scale, 25 to 125 °C (77 to 257 °F): blue near '
  'ambient, yellow from about 45 °C (113 °F), where the board is warm to '
  'the touch, then orange and red. Hotter than 125 °C is the darkest red. '
  'The plate maps show the board only; the plate itself runs cooler.')
n = [13]


def pair(a, b, ca, cb):
    IMG2(f'heat_{a}.png', f'heat_{b}.png', 8.2,
         f'**Figure {n[0]}.** {ca}', f'**Figure {n[0] + 1}.** {cb}',
         maxh=9.6)
    n[0] += 2


def warn(case, cool):
    return ' **Over the limits.**' if over(case, cool) else ''


pair('expected_open', 'expected_encl', 'Expected load, open air.',
     'Expected load, closed enclosure.' + warn('expected', 'encl'))
pair('expected_plate_open', 'expected_plate_encl',
     'Expected load, on the aluminum plate.',
     'Expected load, in the case, blower off.'
     + warn('expected', 'plate_encl'))
PB()
pair('maximum_open', 'maximum_encl', 'Maximum load, open air.'
     + warn('maximum', 'open'),
     'Maximum load, closed enclosure.' + warn('maximum', 'encl'))
pair('maximum_plate_open', 'maximum_plate_encl',
     'Maximum load, on the aluminum plate.' + warn('maximum', 'plate_open'),
     'Maximum load, in the case, blower off.'
     + warn('maximum', 'plate_encl'))
PB()
P('With a blower: the dashed outline is the air stream, from the '
  'blower\'s outlet to the slots in the right wall. **Delta '
  f"KDB0305HA3-00 (fitted):** {FLOW['plate_delta']:.2f} CFM at full speed, "
  f"{FLOW['plate_delta_half']:.2f} CFM at half airflow. **Wakefield-Vette "
  f"DB0300305H1A-BT0:** {FLOW['plate_wf']:.2f} and "
  f"{FLOW['plate_wf_half']:.2f} CFM. Half airflow is for a blower slowed in "
  'firmware, or a case partly blocked by fabric.')
for case in ('expected', 'maximum'):
    L = case.capitalize()
    pair(f'{case}_plate_delta', f'{case}_plate_delta_half',
         f'{L} load, in the case, Delta blower.'
         + warn(case, 'plate_delta'),
         f'{L} load, in the case, Delta blower at half airflow.'
         + warn(case, 'plate_delta_half'))
PB()
for case in ('expected', 'maximum'):
    L = case.capitalize()
    pair(f'{case}_plate_wf', f'{case}_plate_wf_half',
         f'{L} load, in the case, Wakefield blower.' + warn(case, 'plate_wf'),
         f'{L} load, in the case, Wakefield blower at half airflow.'
         + warn(case, 'plate_wf_half'))

PB()
H(2, '11.2 Component temperatures')
COOL_HEAD = ['Open\nair', 'Encl.', 'Plate', 'Case,\nblower\noff',
             'Wake-\nfield', 'Wake-\nfield\nhalf', 'Delta', 'Delta\nhalf']
for li, case in enumerate(('expected', 'maximum')):
    rows = []
    for r in TEMPS:
        row = [r['ref'], r['name'], '%.2f' % r['loss'][li]]
        for cool in COOLS:
            tb, tj = r['temps'][COLS.index((case, cool))]
            c, f = f'{tj}', f'{fahrenheit(tj)}'
            row.append(f'**{c} ✗**\n**{f}**' if tj > r['limit']
                       else f'{c}\n{f}')
        rows.append(row + [f"{r['limit']}\n{fahrenheit(r['limit'])}"])
    TABLE(['Ref', 'Part', 'Loss\nW'] + COOL_HEAD + ['Limit\n°C\n°F'], rows,
          [1.1, 3.1, 1.1] + [1.3] * 8 + [1.1],
          f'**Table.** {case.capitalize()} load: estimated part '
          'temperatures at 25 °C (77 °F) ambient, from build/temps.json: the '
          'junction temperature for parts with a ψJB value, otherwise the '
          'hottest board temperature under the part. In each cell, the upper '
          'line is °C and the lower line °F. ✗ = over the limit. "Plate": on '
          'the aluminum plate in open air; "case" and the blower columns: in '
          'the case on its plate, with the blower off, the Wakefield-Vette '
          'or the Delta blower, at full or half airflow. The limit is the '
          'maximum '
          'junction (ICs, MOSFETs) or operating temperature (module, '
          'connector, inductors, resistors).')
    if li == 0:
        PB()


def summary(case, cool):
    m, r = margin(case, cool)
    hot, ref = hottest(case, cool)
    text = (f'the board runs at about {span(case, cool)} under the listed '
            f'parts, hottest at {ref}. ')
    o = over(case, cool)
    if o:
        text += (f'**Over the limits:** {", ".join(o)}. Don\'t run it this '
                 'way.')
    else:
        text += (f'The smallest margin is {round(m)} °C '
                 f'({round(m * 9 / 5)} °F), at {r["ref"]} '
                 f'({r["name"]}, limit {cf(r["limit"])}).')
    return text


UL([f'**{case.capitalize()} load, {COOL_NAME[cool]}:** '
    + summary(case, cool) for case, cool in COLS])

H(2, '11.3 Ambient limits')
TABLE(['Load', 'Cooling', 'Highest ambient\n°C', '°F', 'Set by'], [
    [case.capitalize(), COOL_NAME[cool], *amb[(case, cool)]]
    for case, cool in COLS], [2.2, 5.2, 2.6, 1.4, 5.6],
    '**Table.** Highest ambient temperature with every listed part inside '
    'its limit, from the model (25 °C plus the smallest margin in 11.2). '
    'Estimates, not measured; leave a margin.')

H(2, '11.4 Cooling built into the board')
UL([
    '**Solid ground layer:** In1, 0.1 mm (0.004 in) below the parts, spreads '
    'the heat over the whole board.',
    '**370 ground vias** carry heat and return current between the layers '
    'and to the back.',
    '**Vias in the cooling pads** of U102, U201, U302, U401, U501 and U502. '
    'Ordinary part pads have no vias, so they don\'t lose solder.',
    '**12 V supply (U301):** VBUS and VOUT_12 copper runs under the chip and '
    'down to pours on the back, about 7.7 × 4 mm (0.30 × 0.16 in) for VBUS '
    'and 52 mm² (0.08 in²) for VOUT_12.',
    '**36 V controller (U401):** its 12 cooling vias also join a ground area '
    'on In2.',
    '**Ground copper on both outer layers** is kept because it carries heat.',
])

H(2, '11.5 What you need to do')
UL([
    '**Order 1 oz inner copper.** VBUS carries up to 5 A on In2. With 1 oz '
    'it warms by about 10 °C (18 °F); with 0.5 oz, by about 30 °C (54 °F).',
    '**Put an electrically insulating thermal pad between the board and the '
    'plate.** There is 12 V, 36 V and VBUS copper on the back, and solder '
    'mask is not reliable insulation.',
    '**Trim the connector pins to 1.0 mm (0.04 in)** below the board, or '
    'they touch the plate. Polyimide tape covers the plate below them.',
    '**Press the board evenly** with the four M3 screws. The pad covers the '
    'area under U301, U401, U501, U502, U601, Q401 and Q405.',
    '**Let fresh air in on one side and out on the other,** without '
    'recirculating.',
    '**Use a 15–20 V contract.** It lowers the input current, and with it '
    'the heat in the USB-C connector and the VBUS switch.',
])

H(2, '11.6 Firmware protection')
UL([
    'U209 sits 1.2 mm (0.05 in) from U301 and pulls GPIO9 low at 80 °C '
    '(176 °F), even without firmware setup.',
    'There is no temperature sensor near the 36 V MOSFETs. Measure them on '
    'the first board, at the expected load and then in steps up to the '
    'highest load you will use.',
    'Speed up the blower and lower the load as U209 warms. Switch off +36V '
    'and +12V if the blower\'s tach stops.',
])

H(2, '11.7 What the blower can do')
P('The case is built for the **Delta KDB0305HA3-00C1J** blower on J602. The '
  'Wakefield-Vette DB0300305H1A-BT0 chosen first fits the same lid and '
  'J602 pinout apart from the plug; the model shows both. From the makers\' '
  'datasheets (Delta spec rev 02, pages 1, 4 and 7; Wakefield Slim-Line '
  'datasheet Rev A, page 6):')
TABLE(['', 'Delta KDB0305HA3-00C1J', 'Wakefield DB0300305H1A-BT0'], [
    ['Size', '30 × 30 × 3.5 mm max (1.18 × 1.18 × 0.14 in)',
     '30 × 30 × 3.2 mm (1.18 × 1.18 × 0.13 in)'],
    ['Supply, current', '5 V (4.5–5.5 V), 0.35 A typ, 0.50 A max',
     '5 V, 0.10 A typ, 0.30 A rated'],
    ['Speed', '12,500 RPM ± 10 %', '9,500 RPM'],
    ['Free airflow', '0.95 CFM (0.45 l/s)', '0.70 CFM (0.33 l/s)'],
    ['Highest static pressure', '24.0 mm H₂O (0.95 in H₂O)',
     '8.37 mm H₂O (0.33 in H₂O)'],
    ['Noise', '42.0 dB(A), 46.0 max, at 0.5 m (Delta\'s drawing)',
     '34.1 dB(A)'],
    ['Airflow in this case (model)', f"{FLOW['plate_delta']:.2f} CFM",
     f"{FLOW['plate_wf']:.2f} CFM"],
    ['Plug', 'JST 04SUR-32S, fits J602 as delivered',
     'bare 32 AWG leads: fit a JST 04SUR-32S'],
], [4.2, 6.4, 6.4], '**Table.** The two blowers.')
P('**How the model treats a blower.** The air leaves the outlet at x = '
  '31 mm (1.22 in), y 43.6–71.6 mm (1.72–2.82 in), and crosses the 12 V and '
  '36 V supplies to the slots in the right wall at y 50.6–72.4 mm '
  '(1.99–2.85 in). Under that stream the top of the board gives its heat to '
  'the moving air instead of to still air, and the air warms as it goes. '
  'Everything else is as in "in the case, blower off". The assumptions:')
UL([
    '**Wakefield airflow in the case: 0.42 CFM** (0.20 l/s), the middle of '
    '0.35–0.5 CFM: the slots and the parts in its way hold it back from the '
    'free-air 0.70 CFM.',
    '**Delta airflow: 0.65 CFM** (0.31 l/s): the same case resistance '
    '(pressure growing with the square of the flow) meets the Delta\'s P-Q '
    'curve at about 8.5 mm H₂O. Its higher pressure loses less to the case.',
    '**Heat transfer under the stream: 40 W/m²K at 0.42 CFM** over the '
    'board area. The air moves about 0.9 m/s (180 ft/min) between the parts '
    'and the lid; a flat plate would give about 26 W/m²K, and the sides of '
    'the parts roughly double the area. It grows with the square root of '
    'the flow: 50 W/m²K for the Delta, 28 and 35 W/m²K at half airflow.',
    '**Half airflow is half speed:** the blower then uses 1/8 of its power. '
    'Its own power warms the air before it reaches the board: '
    f"Delta {FANW['plate_delta']:.2f} W and {FANW['plate_delta_half']:.2f} W, "
    f"Wakefield {FANW['plate_wf']:.2f} W and {FANW['plate_wf_half']:.2f} W.",
    '**Not modelled:** the shade behind tall parts (L401 and L301), air '
    'that leaves early through the lid slots, and the warming of the cover '
    'and of the air outside the stream.',
])


def air_row(case, cool):
    w, rise, h = AIR[(case, cool)]
    hot, ref = hottest(case, cool)
    off, _ = hottest(case, 'plate_encl')
    return [case.capitalize(), COOL_NAME[cool].replace('in the case, ', ''),
            f'{FLOW[cool]:.2f}', f'{w:.1f} W',
            f'{rise:.0f} °C\n{rise * 9 / 5:.0f} °F',
            f'{hot} °C ({fahrenheit(hot)} °F) at {ref}',
            f'{off - hot} °C\n{(off - hot) * 9 / 5:.0f} °F']


TABLE(['Load', 'Blower', 'CFM', 'Heat the air takes', 'Air warms by',
       'Hottest listed part (board)', 'Cooler than blower off'],
      [air_row(c, k) for c in ('expected', 'maximum') for k in FANS],
      [1.8, 4.0, 1.2, 2.0, 1.8, 4.0, 2.2],
      '**Table.** What the blowers do in the model, at 25 °C (77 °F) '
      'ambient. The rest of the heat still goes through the plate. The '
      'air warms by the blower\'s own power too.')
e = CASES['expected']['loss']
mx = int(max_ambient('maximum', 'plate_delta')[0])
UL([
    f'**The plate still does most of the work.** Of the {e} W at the '
    f"expected load the Delta's air takes about "
    f"{AIR[('expected', 'plate_delta')][0]:.1f} W and the plate the rest, "
    'because only the 12 V and 36 V supplies are under the stream.',
    f"**The Delta is only a little better than the Wakefield.** Hottest "
    f"part at the maximum load: {hottest('maximum', 'plate_delta')[0]} °C "
    f"against {hottest('maximum', 'plate_wf')[0]} °C; at the expected load "
    f"{hottest('expected', 'plate_delta')[0]} °C against "
    f"{hottest('expected', 'plate_wf')[0]} °C. Its extra airflow is mostly "
    'spent carrying away its own 1.75 W, and it is louder and draws 0.25 A '
    'more from the 5 V rail. At half speed it uses about 0.2 W and is '
    'nearly as good: run it slow until the board warms up.',
    f"**The maximum load (about {CASES['maximum']['loss']:.0f} W)** "
    + ('is still over the limits with the Delta blower.'
       if over('maximum', 'plate_delta') else
       'is inside the limits with the Delta blower at 25 °C (77 °F), but '
       f'only up to about {mx} °C ({fahrenheit(mx)} °F) ambient (11.3).')
    + ' Limit the load in firmware.',
    '**U601, L601, U101 and the ESP32 are outside the stream** and rely on '
    'the plate. Q405 sits below the stream, behind L401.',
    '**Firmware:** the Delta needs at least 30 % duty to start from rest '
    '(Delta spec page 7). The board\'s PWM is inverted (§6), so start it at '
    'full speed and slow it down after the tach shows it turning.',
    '**Check on the first board:** Q405, U301 and the ESP32\'s shield with '
    'a thermocouple, in the closed case at the expected load, after 30 '
    'minutes, with the blower at full and at half speed.',
])

PB()
H(1, '12 Mechanical')
TABLE(['Parameter', 'Value'], [
    ['Board size', '76.2 × 88.0 mm (3.00 × 3.46 in)'],
    ['Thickness', '1.6 mm (0.063 in), 4 layers, 1 oz copper on every layer '
     '(select 1 oz inner copper on the order). FR-4 layers 0.1 / 1.24 / '
     '0.1 mm (0.004 / 0.049 / 0.004 in)'],
    ['Finish', 'ENIG; solder mask and silkscreen both sides'],
    ['Mounting holes', '4 × M3, 3.2 mm (0.126 in) holes at (3.5, 3.5), '
     '(72.7, 3.5), (3.5, 84.5), (72.7, 84.5) mm = (0.14, 0.14), '
     '(2.86, 0.14), (0.14, 3.33), (2.86, 3.33) in; spacing 69.2 × 81.0 mm '
     '(2.72 × 3.19 in)'],
    ['Fiducials', '3, top side: (12.9, 4.7), (66.4, 17.8) and (3.0, 77.5) '
     'mm = (0.51, 0.19), (2.61, 0.70) and (0.12, 3.05) in'],
    ['Tallest parts', 'inductor L401, 6.2 mm (0.24 in) above the board, '
     'then the can capacitors C301, C302, C501, C502 (5.8 mm / 0.23 in)'],
    ['Component side', 'top only (jumpers on the back are copper only)'],
    ['Antenna', 'ESP32 antenna at the top edge: keep metal, wires and the '
     'plate away from it'],
], [4.0, 13.0])
TABLE(['Layer', 'Use'], [
    ['F.Cu', 'Parts, power, signals, GND'],
    ['In1.Cu', 'GND'],
    ['In2.Cu', '+3V3, VBUS, +36V, some GND'],
    ['B.Cu', 'GND, signals, power pours'],
], [3.0, 14.0])
P('Positions are measured from the top-left corner of the board with the '
  'component side up and the USB-C connector on the left edge. The case is '
  'in §13.')

H(1, '13 Case')
P('The case is a printed cover on a 2 mm (0.08 in) aluminum plate, with '
  'clamps for the wires and a hood over the USB-C plug. A 5 V blower (Delta '
  'KDB0305HA3-00C1J) below '
  'the lid draws air in through a grille at the left and blows it to the '
  'right, straight at the 12 V supply, then across the 36 V supply and out '
  'through six slots in the right wall and the lid slots above C412–C421. '
  'The files are in enclosure/ (made by make_case.py), and '
  'enclosure/README.md has the assembly steps. **It has not been '
  'test-printed yet.**')
IMG2('case_in_use.jpg', 'case_exploded.jpg', 8.2,
     f'**Figure {n[0]}.** The case with its cables.',
     f'**Figure {n[0] + 1}.** The parts of the case.', maxh=9.0)
n[0] += 2

H(2, '13.1 Dimensions')
TABLE(['Item', 'mm', 'inches'], [
    ['**Complete case**, with plate, clamps and hood',
     '**111.2 × 103.0 × 14.5**', '**4.38 × 4.06 × 0.57**'],
    ['Printed base instead of frame and plate (no clamps)',
     '81.2 × 93.0 × 13.5', '3.20 × 3.66 × 0.53'],
    ['Cover alone, length and width', '81.2 × 93.0', '3.20 × 3.66'],
    ['Plate sticks out: right and bottom', '10.0', '0.39'],
    ['Plate sticks out: left, below the USB-C plug', '20.0', '0.79'],
    ['Bumps on the lid (included in the height)', '1.0', '0.04'],
    ['Lid thickness; thinnest, above L401 and J602', '2.0; 1.2',
     '0.079; 0.047'],
    ['Side wall thickness', '2.0', '0.079'],
    ['Plate thickness', '2.0', '0.079'],
    ['Gap from board to plate', '1.8', '0.071'],
    ['Longest pin allowed below the board', '1.0', '0.039'],
    ['Thermal pad (3 to 67 mm from the left edge, 31 to 78 mm from the top)',
     '64 × 47 × 2', '2.52 × 1.85 × 0.08'],
    ['Blower position (x; y)', '1.0–31.0; 42.6–72.6',
     '0.04–1.22; 1.68–2.86'],
    ['Largest plug for the USB-C hood (along the case × out × high)',
     '30 × 15.0 × 9.3', '1.18 × 0.59 × 0.37'],
    ['USB-C cable for the hood, diameter', '4.2', '0.165'],
], [8.6, 4.6, 3.8], '**Table.** Case dimensions. The hood has room for a '
      'plug reaching 15.0 mm past J101 (12.4 measured); its other sizes are '
      'estimates.')
UL([
    'L401 reaches 8.3 mm (0.33 in) above the bottom of the board with '
    'tolerances, 0.2 mm (0.008 in) below the lid: don\'t use a taller part '
    'there. The case fits only the 5.8 mm (0.23 in) capacitors.',
    'The blower\'s underside is 2.6 mm (0.10 in) above the board. The '
    'tallest parts below it, U501 and U502, are 1.6 mm (0.06 in) high, so '
    '1.0 mm (0.04 in) is left; keep parts there under 2.0 mm (0.08 in).',
    'Openings: J101, the PicoBlade windows, light pipes over D101, D102, '
    'D103 and D501 and a window over D201 at the left edge, and pen holes '
    'for BOOT (SW202) and RESET (SW201) at (15.6, 29.6) and (22.2, 29.6) '
    'mm = (0.61, 1.17) and (0.87, 1.17) in. J201 (serial) is not fitted, '
    'so the lid has no window for it.',
    'Every wall of every printed part is at least 1.0 mm (0.039 in) thick, '
    'checked on the order files (2026-12-22). Only the lid between the '
    'strokes of the engraved letters is thinner, 0.5 mm (0.020 in) or '
    'more. The letters are single lines 0.55 mm (0.022 in) wide, capitals '
    '2.8 mm (0.11 in) or taller, as print services ask; the LED names, '
    'BOOT/RST and ANALOG/EYES/I2C are left off (the silkscreen names '
    'them). enclosure/order/cover_plain is the cover without labels.',
    'The fit was checked against the board\'s 3D models (2026-12-22, with '
    'J602\'s SUR header and the Delta blower at its 3.5 mm maximum): no '
    'part touches the cover, the base frame or the blower.',
])

H(2, '13.2 Printed and machined parts')
P('Print in MJF nylon (PA12). The plate weighs about 51 g (1.8 oz) and the '
  'printed parts about 35 g (1.2 oz) together.')
TABLE(['Qty', 'Part', 'Size, mm', 'Size, inches'], [
    ['1', 'Base plate, aluminum 6061 or 5052', '111.2 × 103.0 × 2.0',
     '4.38 × 4.06 × 0.08'],
    ['1', 'Cover', '81.2 × 93.0 × 12.5', '3.20 × 3.66 × 0.49'],
    ['1', 'Base frame, between cover and plate', '81.2 × 90.8 × 5.3',
     '3.20 × 3.57 × 0.21'],
    ['1', 'Fan and motor clamp, lower half', '73.2 × 7.4 × 6.0',
     '2.88 × 0.29 × 0.24'],
    ['1', 'Fan and motor clamp, upper half', '73.2 × 7.4 × 4.0',
     '2.88 × 0.29 × 0.16'],
    ['1', 'Signal, 5 V and 12 V clamp, lower half', '7.4 × 48.0 × 8.1',
     '0.29 × 1.89 × 0.32'],
    ['1', 'Signal, 5 V and 12 V clamp, upper half', '7.4 × 48.0 × 6.5',
     '0.29 × 1.89 × 0.26'],
    ['1', '36 V clamp, lower half', '7.4 × 17.2 × 6.0',
     '0.29 × 0.68 × 0.24'],
    ['1', '36 V clamp, upper half', '7.4 × 17.2 × 4.0',
     '0.29 × 0.68 × 0.16'],
    ['1', 'USB-C hood, lower half', '17.4 × 58.3 × 5.0',
     '0.69 × 2.30 × 0.20'],
    ['1', 'USB-C hood, upper half', '17.4 × 58.3 × 6.5',
     '0.69 × 2.30 × 0.26'],
], [1.2, 7.4, 4.4, 4.0], '**Table.** Parts to have made, for one case '
      '(enclosure/order/).')
IMG('plate_drawing.png', 17.0,
    f'**Figure {n[0]}.** The aluminum plate. The gap at the top right is '
    'for the ESP32 antenna; a printed strip on the base frame fills it.')
n[0] += 1

H(2, '13.3 Screws and inserts')
ACCU = 'https://accu-components.com/us/'
TABLE(['Qty', 'Part', 'Where', 'Where to buy'], [
    ['4', '**M3 heat-set insert**, brass, for a 4.0 mm (0.157 in) hole, at '
     'most 5.7 mm (0.224 in) long', 'Posts in the cover',
     f'DigiKey [M30X226C]({DK}tri-star-industries-inc/M30X226C/13535344)'],
    ['4', '**M3 × 10 mm** (0.39 in) countersunk (flat-head) screw, 90°',
     'From below, through plate and board into the inserts',
     f'Accu [SIK-M3-10-A2]({ACCU}phillips-countersunk-screws/'
     '65912-SIK-M3-10-A2)'],
    ['11', '**M2 × 10 mm** (0.39 in) pan-head screw, steel',
     'Fan and motor clamp (5), 36 V clamp (2), USB-C hood (4)',
     f'Accu [SIP-M2-10-A2]({ACCU}phillips-pan-head-screws/'
     '65366-SIP-M2-10-A2)'],
    ['5', '**M2 × 12 mm** (0.47 in) pan-head screw, steel',
     'Signal, 5 V and 12 V clamp',
     f'Accu [SIP-M2-12-A2]({ACCU}phillips-pan-head-screws/'
     '65367-SIP-M2-12-A2)'],
    ['2', '**M1.6 × 6 mm** (0.24 in) countersunk screw; with the Delta\'s '
     '3.5 mm ears it ends flush with the nut',
     'Blower, from above', f'Accu [SPK-M1.6-6-A2]({ACCU}'
     'pozi-countersunk-screws/9487-SPK-M1-6-6-A2)'],
    ['2', '**M1.6 thin nut**, at most 1.0 mm (0.04 in) high',
     'Blower, inside the cover', f'Accu [HFN-M1.6-A2]({ACCU}'
     'hex-jam-nuts/73040-HFN-M1-6-A2)'],
], [1.1, 6.4, 5.2, 4.3], '**Table.** Screws and inserts for one case, '
      'with suppliers found on 2026-12-20. Check stock before you order, '
      'and buy spares. The M1.6 screws have a Pozidriv head, the others '
      'Phillips.')
UL([
    'All threads are metric. The M2 screws go into M2 × 0.4 threads in the '
    'plate, so only the cover has inserts.',
    'Use the exact lengths. Longer M2 screws stick out below the plate.',
    'M2 heads can be at most 4.0 mm (0.157 in) wide and 1.6 mm (0.063 in) '
    'high. Don\'t use nylon screws for the clamps.',
    'The M3 screw at the corner next to J205 presses on plastic, not '
    'aluminum: only make it snug.',
    'The insert maker asks for posts of 8.0 mm (0.314 in). Those in the '
    'cover are 7.0 mm (0.276 in) and joined to the walls, so press the '
    'inserts in slowly and tighten the screws gently.',
    'Put low-strength threadlocker on the M2 and M3 threads if the case is '
    'worn. Keep it off the printed parts.',
])

H(2, '13.4 Other components')
TABLE(['Qty', 'Part', 'Use', 'DigiKey'], [
    ['1', 'Blower, 5 V, 30 × 30 × 3.5 mm (1.18 × 1.18 × 0.14 in), with '
     'a JST 04SUR-32S plug', 'Below the lid, plugs into J602',
     'Delta KDB0305HA3-00, 603-2069-ND (spec KDB0305HA3-00C1J)'],
    ['1', 'Thermal pad, 3 W/mK, very soft, 2 mm (0.08 in) thick, cut to '
     '64 × 47 mm (2.52 × 1.85 in)', 'Between board and plate',
     't-Global TG-AD30-150-150-2.0'],
    ['1', 'Polyimide tape', 'On the plate below the connectors, not under '
     'the pad', 'Any'],
    ['1', 'Soft silicone sheet, 1 mm (0.04 in) thick, 80 × 20 mm '
     '(3.2 × 0.8 in)', 'Strips in the clamps and the hood', 'Not found'],
    ['4', 'Stick-on feet, at least 5 mm (0.2 in) high',
     'Only for use on a table', 'Any'],
], [1.1, 6.4, 5.0, 4.5], '**Table.** Other components for one case. '
      'enclosure/README.md has the sizes of the strips.')

H(2, '13.5 Wearing the case')
e_case, e_ref = hottest('expected', 'plate_encl')
P('**A closed fabric pocket is too hot.** In the case with the blower off, '
  f'the model puts the expected load at about {cf(e_case)} on the board at '
  f'25 °C (77 °F), or about {cf(e_case + 10)} in a 35 °C (95 °F) suit; a '
  'snug pocket holds the heat in more than the model\'s enclosure does, so '
  'it runs hotter still. The plate can burn the wearer: about 43 °C '
  '(109 °F) is the usual limit for long skin contact. Use an open mesh '
  'pocket with air from a fan, keep at least 10 mm (0.4 in) of spacer mesh '
  'between the plate and the body, face the cover outward, run the blower '
  'all the time, and have the firmware switch the supplies off when the '
  'board gets hot. These are estimates, so test it off the body first '
  '(enclosure/README.md).')

H(1, '14 References')
UL([
    'Schematic and PCB: KiCad project Power-5v-12v-24v-small (README.md '
    'has the full design notes).',
    'documents/Power-5v-12v-24v-small_Schematic.pdf: the schematic.',
    'design-review/design-review.md: layout review, DRC results and open '
    'items.',
    'Firmware: firmware/PowerBoardTest; libraries CYPD3177, DRV81646, '
    'LM51261A, TPS55289, FanControl. Arduino board esp32s3-power-small. '
    'Test plan: test/TEST_PLAN.md.',
    'Case: enclosure/ (make_case.py, README.md, order/).',
    'Datasheets: TI TPS552892-Q1, TPS55289-Q1, LM51261A-Q1, DRV81646, '
    'INA3221, TPS54202, TMP102; Infineon CYPD3177; NXP NX20P5090, NTS0104; '
    'Espressif ESP32-S3-WROOM-1; Vishay VEML7700; Sensirion STS4x; '
    'Delta KDB0305HA3-00C1J (spec rev 02); Wakefield-Vette '
    'DB0300305H1A-BT0; JST SUR connector catalogue (eSUR.pdf).',
])
H(1, '15 Revision history')
TABLE(['Date', 'Revision', 'Changes'], [
    ['2026-12-21', '1.1.0', 'Smaller board, 76.2 × 88 mm (was 76.2 × '
     '114.3 mm). 12 V supply changed to the TPS55289-Q1 (was LM5176 with '
     'four MOSFETs). INA3221 current monitor on +12V and +5V. GPIO map '
     'changed (§8.4). Larger back copper at U301 and more ground vias for '
     'cooling. First issue of this datasheet.'],
    ['2026-12-21', '1.1.0', 'Datasheet: new positions of SW201, SW202, D201 '
     'and TP403; 12 V current limit for the 24 mΩ sense resistor; case for '
     'this board (§13); temperature maps and tables from the model of this '
     'board, with the case and plate (§11).'],
    ['2026-12-22', '1.1.0', 'Case blower changed to the Delta '
     'KDB0305HA3-00C1J; J602 is now a JST SUR SM04B-SURS-TF for its plug '
     '(pin 3 tach, pin 4 PWM). Case: blower 3.5 mm thick, its screw ears, '
     'thermal pad without the J602 notch. Heat maps with the Wakefield and '
     'the Delta blowers at full and half airflow (§11.7). Expected 5 V load '
     '0.60 A.'],
    ['2026-12-22', '1.1.0', 'R616 (FAN_PWM_OUT pull-up) moved to (5.9, '
     '67.6) mm, clear of the blower screw\'s nut. Case: every wall at least '
     '1.0 mm (one window for J601 and J301, light pipes further apart, '
     'labels off the pockets, flat wire channels in the clamps, hood screws '
     'moved); no window for J201, which is not fitted (§13).'],
], [2.2, 1.8, 13.0])

# Landscape pages, one per schematic sheet. The heading styles switch
# the page orientation and start a new page.
SHEETS = [
    (1, 'USB-C input, USB PD and sheet overview'),
    (2, 'Controller: ESP32-S3, 3.3 V supply, I/O and sensors'),
    (3, '12 V supply (TPS55289-Q1) and current monitor (INA3221)'),
    (4, '36 V supply (LM51261A-Q1)'),
    (5, 'Fan and motor drivers (DRV81646)'),
    (6, '5 V supply (TPS552892-Q1) and blower connector'),
]
for n, name in SHEETS:
    if n == 1:
        H(1, 'Appendix A: Schematic', 'H1Landscape')
    else:
        PB()
    IMG(f'sch_{n}.png', 22.0, f'**Sheet {n} of {len(SHEETS)}.** {name}.')

# Board drawings are 600 dpi at 1:1, so pixels give the true size.
SCALE = 1.8
LAYERS = [
    ('assembly', 'Component layout, top side: pads, outlines and '
     'reference designators'),
    ('f_cu', 'Layer 1, top copper (F.Cu): components, power and signals'),
    ('in1_cu', 'Layer 2 (In1.Cu): ground plane'),
    ('in2_cu', 'Layer 3 (In2.Cu): +3V3, VBUS, +36V and some GND'),
    ('b_cu', 'Layer 4, bottom copper (B.Cu): GND, signals and power pours'),
]
for i, (img, name) in enumerate(LAYERS):
    if i == 0:
        H(1, 'Appendix B: Board layout', 'H1Portrait')
        P(f'All layers are seen from the top, so the bottom copper is not '
          f'mirrored. Drawn at about {SCALE} times actual size.')
    else:
        PB()
    px = Image.open(D + f'img/pcb_{img}.png').width
    IMG(f'pcb_{img}.png', px / 600 * 2.54 * SCALE, f'**{name}.**')

# ---------------------------------------------------------------- document
NS = ('xmlns:office="urn:oasis:names:tc:opendocument:xmlns:office:1.0" '
      'xmlns:style="urn:oasis:names:tc:opendocument:xmlns:style:1.0" '
      'xmlns:text="urn:oasis:names:tc:opendocument:xmlns:text:1.0" '
      'xmlns:table="urn:oasis:names:tc:opendocument:xmlns:table:1.0" '
      'xmlns:draw="urn:oasis:names:tc:opendocument:xmlns:drawing:1.0" '
      'xmlns:fo="urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0" '
      'xmlns:xlink="http://www.w3.org/1999/xlink" '
      'xmlns:dc="http://purl.org/dc/elements/1.1/" '
      'xmlns:meta="urn:oasis:names:tc:opendocument:xmlns:meta:1.0" '
      'xmlns:svg="urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0" '
      'xmlns:loext="urn:org:documentfoundation:names:experimental:'
      'office:xmlns:loext:1.0"')
FONT = 'Liberation Sans'
BLUE = '#1f4e78'
FOOTER = '''<style:footer><text:p
   text:style-name="Footer">Power-5v-12v-24v-small datasheet
   · rev 1.1.0 · page <text:page-number text:select-page="current"/>
   of <text:page-count/></text:p></style:footer>'''
styles = f'''
<office:font-face-decls>
 <style:font-face style:name="{FONT}"
   svg:font-family="'{FONT}'" style:font-family-generic="swiss"/>
</office:font-face-decls>
<office:styles>
 <style:default-style style:family="paragraph">
  <style:paragraph-properties fo:hyphenation-ladder-count="no-limit"/>
  <style:text-properties style:font-name="{FONT}"
    fo:font-size="9.5pt" fo:language="en" fo:country="US"/>
 </style:default-style>
 <style:style style:name="Standard" style:family="paragraph"/>
 <style:style style:name="Text_20_body"
   style:display-name="Text body"
   style:family="paragraph" style:parent-style-name="Standard">
  <style:paragraph-properties fo:margin-top="0cm"
    fo:margin-bottom="0.18cm" fo:line-height="118%"/>
 </style:style>
 <style:style style:name="Heading"
   style:family="paragraph"
   style:parent-style-name="Standard" style:next-style-name="Text_20_body">
  <style:paragraph-properties fo:keep-with-next="always"
    fo:margin-top="0.35cm" fo:margin-bottom="0.15cm"/>
  <style:text-properties fo:color="{BLUE}" fo:font-weight="bold"/>
 </style:style>
 <style:style style:name="Heading_20_1"
   style:display-name="Heading 1"
   style:family="paragraph"
   style:parent-style-name="Heading" style:default-outline-level="1">
  <style:paragraph-properties fo:margin-top="0.45cm"
    fo:border-bottom="0.5pt solid {BLUE}" fo:padding-bottom="0.05cm"/>
  <style:text-properties fo:font-size="15pt"/>
 </style:style>
 <style:style style:name="Heading_20_2"
   style:display-name="Heading 2"
   style:family="paragraph"
   style:parent-style-name="Heading" style:default-outline-level="2">
  <style:text-properties fo:font-size="11.5pt"/>
 </style:style>
 <style:style style:name="Title"
   style:family="paragraph" style:parent-style-name="Standard">
  <style:paragraph-properties fo:margin-top="0.6cm" fo:margin-bottom="0.1cm"/>
  <style:text-properties fo:font-size="28pt" fo:font-weight="bold"
    fo:color="{BLUE}"/>
 </style:style>
 <style:style style:name="Subtitle"
   style:family="paragraph" style:parent-style-name="Standard">
  <style:paragraph-properties fo:margin-bottom="0.1cm"/>
  <style:text-properties fo:font-size="15pt" fo:color="#333333"/>
 </style:style>
 <style:style style:name="Rev" style:family="paragraph"
   style:parent-style-name="Standard">
  <style:paragraph-properties fo:margin-bottom="0.3cm"/>
  <style:text-properties fo:font-size="9.5pt" fo:color="#6b6b6b"/>
 </style:style>
 <style:style style:name="List_20_P"
   style:display-name="List paragraph"
   style:family="paragraph" style:parent-style-name="Text_20_body">
  <style:paragraph-properties fo:margin-bottom="0.08cm"/>
 </style:style>
 <style:style style:name="Note"
   style:family="paragraph" style:parent-style-name="Text_20_body">
  <style:paragraph-properties fo:padding="0.15cm"
    fo:background-color="#f3f6fa"
    fo:border-left="2pt solid {BLUE}" fo:margin-top="0.1cm"/>
  <style:text-properties fo:font-size="9pt" fo:color="#333333"/>
 </style:style>
 <style:style style:name="Caption"
   style:family="paragraph" style:parent-style-name="Standard">
  <style:paragraph-properties fo:margin-top="0.08cm"
    fo:margin-bottom="0.25cm" fo:keep-with-next="auto"/>
  <style:text-properties fo:font-size="8.5pt" fo:color="#444444"
    fo:font-style="italic"/>
 </style:style>
 <style:style style:name="Figure"
   style:family="paragraph" style:parent-style-name="Standard">
  <style:paragraph-properties fo:text-align="center"
    fo:margin-top="0.15cm" fo:keep-with-next="always"/>
 </style:style>
 <style:style style:name="TH" style:family="paragraph"
   style:parent-style-name="Standard">
  <style:text-properties fo:font-size="8.5pt" fo:font-weight="bold"
    fo:color="#ffffff"/>
 </style:style>
 <style:style style:name="TD" style:family="paragraph"
   style:parent-style-name="Standard">
  <style:text-properties fo:font-size="8.5pt"/>
 </style:style>
 <style:style style:name="Footer"
   style:family="paragraph" style:parent-style-name="Standard">
  <style:paragraph-properties fo:text-align="center"/>
  <style:text-properties fo:font-size="8pt" fo:color="#6b6b6b"/>
 </style:style>
 <style:style style:name="B"
   style:family="text"><style:text-properties
   fo:font-weight="bold"/></style:style>
 <text:list-style style:name="BulletList">
  <text:list-level-style-bullet text:level="1" text:bullet-char="•">
   <style:list-level-properties
     text:list-level-position-and-space-mode="label-alignment">
    <style:list-level-label-alignment
      text:label-followed-by="listtab"
      text:list-tab-stop-position="0.6cm"
      fo:text-indent="-0.4cm" fo:margin-left="0.6cm"/>
   </style:list-level-properties>
  </text:list-level-style-bullet>
 </text:list-style>
</office:styles>
<office:automatic-styles>
 <style:style style:name="PageBreak"
   style:family="paragraph" style:parent-style-name="Standard">
  <style:paragraph-properties fo:break-after="page"/>
 </style:style>
 <style:style style:name="H1Break" style:family="paragraph"
   style:parent-style-name="Heading_20_1">
  <style:paragraph-properties fo:break-before="page"/>
 </style:style>
 <style:style style:name="BreakBefore" style:family="paragraph"
   style:parent-style-name="Standard">
  <style:paragraph-properties fo:break-before="page" fo:margin-top="0cm"
    fo:margin-bottom="0cm" fo:line-height="1pt"/>
  <style:text-properties fo:font-size="1pt"/>
 </style:style>
 <style:style style:name="H2Break" style:family="paragraph"
   style:parent-style-name="Heading_20_2">
  <style:paragraph-properties fo:break-before="page"/>
 </style:style>
 <style:style style:name="H1Landscape" style:family="paragraph"
   style:parent-style-name="Heading_20_1"
   style:master-page-name="Landscape">
  <style:paragraph-properties fo:margin-top="0cm"/>
 </style:style>
 <style:style style:name="H1Portrait" style:family="paragraph"
   style:parent-style-name="Heading_20_1"
   style:master-page-name="Standard">
  <style:paragraph-properties fo:margin-top="0cm"/>
 </style:style>
 <style:style style:name="CellH" style:family="table-cell">
  <style:table-cell-properties fo:background-color="{BLUE}"
    fo:padding="0.07cm" fo:border="0.5pt solid #9aa9b9"/>
 </style:style>
 <style:style style:name="CellB" style:family="table-cell">
  <style:table-cell-properties fo:padding="0.07cm"
    fo:border="0.5pt solid #9aa9b9"/>
 </style:style>
 <style:style style:name="CellN" style:family="table-cell">
  <style:table-cell-properties fo:padding="0.1cm" fo:border="none"/>
 </style:style>
 <style:style style:name="fr1" style:family="graphic">
  <style:graphic-properties style:vertical-pos="top"
    style:vertical-rel="baseline"/>
 </style:style>
 <style:page-layout style:name="pm1">
  <style:page-layout-properties fo:page-width="21.59cm"
    fo:page-height="27.94cm" fo:margin-top="1.6cm"
    fo:margin-bottom="1.2cm" fo:margin-left="2.0cm" fo:margin-right="2.0cm"/>
  <style:footer-style><style:header-footer-properties
    fo:min-height="0.6cm" fo:margin-top="0.3cm"/></style:footer-style>
 </style:page-layout>
 <style:page-layout style:name="pm2">
  <style:page-layout-properties fo:page-width="27.94cm"
    fo:page-height="21.59cm" style:print-orientation="landscape"
    fo:margin-top="1.0cm" fo:margin-bottom="0.8cm"
    fo:margin-left="1.5cm" fo:margin-right="1.5cm"/>
  <style:footer-style><style:header-footer-properties
    fo:min-height="0.6cm" fo:margin-top="0.2cm"/></style:footer-style>
 </style:page-layout>
 {''.join(auto_styles)}
</office:automatic-styles>
<office:master-styles>
 <style:master-page style:name="Standard" style:page-layout-name="pm1">
  {FOOTER}
 </style:master-page>
 <style:master-page style:name="Landscape" style:page-layout-name="pm2">
  {FOOTER}
 </style:master-page>
</office:master-styles>'''

doc = (f'<?xml version="1.0" encoding="UTF-8"?>\n<office:document {NS} '
       f'office:version="1.3" '
       f'office:mimetype="application/vnd.oasis.opendocument.text">'
       f'<office:meta><dc:title>Power-5v-12v-24v board datasheet</dc:title>'
       f'<dc:language>en-US</dc:language></office:meta>'
       f'{styles}<office:body><office:text>{"".join(breaks(body))}</office:text>'
       f'</office:body></office:document>')
open(OUT, 'w', encoding='utf-8').write(doc)
print('wrote', OUT, len(doc) // 1024, 'KiB')
