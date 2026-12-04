"""Fail on an existing Season 6 XML packet or literal WSclient dispatch claiming the Chronicle code."""
from pathlib import Path
import re
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[3]
packet_dir = ROOT / "OpenMU/src/Network/Packets"
code = 0xED
count = 0
for path in sorted(packet_dir.rglob("*.xml")):
    root = ET.parse(path).getroot()
    for packet in root.findall(".//{*}Packet"):
        raw = packet.findtext("{*}Code")
        if not raw:
            continue
        count += 1
        if int(raw, 16) == code:
            raise SystemExit(f"{path}: existing {packet.findtext('{*}Name')} uses {raw}")

ws = (ROOT / "MuMain/src/source/Network/Server/WSclient.cpp").read_text(encoding="utf-8-sig")
if re.search(r"\bcase\s+(?:0x0*ed|237)\s*:", ws, re.I):
    raise SystemExit("literal Chronicle opcode already dispatched in WSclient")
if ws.count("case Network::Chronicle::Code:") != 1:
    raise SystemExit("expected exactly one Chronicle dispatch")
for p in sorted((ROOT / "OpenMU/src/GameServer/MessageHandler").rglob("*.cs")):
    if re.search(r"\bKey\s*=>\s*(?:0x0*ed|237)\b",p.read_text(encoding="utf-8-sig"),re.I):
        raise SystemExit(f"{p}: duplicate server request handler")
# All native visible labels must exist in every locale; the director isn't a command listing.
locales = sorted((ROOT / "MuMain/src/Localization").glob("Chronicle.*.resx"))
assert len(locales) == 15, "Expected 15 chart localization files"
translations = [{node.attrib["name"]: node.findtext("value", "").strip() for node in ET.parse(p).getroot().findall("data")} for p in locales]
assert len(translations[0]) >= 60 and all(set(x) == set(translations[0]) and all(x.values()) for x in translations)
for values in translations:
    assert not any(re.search(r"/story|^start (family|party|realm)|^companion (escort|hold)", v, re.I) for v in values.values())
print(f"Validated {len(locales)} locale files with {len(translations[0])} non-command labels each.")
print(f"Scanned {count} XML packet declarations, all WSclient dispatch and server handler literals; Chronicle 0xED is isolated.")
