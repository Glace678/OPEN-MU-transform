"""取出固定 main 的布料及群落邻居函数；仅增加只读观测和唯一的链接符号。"""
import argparse
from pathlib import Path
import subprocess

BASE = "cb65f76ad59c47741dd18359922d5280e019091c"
PREFIX = "MuMain/src/source/Engine/Physics/PhysicsManager."


def write_if_changed(path, data):
    if not path.is_file() or path.read_bytes() != data:
        path.write_bytes(data)


def boid_source():
    path = "MuMain/src/source/Engine/AI/ZzzAI.cpp"
    source = subprocess.check_output(["git", "show", f"{BASE}:{path}"])
    start = source.index(b"void MoveBoid(")
    end = source.index(b"void PushObject(", start)
    includes = b'#include "stdafx.h"\n#include "Engine/Object/ZzzObject.h"\n#include "Engine/AI/ZzzAI.h"\n'
    includes += b'#include "Render/Textures/ZzzOpenglUtil.h"\n#define MoveBoid ArchivedMoveBoid\n'
    return includes + source[start:end]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    dest = parser.parse_args().destination
    dest.mkdir(parents=True, exist_ok=True)
    for extension in ("cpp", "h"):
        original = subprocess.check_output(["git", "show", f"{BASE}:{PREFIX}{extension}"])
        if extension == "h":
            marker = b"    void  GetPosition(vec3_t* pPos);"
            if original.count(marker) != 1:
                raise ValueError("unexpected archived header")
            read = b"    void ProbeVelocity(float* out) const { std::copy_n(m_vVel, 3, out); }\n"
            original = original.replace(marker, read + marker)
        write_if_changed(dest / f"PhysicsManager.{extension}", original)
    write_if_changed(dest / "ArchivedBoid.cpp", boid_source())


if __name__ == "__main__":
    main()
