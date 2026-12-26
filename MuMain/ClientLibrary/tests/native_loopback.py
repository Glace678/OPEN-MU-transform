"""Exercise the published native ABI on loopback, including callback lifetime, deadlines, and real backpressure."""

import ctypes as ct
import hashlib
import os
import socket
import struct
import sys
import threading
import time
from contextlib import contextmanager
from pathlib import Path

PACKET = ct.CFUNCTYPE(None, ct.c_int, ct.c_int, ct.c_void_p)
CLOSED = ct.CFUNCTYPE(None, ct.c_int)
TIMEOUT = 12


class Bridge:
    def __init__(self, path):
        lib = ct.CDLL(str(Path(path).resolve()))
        self.connect = lib.ConnectionManager_Connect
        self.connect.argtypes = [ct.c_wchar_p, ct.c_int, ct.c_ubyte, PACKET, CLOSED]
        self.connect.restype = ct.c_int
        self.start = lib.ConnectionManager_BeginReceive
        self.close = lib.ConnectionManager_Disconnect
        self.send = lib.ConnectionManager_Send
        for method in (self.start, self.close):
            method.argtypes = [ct.c_int]
            method.restype = None
        self.send.argtypes = [ct.c_int, ct.c_void_p, ct.c_int]
        self.send.restype = None
        self.send_ping = lib.SendPing
        self.send_ping.argtypes = [ct.c_int, ct.c_uint32, ct.c_uint16]
        self.send_ping.restype = None
        self.send_login = lib.ConnectionManager_SendLogin
        self.send_login.argtypes = [ct.c_int, ct.c_wchar_p, ct.c_wchar_p, ct.c_uint32, ct.c_void_p, ct.c_void_p]
        self.send_login.restype = None


@contextmanager
def listener(backlog=8):
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as server:
        server.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 65536)
        server.bind(("127.0.0.1", 0))
        server.listen(backlog)
        server.settimeout(TIMEOUT)
        yield server


@contextmanager
def peer(bridge, packet, closed):
    with listener() as server:
        callbacks = (PACKET(packet), CLOSED(closed))
        handle = bridge.connect("127.0.0.1", server.getsockname()[1], 0, *callbacks)
        assert handle > 0, handle
        stream, _ = server.accept()
        try:
            with stream:
                stream.settimeout(TIMEOUT)
                bridge.start(handle)
                yield handle, stream
        finally:
            bridge.close(handle)


def fragment_reassembly(bridge):
    frames = [b"\xc1\x06abcd", b"\xc2\x00\x07efgh", b"\xc3\x05ijk", b"\xc4\x00\x06lmn"]
    observed, disconnects = [], []
    packets_ready, ended = threading.Event(), threading.Event()

    def packet(handle, count, address):
        observed.append((handle, ct.string_at(address, count)))
        if len(observed) == len(frames):
            packets_ready.set()

    def closed(handle):
        disconnects.append(handle)
        ended.set()

    with peer(bridge, packet, closed) as (handle, stream):
        wire = b"".join(frames)
        for chunk in (wire[:1], wire[1:9], wire[9:10], wire[10:21], wire[21:]):
            stream.sendall(chunk)
            time.sleep(0.015)
        assert packets_ready.wait(TIMEOUT), observed
        stream.shutdown(socket.SHUT_RDWR)
        assert ended.wait(TIMEOUT), disconnects
        assert observed == [(handle, frame) for frame in frames]
        assert disconnects == [handle]


def callback_fence(bridge):
    entered, release, returned = threading.Event(), threading.Event(), threading.Event()
    reentrant, counts, disconnects = [], [], []

    def packet(handle, size, _):
        counts.append(size)
        bridge.close(handle)
        reentrant.append(handle)
        entered.set()
        release.wait(TIMEOUT)

    def join_close(handle):
        bridge.close(handle)
        returned.set()

    with peer(bridge, packet, disconnects.append) as (handle, stream):
        stream.sendall(b"\xc1\x03A\xc1\x03B")
        assert entered.wait(TIMEOUT), "in-callback disconnect did not return"
        workers = [threading.Thread(target=join_close, args=(handle,)) for _ in range(3)]
        for worker in workers:
            worker.start()
        try:
            assert not returned.wait(0.15), "another close returned before the native callback drained"
        finally:
            release.set()
        for worker in workers:
            worker.join(TIMEOUT)
            assert not worker.is_alive()
        assert counts == [3] and reentrant == [handle] and disconnects == []



def local_send_failure_notifies_once(bridge):
    # Exercise only the local ABI argument guard. No malformed bytes are sent to a peer.
    callbacks, entered, release, returned = [], threading.Event(), threading.Event(), threading.Event()

    def closed(handle):
        callbacks.append(handle)
        bridge.close(handle)  # Reentrant close must not remove the callback's fence early.
        entered.set()
        release.wait(TIMEOUT)

    with peer(bridge, lambda *_: None, closed) as (handle, _):
        failing_send = threading.Thread(target=bridge.send, args=(handle, None, 0))
        failing_send.start()
        assert entered.wait(TIMEOUT), "local send failure did not notify native disconnect"
        closer = threading.Thread(target=lambda: (bridge.close(handle), returned.set()))
        closer.start()
        try:
            assert not returned.wait(0.15), "close returned before the disconnect callback drained"
        finally:
            release.set()
        for worker in (failing_send, closer):
            worker.join(TIMEOUT)
            assert not worker.is_alive()
        assert returned.is_set(), "concurrent close did not complete"
        bridge.send(handle, None, 0)
        bridge.close(handle)
        assert callbacks == [handle], callbacks


def transport_send_failure_notifies_once(bridge):
    # Receiving has not started: failure must be observed by the send path, not its receive-loop finally.
    ended, disconnects = threading.Event(), []
    with listener() as server:
        def closed(handle):
            disconnects.append(handle)
            ended.set()
        callbacks = (PACKET(lambda *_: None), CLOSED(closed))
        handle = bridge.connect("127.0.0.1", server.getsockname()[1], 0, *callbacks)
        assert handle > 0
        stream, _ = server.accept()
        stream.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
        stream.close()  # Standard local transport-fault injection; no external host or protocol handler.
        try:
            frame = b"\xc2\x04\x00" + bytes(1021)
            for _ in range(100):
                bridge.send(handle, frame, len(frame))
                if ended.wait(0.05):
                    break
            assert ended.wait(1), "transport send failure did not notify native disconnect"
            bridge.start(handle)
            bridge.close(handle)
            assert disconnects == [handle], disconnects
        finally:
            bridge.close(handle)

def ordered_backpressure(bridge):
    started, finished = threading.Event(), threading.Event()
    expected = hashlib.sha256()
    received = hashlib.sha256()
    count, frame_size = 1024, 16384

    def send(handle):
        for index in range(count):
            body = index.to_bytes(4, "big") + bytes(frame_size - 7)
            frame = b"\xc2" + frame_size.to_bytes(2, "big") + body
            bridge.send(handle, frame, len(frame))
            expected.update(frame)
            started.set()
        finished.set()

    with peer(bridge, lambda *_: None, lambda *_: None) as (handle, stream):
        sender = threading.Thread(target=send, args=(handle,))
        sender.start()
        assert started.wait(TIMEOUT)
        assert not finished.wait(0.15), "socket did not apply backpressure"
        remaining = count * frame_size
        while remaining:
            block = stream.recv(min(remaining, 65536))
            assert block, remaining
            remaining -= len(block)
            received.update(block)
        sender.join(TIMEOUT)
        assert finished.is_set() and expected.digest() == received.digest()
    return count * frame_size


def owned_socket_count():
    count = 0
    for item in Path("/proc/self/fd").iterdir():
        try:
            count += os.readlink(item).startswith("socket:[")
        except FileNotFoundError:
            pass
    return count


def expired_connection(bridge):
    # Linux: a deliberately tiny, private listener accept queue lets a normal TCP connect time out
    # without routing to any outside host. Two successful connections fill this particular listener.
    with listener(backlog=1) as server:
        endpoint = server.getsockname()
        using = []
        try:
            for _ in range(2):
                using.append(socket.create_connection(endpoint, timeout=1))
            callbacks = (PACKET(lambda *_: None), CLOSED(lambda *_: None))
            before = owned_socket_count()
            start = time.monotonic()
            handle = bridge.connect("127.0.0.1", endpoint[1], 0, *callbacks)
            elapsed = time.monotonic() - start
            assert handle == -1 and 4.0 <= elapsed < 9.0, (handle, elapsed)
            assert owned_socket_count() == before, "expired connect retained a socket descriptor"
        finally:
            for connection in using:
                connection.close()
    return elapsed


def recv_exact(stream, count):
    chunks = bytearray()
    while len(chunks) < count:
        block = stream.recv(count - len(chunks))
        assert block, f"unexpected EOF after {len(chunks)} of {count} bytes"
        chunks.extend(block)
    return bytes(chunks)


def zero_padded_typed_sends(bridge):
    taint_frame = b"\xc2\x10\x00" + (b"\xa5" * 4093)
    with peer(bridge, lambda *_: None, lambda *_: None) as (handle, stream):
        for _ in range(8):
            bridge.send(handle, taint_frame, len(taint_frame))
            assert recv_exact(stream, len(taint_frame)) == taint_frame

    expected_ping = b"\xc3\x0c\x0e\x00" + struct.pack("<IH", 0x11223344, 0x5566) + b"\x00\x00"
    version = b"10404"
    serial = b"0123456789abcdef"

    with peer(bridge, lambda *_: None, lambda *_: None) as (handle, stream):
        bridge.send_ping(handle, 0x11223344, 0x5566)
        ping_wire = recv_exact(stream, len(expected_ping))
        assert ping_wire == expected_ping, f"Ping leaked non-zero padding: {ping_wire.hex()}"

        bridge.send_login(handle, "alice", "secret", 0x01020304, version, serial)
        login_wire = recv_exact(stream, 60)
        assert login_wire[:4] == b"\xc3\x3c\xf1\x01", login_wire[:4].hex()
        assert login_wire[34:38] == struct.pack(">I", 0x01020304), login_wire[34:38].hex()
        assert login_wire[38:43] == version, login_wire[38:43]
        assert login_wire[43:59] == serial, login_wire[43:59]
        assert login_wire[59:60] == b"\x00", f"Login leaked non-zero tail byte: {login_wire[59:60].hex()}"


if __name__ == "__main__":
    bridge = Bridge(sys.argv[1])
    fragment_reassembly(bridge)
    callback_fence(bridge)
    local_send_failure_notifies_once(bridge)
    transport_send_failure_notifies_once(bridge)
    size = ordered_backpressure(bridge)
    elapsed = expired_connection(bridge)
    zero_padded_typed_sends(bridge)
    print(f"PASS: four frame kinds; callback fences; local/transport send failures notify once; "
          f"{size} ordered bytes; deadline {elapsed:.2f}s; zero-padded typed sends")
