#!/usr/bin/env python3
"""Turns the farmhouse of the approved mockup into pictures for the firmware.

Runs the mockup's own drawing code in headless Chrome and writes core/assets/house.cpp.
Usage: python3 tools/export_house.py
"""
import base64
import pathlib
import re
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
MOCKUP = ROOT / "docs/superpowers/specs/assets/home-screen-v2.html"
CHROME = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
W, H, GROUND_X, GROUND_Y, SCALE = 144, 112, 72, 84, 1.12
# name, sun height, night (0 or 1), weather
SHOTS = [("Day", 0.5, 0, "clear"), ("Night", -0.4, 1, "clear"),
         ("SnowDay", 0.5, 0, "snow"), ("SnowNight", -0.4, 1, "snow")]


def drawing_code() -> str:
    page = MOCKUP.read_text(encoding="utf-8")
    code = page[page.index("const lerp="):page.index("function txt(")]
    code, removed = re.subn(r"^.*T\*\.11.*$", "", code, flags=re.M)  # the scene draws the smoke
    assert removed == 1, "smoke line not found in the mockup"
    return "const TAU=Math.PI*2;\n" + code


def render() -> list[bytes]:
    calls = "".join(
        f"shot({height},{night},'{weather}');" for _, height, night, weather in SHOTS)
    page = f"""<!DOCTYPE html><body><script>{drawing_code()}
      function shot(e,night,kind){{
        const v=document.createElement('canvas');v.width={W};v.height={H};
        const c=v.getContext('2d');
        house(c,{GROUND_X},{GROUND_Y},{SCALE},night,kind==='snow',0,palette(e,kind)[6]);
        const d=c.getImageData(0,0,{W},{H}).data;let s='';for(const b of d)s+=String.fromCharCode(b);
        const p=document.createElement('p');p.textContent='PX'+btoa(s)+'XP';document.body.append(p);
      }}{calls}</script></body>"""
    with tempfile.TemporaryDirectory() as folder:
        file = pathlib.Path(folder) / "house.html"
        file.write_text(page, encoding="utf-8")
        dom = subprocess.run(
            [CHROME, "--headless=new", f"--user-data-dir={folder}/profile", "--dump-dom", file.as_uri()],
            capture_output=True, text=True, timeout=60, check=True).stdout
    shots = [base64.b64decode(s) for s in re.findall(r"<p>PX([^<]+)XP</p>", dom)]
    assert len(shots) == len(SHOTS) and all(len(s) == W * H * 4 for s in shots), "Chrome drew nothing"
    return shots


def array(kind: str, name: str, values: list[int], digits: int) -> str:
    rows = [",".join(f"0x{v:0{digits}x}" for v in values[i:i + 24]) for i in range(0, len(values), 24)]
    return f"const {kind} {name}[] = {{\n" + ",\n".join(rows) + "};\n"


def main() -> None:
    out = ["// Made by tools/export_house.py from the approved mockup. Do not edit.\n",
           '#include "house.h"\n\nnamespace {\n']
    for (name, *_), px in zip(SHOTS, render()):
        color = [(px[i] >> 3) << 11 | (px[i + 1] >> 2) << 5 | px[i + 2] >> 3 for i in range(0, len(px), 4)]
        out.append(array("uint16_t", f"k{name}Color", color, 4))
        out.append(array("uint8_t", f"k{name}Alpha", list(px[3::4]), 2))
    out.append("}  // namespace\n\n")
    out += [f"const Sprite kHouse{n} = {{k{n}Color, k{n}Alpha, {W}, {H}}};\n" for n, *_ in SHOTS]
    (ROOT / "core/assets/house.cpp").write_text("".join(out), encoding="utf-8")


if __name__ == "__main__":
    main()
