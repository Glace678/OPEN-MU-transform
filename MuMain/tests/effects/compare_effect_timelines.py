# 职责：逐步对比四种显示频率的客户端模拟记录。
# 入口：main。
# 上游：原生固定步测试。
# 下游：CTest。
# 不变量：所有一百个边界及子对象与音效事件必须一致。
import os
import subprocess
import sys


def main():
    reference = None
    for rate in (25, 60, 144, 240):
        result = subprocess.run([sys.argv[1], "timeline", str(rate)], text=True, capture_output=True,
                                env={**os.environ, "SDL_AUDIODRIVER": "dummy"})
        frames = [s for s in result.stdout.splitlines() if s.startswith("T ")]
        states = [s for s in result.stdout.splitlines() if s.startswith("S ")]
        observed = (frames, states)
        if result.returncode or len(frames) != 100 or len(states) != 100 or (reference and observed != reference):
            print(rate, "returncode", result.returncode, result.stderr, frames[:1], frames[-1:])
            if reference:
                for expected, actual in zip(reference, observed):
                    first = next((i for i, (a, b) in enumerate(zip(expected, actual)) if a != b), None)
                    if first is not None:
                        print("first unequal tick:", first + 1)
            return 1
        reference = observed
        print(f"{rate} Hz: 100 boundaries and full bit patterns equal; final {frames[-1]}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
