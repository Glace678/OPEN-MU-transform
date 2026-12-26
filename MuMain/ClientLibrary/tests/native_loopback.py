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
        self.lib = lib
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


def send_failure_while_receive_blocked_does_not_deadlock(bridge):
    # Simulate a full IncomingPacketQueue (1,024 packets): the receive callback blocks while
    # holding _callbackGate, and the draining thread triggers a failed ConnectionManager_Send.
    receive_blocked = threading.Event()
    unblock_receive = threading.Event()
    disconnected = threading.Event()
    disconnects = []

    def packet(handle, size, _):
        receive_blocked.set()
        unblock_receive.wait(TIMEOUT)

    def closed(handle):
        disconnects.append(handle)
        disconnected.set()

    with peer(bridge, packet, closed) as (handle, stream):
        stream.sendall(b"\xc1\x03A")
        assert receive_blocked.wait(TIMEOUT), "receive callback did not enter"
        send_done = threading.Event()

        def trigger_send_failure():
            bridge.send(handle, None, 0)
            send_done.set()

        caller = threading.Thread(target=trigger_send_failure)
        caller.start()
        try:
            assert send_done.wait(2.0), "DisconnectAfterFailure deadlocked on _callbackGate"
        finally:
            unblock_receive.set()
        caller.join(TIMEOUT)
        assert not caller.is_alive()
        assert disconnected.wait(TIMEOUT), "background disconnect notification did not fire"
        bridge.close(handle)
        assert disconnects == [handle], disconnects


def recv_exact(stream, size):
    received = bytearray()
    while len(received) < size:
        chunk = stream.recv(size - len(received))
        if not chunk:
            raise ConnectionError(f"peer closed after {len(received)} of {size} bytes")
        received.extend(chunk)
    return bytes(received)


def _normalize_endpoint(addr):
    if not isinstance(addr, tuple) or len(addr) < 2 or not isinstance(addr[0], str):
        return None
    host = addr[0]
    if host.startswith("::ffff:"):
        host = host[7:]
    return (host, addr[1])


def _probe_socket_nodelay(fd, client_addr, server_addr):
    with socket.fromfd(fd, socket.AF_INET6, socket.SOCK_STREAM) as dup:
        local = _normalize_endpoint(dup.getsockname())
        remote = _normalize_endpoint(dup.getpeername())
        if local == client_addr and remote == server_addr:
            return dup.getsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY)
    return None


def read_client_tcp_nodelay(stream):
    client_addr = stream.getpeername()
    server_addr = stream.getsockname()
    server_fd = stream.fileno()
    for item in Path("/proc/self/fd").iterdir():
        try:
            fd = int(item.name)
            if fd == server_fd or not os.readlink(item).startswith("socket:["):
                continue
            nodelay = _probe_socket_nodelay(fd, client_addr, server_addr)
            if nodelay is not None:
                return nodelay
        except OSError:
            continue
    raise RuntimeError(f"client socket for {client_addr} -> {server_addr} not found")


def percentile(sorted_values, ratio):
    index = min(len(sorted_values) - 1, max(0, int(round((len(sorted_values) - 1) * ratio))))
    return sorted_values[index]


def measure_small_packet_latency(bridge, iterations=30):
    frame_a = b"\xc1\x06ping"
    frame_b = b"\xc1\x06pong"
    reply = b"\xc1\x06echo"
    first_received = threading.Event()
    reply_received = threading.Event()
    server_error = []

    def packet(_handle, count, address):
        if ct.string_at(address, count) == reply:
            reply_received.set()

    def serve(stream):
        try:
            for _ in range(iterations + 1):
                recv_exact(stream, len(frame_a))
                first_received.set()
                recv_exact(stream, len(frame_b))
                stream.sendall(reply)
        except Exception as exc:  # pragma: no cover - surfaced to main thread
            server_error.append(exc)

    with peer(bridge, packet, lambda *_: None) as (handle, stream):
        nodelay = read_client_tcp_nodelay(stream)
        stream.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        worker = threading.Thread(target=serve, args=(stream,))
        worker.start()
        samples_ms = []
        try:
            for step in range(iterations + 1):
                first_received.clear()
                reply_received.clear()
                start_ns = time.perf_counter_ns()
                bridge.send(handle, frame_a, len(frame_a))
                assert first_received.wait(TIMEOUT), "server did not receive first small frame"
                bridge.send(handle, frame_b, len(frame_b))
                assert reply_received.wait(TIMEOUT), "client did not receive echoed frame"
                elapsed_ms = (time.perf_counter_ns() - start_ns) / 1_000_000.0
                if step > 0:
                    samples_ms.append(elapsed_ms)
        finally:
            worker.join(TIMEOUT)
        assert not worker.is_alive() and not server_error, server_error

    samples_ms.sort()
    return (
        nodelay,
        percentile(samples_ms, 0.50),
        percentile(samples_ms, 0.95),
        percentile(samples_ms, 0.99),
    )


def tcp_nodelay_and_latency(bridge, iterations=30):
    nodelay, p50_ms, p95_ms, p99_ms = measure_small_packet_latency(bridge, iterations=iterations)
    assert nodelay != 0, f"expected TCP_NODELAY enabled on client socket, got {nodelay}"
    return nodelay, p50_ms, p95_ms, p99_ms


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


def recv_framed_packet(stream):
    header = bytearray()
    while len(header) < 2:
        chunk = stream.recv(2 - len(header))
        assert chunk, "unexpected EOF reading packet header"
        header.extend(chunk)
    if header[0] in (0xC1, 0xC3):
        size = header[1]
    else:
        third = stream.recv(1)
        assert third, "unexpected EOF reading extended header"
        header.extend(third)
        size = (header[1] << 8) | header[2]
    while len(header) < size:
        chunk = stream.recv(size - len(header))
        assert chunk, "unexpected EOF reading packet payload"
        header.extend(chunk)
    return bytes(header)


def typed_exports_wire_format(bridge):
    lib = bridge.lib
    send_keep_alive = lib.SendKeepAlive
    send_keep_alive.argtypes = [ct.c_int]
    send_checksum = lib.SendChecksumResponse
    send_checksum.argtypes = [ct.c_int, ct.c_uint32]
    send_ping = lib.SendPing
    send_ping.argtypes = [ct.c_int, ct.c_uint32, ct.c_uint16]
    send_walk = lib.SendWalkRequest
    send_walk.argtypes = [ct.c_int, ct.c_ubyte, ct.c_ubyte, ct.c_ubyte, ct.c_ubyte, ct.c_void_p, ct.c_uint32]
    send_login = lib.ConnectionManager_SendLogin
    send_login.argtypes = [ct.c_int, ct.c_wchar_p, ct.c_wchar_p, ct.c_uint32, ct.c_void_p, ct.c_void_p]
    send_auth_ext = lib.ConnectionManager_SendAuthenticateExt
    send_auth_ext.argtypes = [ct.c_int, ct.c_uint16, ct.c_uint32]
    send_chat_ext = lib.ConnectionManager_SendChatMessageExt
    send_chat_ext.argtypes = [ct.c_int, ct.c_ubyte, ct.c_wchar_p]

    with peer(bridge, lambda *_: None, lambda *_: None) as (handle, stream):
        send_keep_alive(handle)
        keep_alive = recv_framed_packet(stream)
        assert len(keep_alive) == 3 and keep_alive[0] == 0xC1, keep_alive.hex()

        send_checksum(handle, 0x12345678)
        checksum = recv_framed_packet(stream)
        assert len(checksum) == 8 and checksum[0] == 0xC3, checksum.hex()

        send_ping(handle, 0xCAFEBABE, 420)
        ping = recv_framed_packet(stream)
        assert len(ping) == 12 and ping[0] == 0xC3, ping.hex()

        steps = (ct.c_ubyte * 4)(0x12, 0x34, 0x56, 0x78)
        send_walk(handle, 120, 130, 5, 3, ct.addressof(steps), 4)
        walk = recv_framed_packet(stream)
        assert len(walk) == 10 and walk[0] == 0xC1 and walk[-4:] == bytes(steps), walk.hex()

        ver = (ct.c_ubyte * 5)(*b"10404")
        ser = (ct.c_ubyte * 16)(*b"0123456789abcdef")
        send_login(handle, "player1", "secret99", 987654, ct.addressof(ver), ct.addressof(ser))
        login = recv_framed_packet(stream)
        assert len(login) == 60 and login[0] == 0xC3 and b"104040123456789abcdef" in login, login.hex()

        send_auth_ext(handle, 1234, 567890)
        auth = recv_framed_packet(stream)
        assert len(auth) == 16 and auth[0] == 0xC1, auth.hex()

        send_chat_ext(handle, 3, "Party up!")
        chat = recv_framed_packet(stream)
        assert len(chat) == 14 and chat[0] == 0xC1, chat.hex()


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
    if len(sys.argv) >= 3 and sys.argv[1] == "--latency-bench":
        bridge = Bridge(sys.argv[2])
        iters = int(sys.argv[3]) if len(sys.argv) >= 4 else 30
        nodelay, p50_ms, p95_ms, p99_ms = measure_small_packet_latency(bridge, iterations=iters)
        print(f"BENCH: TCP_NODELAY={nodelay}; p50={p50_ms:.3f}ms; p95={p95_ms:.3f}ms; p99={p99_ms:.3f}ms")
        sys.exit(0)

    bridge = Bridge(sys.argv[1])
    fragment_reassembly(bridge)
    callback_fence(bridge)
    local_send_failure_notifies_once(bridge)
    transport_send_failure_notifies_once(bridge)
    send_failure_while_receive_blocked_does_not_deadlock(bridge)
    oversized_c1_rejected_preserves_stream(bridge)
    size = ordered_backpressure(bridge)
    elapsed = expired_connection(bridge)
    nodelay, p50_ms, p95_ms, p99_ms = tcp_nodelay_and_latency(bridge)
    zero_padded_typed_sends(bridge)
    typed_exports_wire_format(bridge)
    print(f"PASS: four frame kinds; callback fences; local/transport send failures notify once; "
          f"full-queue send failure deadlock-free; oversized C1 rejected cleanly; {size} ordered bytes; "
          f"deadline {elapsed:.2f}s; TCP_NODELAY={nodelay}; rtt p50={p50_ms:.3f}ms p95={p95_ms:.3f}ms "
          f"p99={p99_ms:.3f}ms; zero-padded typed sends; typed exports")
