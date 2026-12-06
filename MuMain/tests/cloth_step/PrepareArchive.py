"""取出已知 main 祖先的原始两个文件：只给归档顶点增加只读速度取样，不改算法。"""
import argparse
from pathlib import Path
import subprocess

BASE = "cb65f76ad59c47741dd18359922d5280e019091c"
PREFIX = "MuMain/src/source/Engine/Physics/PhysicsManager."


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
        (dest / f"PhysicsManager.{extension}").write_bytes(original)


if __name__ == "__main__":
    main()
