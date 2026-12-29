#!/usr/bin/env python3
"""Run portable C++ regression tests without a connected ESP32."""

import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sanitize", action="store_true",
                        help="enable AddressSanitizer and UndefinedBehaviorSanitizer")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    compiler = shlex.split(os.environ.get("CXX", "c++"))
    flags = ["-std=c++11", "-Wall", "-Wextra", "-Werror", f"-I{root / 'include'}"]
    if args.sanitize:
        flags += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
    with tempfile.TemporaryDirectory(prefix="rlcd-tests-") as temp:
        for name in ["test_demo_math", "test_wav", "test_shtc3", "test_codec_gain",
                     "test_recording_playback"]:
            binary = Path(temp) / name
            subprocess.run(compiler + flags + [str(root / "test" / f"{name}.cpp"),
                                              "-o", str(binary)], check=True, timeout=60)
            subprocess.run([str(binary)], check=True, timeout=30)
            print(f"PASS: {name}", flush=True)


if __name__ == "__main__":
    main()
