#!/usr/bin/env python3
"""Lock every route to a native-field, checked-span, or explicitly payload-free contract."""
from pathlib import Path
import re

SOURCE = Path(__file__).resolve().parents[2] / "src/source/Network/Server"
ROUTE = re.compile(r"MU_PACKET_ROUTE\([^,]+,\s*[^,]+,\s*(\w+),\s*(\w+)\)")
CONTRACT = re.compile(r"MU_ROUTE_(NATIVE|FIELD|PREFIX|EXTRA|CHECKED|PAYLOAD_FREE)\(\s*(\w+)")
PAYLOAD_FREE = {
    "NotifyClosePersonalShop", "ReceivePartyLeave", "ReceiveCreateGuildInterface",
    "ReceiveCreateGuildMasterInterface", "ReceivePing", "ReceiveStorageExit", "ReceiveMixExit",
    "ReceiveProgressQuestListReady",
}


def main() -> None:
    """Require both directions, including currently feature-gated registrations."""
    routes = dict(ROUTE.findall((SOURCE / "PacketRoutes.def").read_text(encoding="utf-8")))
    records = CONTRACT.findall((SOURCE / "PacketRouteMinimums.def").read_text(encoding="utf-8"))
    contracts = {name: kind for kind, name in records}
    assert len(contracts) == len(records), "duplicate payload contract"
    assert routes.keys() == contracts.keys(), "route/payload contract mismatch"
    free = {name for name, kind in contracts.items() if kind == "PAYLOAD_FREE"}
    assert free == PAYLOAD_FREE, "payload-free exceptions need independent source review"
    for name, style in routes.items():
        if style in {"Bytes", "Secret", "Size", "SizeSecret"}:
            assert contracts[name] != "CHECKED", f"raw route lacks native contract: {name}"
    print(f"{len(routes)} routes: all raw entries have native contracts or reviewed payload-free bodies")


if __name__ == "__main__":
    main()
