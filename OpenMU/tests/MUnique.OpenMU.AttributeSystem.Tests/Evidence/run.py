"""Compile the unchanged reference commit and the worktree side by side without NuGet packages."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

BASE = "cb65f76ad59c47741dd18359922d5280e019091c"
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
ENGINE = "OpenMU/src/AttributeSystem"
COMMON = "OpenMU/src/SharedGlobalUsings.cs"


def git(*args):
    return subprocess.check_output(["git", "-C", ROOT, *args])


def project(properties="", items=""):
    return f"""<Project Sdk="Microsoft.NET.Sdk">
<PropertyGroup><TargetFramework>net10.0</TargetFramework><Nullable>enable</Nullable>
<ImplicitUsings>enable</ImplicitUsings>{properties}</PropertyGroup>
<ItemGroup>{items}</ItemGroup></Project>"""


def engine(temp, name, reference):
    directory = temp / name
    directory.mkdir()
    if reference:
        paths = git("ls-tree", "--name-only", "-r", BASE, "--", ENGINE).decode().splitlines()
        paths = [p for p in paths if p.endswith(".cs") and Path(p).parent.as_posix() == ENGINE]
        for path in [*paths, COMMON]:
            (directory / Path(path).name).write_bytes(git("show", f"{BASE}:{path}"))
    else:
        for path in [*(ROOT / ENGINE).glob("*.cs"), ROOT / COMMON]:
            shutil.copyfile(path, directory / path.name)
    (directory / f"{name}.csproj").write_text(project(), encoding="utf-8")


def run():
    with tempfile.TemporaryDirectory(prefix="attribute-proof-") as work:
        temp = Path(work)
        engine(temp, "LegacyEngine", True)
        engine(temp, "CurrentEngine", False)
        driver = temp / "Driver"
        driver.mkdir()
        source = (HERE / "Scenario.cs").read_text(encoding="utf-8-sig")
        (driver / "Old.cs").write_text("#define LEGACY\n" + source, encoding="utf-8")
        (driver / "New.cs").write_text(source, encoding="utf-8")
        shutil.copyfile(HERE / "Program.cs", driver / "Program.cs")
        refs = '<ProjectReference Include="../LegacyEngine/LegacyEngine.csproj" Aliases="legacy" />'
        refs += '<ProjectReference Include="../CurrentEngine/CurrentEngine.csproj" Aliases="candidate" />'
        (driver / "Proof.csproj").write_text(project("<OutputType>Exe</OutputType>", refs), encoding="utf-8")
        subprocess.run(["dotnet", "build", "-c", "Release", "-v:q"], cwd=driver, check=True)
        if hasattr(os, "sched_getaffinity"):
            cpu = min(os.sched_getaffinity(0))
            os.sched_setaffinity(0, {cpu})
            print(f"Single CPU: {cpu}", flush=True)
        env = {**os.environ, "DOTNET_TieredCompilation": "0", "DOTNET_gcServer": "0"}
        subprocess.run(["dotnet", "bin/Release/net10.0/Proof.dll"], env=env, cwd=driver, check=True)


if __name__ == "__main__":
    run()
