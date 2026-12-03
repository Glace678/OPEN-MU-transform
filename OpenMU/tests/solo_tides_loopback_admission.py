#!/usr/bin/env python3
"""Bounded, unauthenticated loopback admission smoke test for an isolated OpenMU demo.

Starts no service and sends no requests. Run against a local disposable -demo -solo
server: the initial game-server greeting proves the application accepted each socket.
This does not log in, spawn players, exercise fights, or certify production capacity.
"""

import argparse
import concurrent.futures
import json
import select
import socket
import time


def greeting(port):
    conn = socket.create_connection(("127.0.0.1", port), timeout=8)
    try:
        data = b""
        while len(data) < 12:
            part = conn.recv(12 - len(data))
            if not part:
                break
            data += part
        if len(data) != 12 or data[:5] != bytes((0xC1, 12, 0xF1, 0, 1)):
            raise RuntimeError("The local server did not return the expected S6 login greeting.")
        return conn
    except BaseException:
        conn.close()
        raise


def remaining_connections(sockets):
    ready, _, _ = select.select(sockets, [], [], 0)
    closed = sum(not sock.recv(1, socket.MSG_PEEK) for sock in ready)
    return len(sockets) - closed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=55901)
    parser.add_argument("--count", type=int, choices=range(1, 501), metavar="1-500", default=500)
    parser.add_argument("--hold", type=float, default=6.0)
    args = parser.parse_args()
    if not 1 <= args.port <= 65535 or not 1 <= args.hold <= 20:
        parser.error("Port and hold must be bounded.")
    stages = sorted({1, args.count, *(n for n in (100, 250) if n <= args.count)})
    sockets = []
    try:
        with concurrent.futures.ThreadPoolExecutor(max_workers=16) as pool:
            for milestone in stages:
                start = time.monotonic()
                futures = [pool.submit(greeting, args.port) for _ in range(len(sockets), milestone)]
                error = None
                for future in concurrent.futures.as_completed(futures):
                    try:
                        sockets.append(future.result())
                    except Exception as exc:
                        error = exc
                if error is not None:
                    raise error
                alive = remaining_connections(sockets)
                print(json.dumps({"greetings": len(sockets), "still_connected": alive,
                                  "phase_seconds": round(time.monotonic() - start, 3)}), flush=True)
                if alive != milestone:
                    raise RuntimeError("An accepted socket was closed before the next stage.")
        time.sleep(args.hold)
        alive = remaining_connections(sockets)
        print(json.dumps({"held_seconds": args.hold, "still_connected": alive}), flush=True)
        if alive != args.count:
            raise RuntimeError("Not all accepted sockets survived the hold.")
    finally:
        for conn in sockets:
            conn.close()


if __name__ == "__main__":
    main()
