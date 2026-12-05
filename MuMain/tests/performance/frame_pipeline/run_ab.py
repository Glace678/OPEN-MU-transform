"""Linux/Ninja: run_ab.py BUILD_DIRECTORY BASE_SHA [repetitions]. Uses production CMake flags and code from both revisions."""
import pathlib, shlex, subprocess as sp, sys, tempfile
root = pathlib.Path(sp.check_output(["git", "rev-parse", "--show-toplevel"], text=True).strip())
build = pathlib.Path(sys.argv[1]).resolve()
base = sys.argv[2]
ninja = next(x.split("=", 1)[1] for x in (build/"CMakeCache.txt").read_text().splitlines() if x.startswith("CMAKE_MAKE_PROGRAM:"))
name = "Network/IncomingPacketQueue.cpp"
cmd = shlex.split(sp.check_output([ninja, "-C", str(build), "-t", "commands", "src/CMakeFiles/MuClient.dir/source/"+name+".o"], text=True).splitlines()[-1])
opts = cmd[:cmd.index("-MD")]
src = root/"MuMain/src/source"
paths = [name, "Network/IncomingPacketQueue.h","Network/Server/WSclient.h","Dotnet/Connection.h","Core/Time/FrameClock.cpp","Core/Time/FrameClock.h","Core/Time/FramePacer.h","Core/Time/FramePacer.cpp"]
with tempfile.TemporaryDirectory() as temp:
    out = pathlib.Path(temp); before = out/"before"
    for p in paths:
        f=before/p; f.parent.mkdir(exist_ok=True,parents=True); f.write_bytes(sp.check_output(["git","show",base+":MuMain/src/source/"+p],cwd=root))
    for old,tree in [(True,before),(False,src)]:
        extra = ["-DBASELINE_INBOX"] if old else []
        sp.run([opts[0],"-I"+str(tree),"-I"+str(src/"Dotnet"),"-I"+str(src/"Network/Server"),*opts[1:],*extra,str(pathlib.Path(__file__).with_name("burst.cpp")),str(tree/name),str(tree/"Core/Time/FrameClock.cpp"),str(tree/"Core/Time/FramePacer.cpp"),"-ldl","-pthread","-o",str(out/str(old))],check=True)
    for i in range(int(sys.argv[3]) if len(sys.argv)>3 else 1):
        for old in ([True,False] if i%2==0 else [False,True]):
            print(("main" if old else "candidate"),sp.check_output([out/str(old)],text=True).strip(),flush=True)
