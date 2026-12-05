"""Wire-compatible MuMain 0x0A/0x0C BMD I/O (no Blender dependency).

The old MSVC disk ABI is fixed, not Python/native ABI alignment: Vertex_t=16,
Normal_t=20, TexCoord_t=8, and Triangle_t2=64 even though Open2 copies only
sizeof(Triangle_t) from each triangle. Original unused slots/padding survive
round trips. Actions and bones are parsed read-only and written as raw bytes.
"""

from __future__ import annotations

import math
import struct
from dataclasses import dataclass, field
from pathlib import Path

MAX_FILE = 128 * 1024 * 1024  # BMD::Open2 file-size cap, including wrapper
MAX_MESHES = 50
MAX_BONES = 200
MAX_VERTICES = 15_000
MAX_NORMALS = 15_000
MAX_UVS = MAX_FACES = 32_767  # On disk: signed short, not 45,000
MAX_SHADOW_FACES = 15_000  # across all meshes in a single CPU shadow pass
F32_MAX = 3.4028234663852886e38
VEC3 = struct.Struct("<3f")
UV = struct.Struct("<2f")
VERTEX = struct.Struct("<h2s3f")
NORMAL = struct.Struct("<h2s3fh2s")
FACE_HEAD = struct.Struct("<Bx12h")
FACE_SIZE = 64
MESH_HEAD = struct.Struct("<5h")
MODEL_HEAD = struct.Struct("<32s3h")
MAP_KEY = bytes.fromhex("d17352f6d29acb273eaf593137b3e7a2")
Vec3 = tuple[float, float, float]
Matrix = tuple[tuple[float, float, float, float], ...]
IDENTITY: Matrix = ((1.0, 0.0, 0.0, 0.0), (0.0, 1.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0))


class BMDError(ValueError):
    """Asset does not satisfy the supported wire or engine contract."""


@dataclass(frozen=True)
class Vertex:
    node: int
    position: Vec3
    padding: bytes = field(default=b"\0" * 2, repr=False)


@dataclass(frozen=True)
class Normal:
    node: int
    normal: Vec3
    bind_vertex: int
    padding_before: bytes = field(default=b"\0" * 2, repr=False)
    padding_after: bytes = field(default=b"\0" * 2, repr=False)


@dataclass(frozen=True)
class Face:
    vertices: tuple[int, ...]
    normals: tuple[int, ...]
    uvs: tuple[int, ...]
    raw: bytes = field(default=b"", repr=False)

    @property
    def polygon(self) -> int:
        return len(self.vertices)


@dataclass
class Mesh:
    vertices: list[Vertex]
    normals: list[Normal]
    uvs: list[tuple[float, float]]
    faces: list[Face]
    texture: int
    texture_name: bytes


@dataclass(frozen=True)
class Action:
    key_count: int
    lock_positions: bool
    lock_positions_raw: memoryview = field(repr=False)


@dataclass(frozen=True)
class Track:
    positions: memoryview = field(repr=False)
    rotations: memoryview = field(repr=False)

    def position(self, frame: int) -> Vec3:
        return VEC3.unpack_from(self.positions, frame * VEC3.size)

    def rotation(self, frame: int) -> Vec3:
        return VEC3.unpack_from(self.rotations, frame * VEC3.size)


@dataclass(frozen=True)
class Bone:
    dummy: bool
    parent: int
    name: bytes
    tracks: tuple[Track, ...]


@dataclass(frozen=True)
class Model:
    version: int
    name: bytes
    meshes: list[Mesh]
    actions: tuple[Action, ...]
    bones: tuple[Bone, ...]
    skeleton_bytes: memoryview = field(repr=False)
    file_trailer: bytes = field(default=b"", repr=False)


class _Reader:
    def __init__(self, data: bytes | bytearray | memoryview):
        self.data = memoryview(data).toreadonly()
        self.pos = 0

    def take(self, n: int) -> memoryview:
        if n < 0 or n > len(self.data) - self.pos:
            raise BMDError(f"truncated BMD payload at byte {self.pos}, need {n} bytes")
        value = self.data[self.pos : self.pos + n]
        self.pos += n
        return value

    def unpack(self, fmt: struct.Struct) -> tuple:
        return fmt.unpack(self.take(fmt.size))

    def checked_vecs(self, count: int, context: str) -> memoryview:
        data = self.take(count * VEC3.size)
        if any(not math.isfinite(v) for row in VEC3.iter_unpack(data) for v in row):
            raise BMDError(f"{context} contains NaN/Inf")
        return data


def _crypt(data: bytes | bytearray | memoryview, encrypt: bool) -> bytearray:
    result = bytearray(len(data))
    rolling = 0x5E
    if encrypt:
        for i, value in enumerate(data):
            encoded = ((value + rolling) & 0xFF) ^ MAP_KEY[i & 15]
            result[i] = encoded
            rolling = (encoded + 0x3D) & 0xFF
    else:
        for i, value in enumerate(data):
            result[i] = ((value ^ MAP_KEY[i & 15]) - rolling) & 0xFF
            rolling = (value + 0x3D) & 0xFF
    return result


def _count(value: int, limit: int, tag: str) -> None:
    if not 0 <= value <= limit:
        raise BMDError(f"{tag}: count {value} outside 0..{limit}")


def _index(value: int, count: int, tag: str) -> None:
    if not 0 <= value < count:
        raise BMDError(f"{tag}: index {value} outside 0..{count - 1}")


def _floats(values: tuple, n: int, tag: str) -> None:
    if len(values) != n or not all(math.isfinite(x) and abs(x) <= F32_MAX for x in values):
        raise BMDError(f"{tag}: expected {n} finite binary32 coordinates")


def _mesh_contract(mesh: Mesh, i: int, mesh_count: int) -> None:
    nv, nn, nu, nf = (len(values) for values in (mesh.vertices, mesh.normals, mesh.uvs, mesh.faces))
    tag = f"mesh {i}"
    for value, limit, name in (
        (nv, MAX_VERTICES, "vertices"),
        (nn, MAX_NORMALS, "normals"),
        (nu, MAX_UVS, "UVs"),
        (nf, MAX_FACES, "faces"),
    ):
        _count(value, limit, f"{tag} {name}")
    _index(mesh.texture, mesh_count, f"{tag} material slot")
    if len(mesh.texture_name) != 32:
        raise BMDError(f"{tag}: texture name must retain its 32-byte field")
    for v in mesh.vertices:
        # Armor often has no local skeleton and is skinned with the Player palette.
        _index(v.node, MAX_BONES, f"{tag} vertex bone")
        _floats(v.position, 3, f"{tag} vertex")
        if len(v.padding) != 2:
            raise BMDError(f"{tag}: vertex padding must be two bytes")
    for n in mesh.normals:
        _index(n.node, MAX_BONES, f"{tag} normal bone")
        _index(n.bind_vertex, nv, f"{tag} normal BindVertex")
        _floats(n.normal, 3, f"{tag} normal")
        if len(n.padding_before) != 2 or len(n.padding_after) != 2:
            raise BMDError(f"{tag}: normal padding must be two bytes at each position")
    for uv in mesh.uvs:
        _floats(uv, 2, f"{tag} UV")
    for face in mesh.faces:
        if face.polygon not in (3, 4) or not face.polygon == len(face.normals) == len(face.uvs):
            raise BMDError(f"{tag}: unsupported polygon or inconsistent corner arrays")
        if face.raw and len(face.raw) != FACE_SIZE:
            raise BMDError(f"{tag}: invalid original face record size")
        for indexes, count, name in (
            (face.vertices, nv, "vertex"),
            (face.normals, nn, "normal"),
            (face.uvs, nu, "UV"),
        ):
            for value in indexes:
                _index(value, count, f"{tag} face {name}")


def _decode_face(raw: bytes) -> Face:
    n, *indices = FACE_HEAD.unpack_from(raw)
    if n not in (3, 4):
        raise BMDError(f"unsupported polygon {n}")
    return Face(tuple(indices[:n]), tuple(indices[4 : 4 + n]), tuple(indices[8 : 8 + n]), raw)


def decode(data: bytes) -> Model:
    if len(data) < 4 or len(data) > MAX_FILE or data[:3] != b"BMD":
        raise BMDError("BMD header or file size outside engine limits")
    version = data[3]
    trailer = b""
    if version == 0x0A:
        reader = _Reader(memoryview(data)[4:])
    elif version == 0x0C:
        if len(data) < 8:
            raise BMDError("truncated fixed int32 encrypted length")
        (size,) = struct.unpack_from("<i", data, 4)
        if not 0 < size <= len(data) - 8:
            raise BMDError("invalid fixed int32 encrypted length")
        reader = _Reader(_crypt(memoryview(data)[8 : 8 + size], encrypt=False))
        trailer = data[8 + size :]
    else:
        raise BMDError(f"unsupported BMD version 0x{version:02X}")

    name, nm, nb, na = reader.unpack(MODEL_HEAD)
    _count(nm, MAX_MESHES, "mesh")
    _count(nb, MAX_BONES, "bone")
    _count(na, 4096, "action")
    meshes = []
    for i in range(nm):
        nv, nn, nu, nf, material = reader.unpack(MESH_HEAD)
        for value, limit, label in (
            (nv, MAX_VERTICES, "vertices"),
            (nn, MAX_NORMALS, "normals"),
            (nu, MAX_UVS, "UVs"),
            (nf, MAX_FACES, "faces"),
        ):
            _count(value, limit, f"mesh {i} {label}")
        vertices = [
            Vertex(node, (x, y, z), pad) for node, pad, x, y, z in VERTEX.iter_unpack(reader.take(nv * VERTEX.size))
        ]
        normals = [
            Normal(node, (x, y, z), bind, pad1, pad2)
            for node, pad1, x, y, z, bind, pad2 in NORMAL.iter_unpack(reader.take(nn * NORMAL.size))
        ]
        uvs = list(UV.iter_unpack(reader.take(nu * UV.size)))
        faces = [_decode_face(bytes(reader.take(FACE_SIZE))) for _ in range(nf)]
        mesh = Mesh(vertices, normals, uvs, faces, material, bytes(reader.take(32)))
        _mesh_contract(mesh, i, nm)
        meshes.append(mesh)

    skeleton_start = reader.pos
    actions = []
    for i in range(na):
        frames, lock = reader.unpack(struct.Struct("<hB"))
        _count(frames, 16_384, f"action {i} frames")
        lock_vecs = reader.checked_vecs(frames if lock else 0, f"action {i} root motion")
        actions.append(Action(frames, bool(lock), lock_vecs))

    bones = []
    for i in range(nb):
        dummy = bool(reader.take(1)[0])
        if dummy:
            bones.append(Bone(True, -1, b"", ()))
            continue
        bone_name, parent = reader.unpack(struct.Struct("<32sh"))
        # Open2 treats malformed forward/self parents as roots, never as recursive links.
        tracks = tuple(
            Track(
                reader.checked_vecs(action.key_count, f"bone {i} action {j} positions"),
                reader.checked_vecs(action.key_count, f"bone {i} action {j} rotations"),
            )
            for j, action in enumerate(actions)
        )
        bones.append(Bone(False, parent, bone_name, tracks))
    return Model(version, name, meshes, tuple(actions), tuple(bones), reader.data[skeleton_start:], trailer)


def load(path: str | Path) -> Model:
    with Path(path).open("rb") as stream:
        data = stream.read(MAX_FILE + 1)
    try:
        return decode(data)
    except BMDError as exc:
        raise BMDError(f"{path}: {exc}") from exc


def _encode_face(face: Face) -> bytes:
    raw = bytearray(face.raw or b"\0" * FACE_SIZE)
    raw[0] = face.polygon
    for off, indices in ((2, face.vertices), (10, face.normals), (18, face.uvs)):
        struct.pack_into(f"<{face.polygon}h", raw, off, *indices)
    # Triangle_t's obsolete in-memory adjacency overlays Triangle_t2's
    # on-disk light-map block; all generated unused/light-map data stays zero.
    return bytes(raw)


def encode(model: Model) -> bytes:
    if len(model.name) != 32 or model.version not in (0x0A, 0x0C):
        raise BMDError("invalid model header")
    _count(len(model.meshes), MAX_MESHES, "mesh")
    _count(len(model.bones), MAX_BONES, "bone")
    _count(len(model.actions), 4096, "action")
    payload = bytearray(MODEL_HEAD.pack(model.name, len(model.meshes), len(model.bones), len(model.actions)))
    for i, mesh in enumerate(model.meshes):
        _mesh_contract(mesh, i, len(model.meshes))
        payload.extend(
            MESH_HEAD.pack(len(mesh.vertices), len(mesh.normals), len(mesh.uvs), len(mesh.faces), mesh.texture)
        )
        for v in mesh.vertices:
            payload.extend(VERTEX.pack(v.node, v.padding, *v.position))
        for n in mesh.normals:
            payload.extend(NORMAL.pack(n.node, n.padding_before, *n.normal, n.bind_vertex, n.padding_after))
        for uv in mesh.uvs:
            payload.extend(UV.pack(*uv))
        for face in mesh.faces:
            payload.extend(_encode_face(face))
        payload.extend(mesh.texture_name)
    payload.extend(model.skeleton_bytes)
    header = b"BMD" + bytes((model.version,))
    if len(header) + len(payload) + (4 if model.version == 0x0C else 0) + len(model.file_trailer) > MAX_FILE:
        raise BMDError("output exceeds BMD::Open2 file-size limit")
    if model.version == 0x0A:
        return header + payload
    header += struct.pack("<i", len(payload))
    return header + _crypt(payload, encrypt=True) + model.file_trailer


def _dot(a: tuple, b: tuple) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def transform_normal(matrix: Matrix, vector: Vec3) -> Vec3:
    return tuple(_dot(row, vector) for row in matrix)


def transform_point(matrix: Matrix, vector: Vec3) -> Vec3:
    return tuple(_dot(row, vector) + row[3] for row in matrix)


def inverse_normal(matrix: Matrix, vector: Vec3) -> Vec3:
    # Rigid transform: R⁻¹ = Rᵀ (never apply a translation to a normal).
    return tuple(sum(matrix[i][j] * vector[i] for i in range(3)) for j in range(3))


def inverse_point(matrix: Matrix, vector: Vec3) -> Vec3:
    return inverse_normal(matrix, tuple(vector[i] - matrix[i][3] for i in range(3)))


def _concat(a: Matrix, b: Matrix) -> Matrix:
    t = transform_point(a, tuple(row[3] for row in b))
    return tuple(tuple(sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)) + (t[i],) for i in range(3))


def _euler_matrix(radians: Vec3, p: Vec3) -> Matrix:
    # ZzzMathLib::AngleMatrix / AngleQuaternion: rotation is (Z × Y) × X.
    x, y, z = radians
    sr, cr, sp, cp, sy, cy = math.sin(x), math.cos(x), math.sin(y), math.cos(y), math.sin(z), math.cos(z)
    return (
        (cp * cy, sr * sp * cy - cr * sy, cr * sp * cy + sr * sy, p[0]),
        (cp * sy, sr * sp * sy + cr * cy, cr * sp * sy - sr * cy, p[1]),
        (-sp, sr * cp, cr * cp, p[2]),
    )


def pose(model: Model, action: int = 0, frame: int = 0, *, skeleton: Model | None = None) -> list[Matrix]:
    """Engine-shaped neutral world palette at an exact keyframe; no actor transforms.

    For separate wearable meshes pass the source Player skeleton explicitly. Dummy
    and undeclared slots are identity, as in the engine palette. Out-of-range
    requested actions/frames are rejected so a validation cannot silently test
    a different pose. Empty action 0 is the only accepted neutral no-key pose.
    """
    source = skeleton if skeleton is not None else model
    matrices = [IDENTITY] * MAX_BONES
    if not source.actions:
        if action != 0 or frame != 0:
            raise BMDError("selected keyframe does not exist on a static model")
        return matrices
    _index(action, len(source.actions), "pose action")
    sequence = source.actions[action]
    if sequence.key_count == 0 and frame == 0:
        return matrices
    _index(frame, sequence.key_count, "pose frame")
    for i, bone in enumerate(source.bones):
        if bone.dummy:
            continue
        track = bone.tracks[action]
        position = track.position(frame)
        if i == 0 and sequence.lock_positions:
            x, y, _ = track.position(0)
            position = x, y, position[2]
        matrix = _euler_matrix(track.rotation(frame), position)
        matrices[i] = _concat(matrices[bone.parent], matrix) if 0 <= bone.parent < i else matrix
        for row in matrices[i]:
            _floats(row, 4, f"pose bone {i}")
    return matrices


def validate_output(
    model: Model, *, skeleton: Model | None = None, poses: tuple[tuple[int, int], ...] = ((0, 0),)
) -> None:
    """Validate serialized output independently from the remesher."""
    for i, mesh in enumerate(model.meshes):
        _mesh_contract(mesh, i, len(model.meshes))
        if any(face.polygon != 3 for face in mesh.faces):
            raise BMDError(f"mesh {i}: generated output must contain triangles only")
    for action, frame in poses:
        palette = pose(model, action, frame, skeleton=skeleton)
        for i, mesh in enumerate(model.meshes):
            _verify_posed_mesh(mesh, palette, i, action, frame)


def _verify_posed_mesh(mesh: Mesh, palette: list[Matrix], mesh_index: int, action: int, frame: int) -> None:
    points = [transform_point(palette[v.node], v.position) for v in mesh.vertices]
    for point in points:
        _floats(point, 3, f"mesh {mesh_index} posed vertex")
    for j, face in enumerate(mesh.faces):
        a, b, c = (points[k] for k in face.vertices)
        u = tuple(b[k] - a[k] for k in range(3))
        v = tuple(c[k] - a[k] for k in range(3))
        cross = tuple(u[k - 2] * v[k - 1] - u[k - 1] * v[k - 2] for k in range(3))
        if not any(cross):
            raise BMDError(f"mesh {mesh_index} face {j}: zero area at action {action} frame {frame}")
