#!/usr/bin/env python3
"""Run the owned, disposable 127.0.0.1 Solo Tides protocol fixture; no real credentials."""

import argparse
import os
from pathlib import Path
import re
import secrets
import subprocess
import tempfile
import time


def read(log):
    return log.read_text(encoding="utf-8", errors="replace")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--count", type=int, default=10, choices=range(1, 501), metavar="1..500")
    count = parser.parse_args().count
    here = Path(__file__).resolve().parent
    runtime = Path("bin/Release/net10.0")
    realm_exe = here / "Realm" / runtime / "SoloTidesLoopbackRealm.dll"
    client_exe = here / "Client" / runtime / "SoloTidesLoopbackClient.dll"
    if not realm_exe.is_file() or not client_exe.is_file():
        parser.error("Build both test projects in Release first (see OpenMU/docs/SoloTidesLoopbackAdmission.md).")

    env = dict(os.environ, OPENMU_BIND_ADDRESS="127.0.0.1", MU_ISOLATED_FIXTURE_PASSWORD=secrets.token_hex(5))
    with tempfile.TemporaryDirectory(prefix="solo-tides-loopback-") as directory:
        server_log = Path(directory) / "realm.log"
        client_log = Path(directory) / "client.log"
        with server_log.open("wb") as output:
            realm = subprocess.Popen(["dotnet", str(realm_exe), str(count)], env=env, stdout=output,
                                     stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 90
            while "SOLO_TIDES_LOCAL_REALM_READY" not in read(server_log):
                if realm.poll() is not None or time.monotonic() > deadline:
                    raise RuntimeError("The disposable realm did not come up (is local port 55902 busy?).")
                time.sleep(0.1)

            with client_log.open("wb") as output:
                client = subprocess.run(["dotnet", str(client_exe), str(count)], env=env, stdout=output,
                                        stderr=subprocess.STDOUT, timeout=450, check=False)
            if client.returncode:
                raise RuntimeError(f"Fixture client exited {client.returncode}.")

            if realm.wait(timeout=45) != 0:
                raise RuntimeError("Fixture realm shut down unsuccessfully.")

            server = read(server_log)
            client = read(client_log)
            joined = re.search(rf"^SOLO_TIDES_ACTIVE_CLIENTS {count} joinMs=(\d+)$", client, re.M)
            held = re.search(rf"^SOLO_TIDES_HELD_CLIENTS {count} holdMs=(\d+)$", client, re.M)
            roster = re.search(rf"^SOLO_TIDES_ACTUAL_MAP_ROSTER entered={count} largestMap={count} admitted={count}$",
                               server, re.M)
            sampled = re.search(rf"^SOLO_TIDES_MAP_ROSTER_HELD fullMap={count} sampledHoldMs=(\d+)$", server, re.M)
            drained = re.search(r"^SOLO_TIDES_REALM_DRAINED drainMs=(\d+)$", server, re.M)
            expected_millis = 35_000 if count >= 100 else 7_000
            if not (joined and held and roster and sampled and drained and int(held[1]) >= expected_millis
                    and int(sampled[1]) >= expected_millis - 500):
                raise RuntimeError("The full roster did not stay connected on the same map for the requested hold.")
            print(joined[0])
            print(roster[0])
            print(held[0])
            print(sampled[0])
            print(drained[0])
        except Exception:
            for log in (server_log, client_log):
                if log.exists():
                    print(f"{log.name} last 12 lines:")
                    print("\n".join(read(log).splitlines()[-12:]))
            raise
        finally:
            if realm.poll() is None:
                realm.terminate()
                try:
                    realm.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    realm.kill()
                    realm.wait()


if __name__ == "__main__":
    main()
