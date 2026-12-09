"""Real parallel Ninja graph: each shared output has exactly one producer, including on repair."""
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def run(*command):
    return subprocess.run(command, capture_output=True, text=True, check=True).stdout


def main():
    cmake, module, generator = sys.argv[1:]
    with tempfile.TemporaryDirectory() as folder:
        source = Path(folder)
        build = source / "build"
        runtime = source / "runtime.bin"
        runtime.write_bytes(b"version one")
        (source / "main.c").write_text("int main(void) { return 0; }\n")
        source.joinpath("CMakeLists.txt").write_text(f"""
cmake_minimum_required(VERSION 3.25)
project(RuntimeGraph C)
include("{Path(module).as_posix()}")
foreach(index RANGE 0 7)
    math(EXPR group "${{index}} % 2")
    add_executable(test_${{index}} main.c)
    set_target_properties(test_${{index}} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${{CMAKE_BINARY_DIR}}/group_${{group}}")
    mu_stage_test_runtime(test_${{index}} "${{CMAKE_SOURCE_DIR}}/runtime.bin")
endforeach()
""")
        run(cmake, "-S", source, "-B", build, "-G", generator)
        config = ("--config", "Release") if generator.endswith("Multi-Config") else ()
        command = (cmake, "--build", build, *config, "--parallel", "8")
        run(*command)
        suffix = Path("Release") if config else Path()
        copies = [build / f"group_{i}" / suffix / "runtime.bin" for i in range(2)]
        assert all(p.read_bytes() == runtime.read_bytes() for p in copies)
        manifests = [build / "CMakeFiles/impl-Release.ninja"] if config else [build / "build.ninja"]
        rules = "".join(p.read_text() for p in manifests)
        producers = [line for line in rules.splitlines() if line.startswith("build ") and ": CUSTOM_COMMAND " in line
                     and "runtime.bin" in line.split(":", 1)[0]]
        assert len(producers) == 2, producers
        # Repair only the missing copy, then propagate an updated source to both existing executables.
        first_time = copies[0].stat().st_mtime_ns
        copies[1].unlink()
        run(*command)
        assert copies[1].read_bytes() == runtime.read_bytes()
        assert copies[0].stat().st_mtime_ns == first_time
        # Wait past the coarse filesystem tick recorded in .ninja_log so the source edit is strictly newer.
        previous_ns = max(p.stat().st_mtime_ns for p in copies)
        while True:
            runtime.write_bytes(b"new ABI")
            if runtime.stat().st_mtime_ns > previous_ns:
                break
            time.sleep(0.005)
        run(*command)
        assert all(p.read_bytes() == runtime.read_bytes() for p in copies)
        assert "no work to do" in run(*command).lower()


if __name__ == "__main__":
    main()
