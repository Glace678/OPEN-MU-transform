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
        self.send_walk_request = lib.SendWalkRequest
        self.send_walk_request.argtypes = [
            ct.c_int, ct.c_ubyte, ct.c_ubyte, ct.c_ubyte, ct.c_ubyte, ct.c_void_p, ct.c_uint,
        ]
        self.send_walk_request.restype = None
        self.send_save_key_configuration = lib.SendSaveKeyConfiguration
        self.send_save_key_configuration.argtypes = [ct.c_int, ct.c_void_p, ct.c_uint]
        self.send_save_key_configuration.restype = None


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
    data = bytearray()
    while len(data) < count:
        chunk = stream.recv(count - len(data))
        assert chunk, f"peer closed after {len(data)}/{count} bytes"
        data.extend(chunk)
    return bytes(data)


def oversized_c1_rejected_preserves_stream(bridge):
    disconnects = []
    with peer(bridge, lambda *_: None, disconnects.append) as (handle, stream):
        max_directions = bytes(index & 0xFF for index in range(249))
        bridge.send_walk_request(handle, 12, 34, 5, 6, max_directions, len(max_directions))
        boundary_frame = recv_exact(stream, 255)
        assert boundary_frame[:3] == b"\xc1\xff\xd4", boundary_frame[:6]
        assert boundary_frame[6:] == max_directions

        oversized_256 = bytes(250)
        oversized_306 = bytes(300)
        oversized_keys = bytes(260)
        bridge.send_walk_request(handle, 1, 2, 3, 4, oversized_256, len(oversized_256))
        bridge.send_walk_request(handle, 1, 2, 3, 4, oversized_306, len(oversized_306))
        bridge.send_save_key_configuration(handle, oversized_keys, len(oversized_keys))

        stream.settimeout(0.15)
        try:
            unexpected = stream.recv(1)
        except TimeoutError:
            unexpected = b""
        finally:
            stream.settimeout(TIMEOUT)
        assert unexpected == b"", f"oversized C1 emitted unexpected bytes: {unexpected!r}"

        valid_directions = b"\x12\x34\x56\x78"
        bridge.send_walk_request(handle, 99, 88, 4, 2, valid_directions, len(valid_directions))
        valid_c2 = b"\xc2\x00\x06xyz"
        bridge.send(handle, valid_c2, len(valid_c2))

        followup = recv_exact(stream, 10 + len(valid_c2))
        assert followup[:3] == b"\xc1\x0a\xd4", followup[:10]
        assert followup[3:6] == bytes([99, 88, (2 << 4) | 4]), followup[:10]
        assert followup[6:10] == valid_directions, followup[:10]
        assert followup[10:] == valid_c2, followup[10:]
        assert disconnects == [], disconnects


if __name__ == "__main__":
    bridge = Bridge(sys.argv[1])
    fragment_reassembly(bridge)
    callback_fence(bridge)
    local_send_failure_notifies_once(bridge)
    transport_send_failure_notifies_once(bridge)
    oversized_c1_rejected_preserves_stream(bridge)
    size = ordered_backpressure(bridge)
    elapsed = expired_connection(bridge)
    print(f"PASS: four frame kinds; callback fences; local/transport send failures notify once; "
          f"oversized C1 rejected cleanly; {size} ordered bytes; deadline {elapsed:.2f}s")
