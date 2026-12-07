"""Drive the real offscreen native client using disposable solid color diagnostic skins."""
import argparse
import base64
import os
from pathlib import Path
import struct
import subprocess
import tempfile

# An original uniform 8x8 JPEG made for this fixture, not a game asset.
JPEG = base64.b64decode(
    "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAMCAgMCAgMDAwMEAwMEBQgFBQQEBQoHBwYIDAoMDAsKCwsNDhIQDQ4RDgsLEBYQERMUFRUV"
    "DA8XGBYUGBIUFRT/2wBDAQMEBAUEBQkFBQkUDQsNFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQU"
    "FBT/wAARCAAIAAgDAREAAhEBAxEB/8QAFAABAAAAAAAAAAAAAAAAAAAACP/EABQQAQAAAAAAAAAAAAAAAAAAAAD/xAAUAQEAAAAAAAAA"
    "AAAAAAAAAAAG/8QAFBEBAAAAAAAAAAAAAAAAAAAAAP/aAAwDAQACEQMRAD8AGhgPv//Z"
)
TGA = """newui_msgbox_top newui_msgbox_middle newui_msgbox_bottom newui_Message_Line newui_Message_03
newui_button_ok newui_button_cancel newui_button_close newui_btn_empty newui_btn_empty_small newui_btn_empty_big
newui_btn_empty_very_small newui_DuelWindow""".split()
JPG = "newui_msgbox_back newui_separate_line newui_Bar_switch01 newui_Bar_switch02".split()


def tga(path, rgb, w=256, h=128):
    path.write_bytes(bytes(16) + struct.pack("<hhBB", w, h, 32, 0) + bytes(rgb[::-1] + (255,)) * w * h)


def check(exe, w, h):
    with tempfile.TemporaryDirectory(prefix="mu-dialog-gl-") as name:
        work = Path(name)
        data = work / "Data" / "Interface"
        data.mkdir(parents=True)
        for stem in TGA:
            tga(data / (stem + ".OZT"), (215, 30, 35))
        for stem in JPG:
            (data / (stem + ".OZJ")).write_bytes(bytes(24) + JPEG)
        tga(work / "LegacyButton.OZT", (24, 215, 30), 64, 16)
        tga(work / "Scratch.OZT", (0, 0, 0), 256, 64)
        config = work / "config.ini"
        config.write_text(f"[Window]\nWindowed=1\nWidth={w}\nHeight={h}\n[UI]\nLocale=en\n", encoding="ascii")
        env = dict(os.environ, MU_CONFIG_FILE=str(config), MU_OPTIONS_RENDER_PROOF="1", MU_MODAL_FRAME_PROOF="1",
                   SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy", LIBGL_ALWAYS_SOFTWARE="1", LP_NUM_THREADS="2")
        run = subprocess.run([exe], cwd=work, env=env, text=True, capture_output=True, timeout=90)
        if run.returncode or "both focus owners cleared" not in run.stdout:
            raise RuntimeError(f"{w}x{h}: exit={run.returncode}\n{run.stdout[-900:]}\n{run.stderr[-1800:]}")
        print(run.stdout.strip())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path)
    exe = str(parser.parse_args().client.resolve(strict=True))
    for w, h in ((800, 600), (1920, 1080), (2560, 1440), (3440, 1440)):
        check(exe, w, h)
