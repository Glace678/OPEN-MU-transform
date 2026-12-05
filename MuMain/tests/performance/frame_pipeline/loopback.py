"""Linux/Ninja: loopback.py BUILD_DIRECTORY. Local normal framed traffic only."""
import pathlib, shlex, socket, subprocess as sp, sys, tempfile, threading
root=pathlib.Path(sp.check_output(["git","rev-parse","--show-toplevel"],text=True).strip())
build=pathlib.Path(sys.argv[1]).resolve()
ninja=next(x.split("=",1)[1] for x in (build/"CMakeCache.txt").read_text().splitlines() if x.startswith("CMAKE_MAKE_PROGRAM:"))
cmd=shlex.split(sp.check_output([ninja,"-C",str(build),"-t","commands","src/CMakeFiles/MuClient.dir/source/Network/IncomingPacketQueue.cpp.o"],text=True).splitlines()[-1])
with tempfile.TemporaryDirectory() as temp:
    exe=pathlib.Path(temp)/"loopback"
    sp.run([*cmd[:cmd.index("-MD")],str(pathlib.Path(__file__).with_suffix(".cpp")),str(build/"src/libMuClient.a"),"-ldl","-pthread","-o",str(exe)],check=True)
    (exe.parent/"MUnique.Client.Library.so").symlink_to(build/"src/MUnique.Client.Library.so")
    with socket.socket() as server:
        server.bind(("127.0.0.1",0)); server.listen()
        def feed():
            for epoch in range(30):
                with server.accept()[0] as client:
                    # Close half the sessions with unconsumed data to exercise teardown under load.
                    n=1024 if epoch%2 else 3072
                    stream=b"".join(bytes((0xc1,7,0x17,epoch,i//256,i%256,0x53)) for i in range(n))
                    try:
                        client.sendall(stream[:3]); client.sendall(stream[3:])
                        while client.recv(1): pass
                    except (BrokenPipeError,ConnectionResetError): pass
        worker=threading.Thread(target=feed,daemon=True); worker.start()
        sp.run([exe,str(server.getsockname()[1])],check=True,timeout=60)
        worker.join(3)
        if worker.is_alive(): raise RuntimeError("Fixture did not finish")
