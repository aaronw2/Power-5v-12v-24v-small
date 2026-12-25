#!/usr/bin/env python3
"""Build Power-5v-12v-24v-small_Datasheet.pdf from the Markdown beside it.

    python3 make_pdf.py

Needs pandoc and Chromium. The pages are A4; each schematic sheet in
Appendix A gets a landscape page of its own. Nothing is written here
except the PDF: the page is made in a temporary folder.
"""
import os
import re
import shutil
import subprocess
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
NAME = "Power-5v-12v-24v-small_Datasheet"

CSS = """
@page { size: A4; margin: 15mm 15mm 16mm 15mm; }
@page landscape { size: A4 landscape; margin: 9mm 10mm; }
body { font-family: "Noto Sans", "Open Sans", "DejaVu Sans", sans-serif;
       font-size: 9.5pt; line-height: 1.45; color: #1f2328; margin: 0; }
h1 { font-size: 20pt; margin: 0 0 1.5mm; }
h1 + p { color: #3e6c8f; margin-top: 0; }
h2 { font-size: 14pt; border-bottom: 1px solid #d0d7de; padding-bottom: 1mm;
     margin: 7mm 0 3mm; break-after: avoid; }
h3 { font-size: 11pt; margin: 5mm 0 2mm; break-after: avoid; }
p, li { orphans: 3; widows: 3; }
ul, ol { padding-left: 6mm; }
table { border-collapse: collapse; width: 100%; margin: 2mm 0 3mm;
        font-size: 8.5pt; }
th, td { border: 1px solid #d0d7de; padding: 3px 6px; text-align: left;
         vertical-align: top; }
th { background: #f6f8fa; }
tr { break-inside: avoid; }
pre { background: #f6f8fa; padding: 3mm; border-radius: 4px;
      font-size: 8pt; line-height: 1.3; break-inside: avoid; }
code { font-family: "DejaVu Sans Mono", monospace; font-size: 8.5pt; }
p:has(> img) { break-inside: avoid; margin: 2mm 0 1mm; }
p > img { display: block; max-width: 100%; max-height: 110mm;
          margin: 0 auto; }
img[src$="top.png"], img[src$="bottom.png"] { max-height: 140mm; }
img[src*="images/layer"] { max-height: 205mm; }
img[src$="sch-r402.png"] { width: 75%; }
img[src$="sch-u302.png"] { width: 62%; }
img[src$="sch-serial.png"] { width: 72%; }
p > em:only-child { color: #57606a; font-size: 8.5pt; }
.keep { break-inside: avoid; }
.sheet { page: landscape; break-before: page; }
.sheet h2 { margin-top: 0; }
.sheet h3 { margin: 0 0 2mm; }
.sheet img { width: 100%; max-height: 172mm; object-fit: contain; }
.sheet.first img { max-height: 150mm; }
"""


def main():
    src = os.path.join(HERE, NAME + ".md")
    body = subprocess.run(["pandoc", "-f", "gfm", "-t", "html5", "--wrap=none", src],
                          check=True, capture_output=True,
                          text=True).stdout
    # Each schematic sheet: its heading and picture on a landscape page.
    # The appendix heading and its first line go on the first of them.
    body, n = re.subn(
        r'(<h3[^>]*>Sheet\s+\d\s+of\s+\d.*?</h3>\s*<p><img src="images/sch-\d\.svg"'
        r'[^>]*/?></p>)', r'<section class="sheet">\1</section>', body,
        flags=re.S)
    assert n == 6, "expected 6 schematic sheets, found %d" % n
    body, n = re.subn(
        r'(<h2[^>]*>Appendix\s+A.*?</h2>\s*<p>.*?</p>\s*)<section class="sheet">',
        r'<section class="sheet first">\1', body, count=1, flags=re.S)
    assert n == 1, "Appendix A heading not found"
    # Keep a picture on the same page as the short line that introduces it
    # ("Layer 2, In1.Cu, ground:") and as the caption in italics below it.
    img = r'<p><img [^>]*/?></p>'
    body = re.sub(r'(<p>[^<]{1,80}:</p>\s*' + img + r')',
                  r'<div class="keep">\1</div>', body)
    body = re.sub(r'(?<!<div class="keep">)(' + img +
                  r'(?:\s*' + img + r')*\s*<p><em>(?:(?!</p>).)*</em></p>)',
                  r'<div class="keep">\1</div>', body, flags=re.S)
    # The same for a short table ("It also watches two temperatures:").
    body = re.sub(r'<p>[^<]{1,80}:</p>\s*<table>(?:(?!</table>).)*</table>',
                  lambda m: ('<div class="keep">' + m.group(0) + '</div>'
                             if m.group(0).count('<tr') <= 12 else m.group(0)),
                  body, flags=re.S)
    title = re.sub("<[^>]+>", "", re.search(r"<h1[^>]*>(.*?)</h1>",
                                            body, re.S).group(1))
    base = "file://" + HERE + "/"
    page = ("<!DOCTYPE html><html><head><meta charset='utf-8'>"
            f"<base href='{base}'><title>{title}</title>"
            f"<style>{CSS}</style></head><body>{body}</body></html>")
    tmp = tempfile.mkdtemp()
    try:
        html = os.path.join(tmp, "datasheet.html")
        with open(html, "w", encoding="utf-8") as f:
            f.write(page)
        pdf = os.path.join(tmp, NAME + ".pdf")
        subprocess.run(
            ["chromium", "--headless=new", "--disable-gpu",
             "--no-first-run", "--no-default-browser-check",
             "--user-data-dir=" + os.path.join(tmp, "profile"),
             "--no-pdf-header-footer", "--virtual-time-budget=20000",
             "--print-to-pdf=" + pdf, "file://" + html],
            check=True, capture_output=True, timeout=300)
        shutil.copyfile(pdf, os.path.join(HERE, NAME + ".pdf"))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("wrote", os.path.join(HERE, NAME + ".pdf"))


if __name__ == "__main__":
    main()
