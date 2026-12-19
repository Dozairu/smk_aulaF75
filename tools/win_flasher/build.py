#!/usr/bin/env python3
"""Build the bundled Windows AULA F75 flasher and write its .sha256 file."""

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


def find_tool(name: str) -> str:
    found = shutil.which(name)
    if found:
        return found
    msys_candidate = Path(r"C:\msys64\ucrt64\bin") / f"{name}.exe"
    if msys_candidate.is_file():
        return str(msys_candidate)
    sys.exit(f"error: could not find {name} on PATH or in C:\\msys64\\ucrt64\\bin")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 16), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> int:
    here = Path(__file__).resolve().parent
    repo_root = here.parent.parent
    workspace_root = repo_root.parent

    parser = argparse.ArgumentParser(description="Build aula-f75-flasher.exe and generate its .sha256 checksum file.")
    parser.add_argument("--sinowisp", type=Path, default=workspace_root / "sinowisp.exe", help="Path to sinowisp.exe")
    parser.add_argument("--hex", type=Path, default=repo_root / "build-vial" / "aula-f75_default_smk.hex", help="Path to firmware .hex")
    parser.add_argument("--output", type=Path, default=workspace_root / "aula-f75-flasher.exe", help="Output .exe path")
    parser.add_argument("--version", default=None, help="Optional firmware version string embedded as FW_VERSION")
    parser.add_argument("--no-test", action="store_true", help="Skip running --self-test after building")
    args = parser.parse_args()

    sinowisp_path = args.sinowisp.resolve()
    hex_path = args.hex.resolve()
    output_path = args.output.resolve()

    if not sinowisp_path.is_file():
        sys.exit(f"error: sinowisp.exe not found: {sinowisp_path}")
    if not hex_path.is_file():
        sys.exit(f"error: firmware .hex not found: {hex_path}")

    windres = find_tool("windres")
    gcc = find_tool("gcc")

    env = os.environ.copy()
    tool_dirs = [str(Path(windres).parent), str(Path(gcc).parent)]
    env["PATH"] = os.pathsep.join(tool_dirs + [env.get("PATH", "")])

    output_path.parent.mkdir(parents=True, exist_ok=True)

    sinowisp_rc = sinowisp_path.as_posix()
    hex_rc = hex_path.as_posix()

    with tempfile.TemporaryDirectory(prefix="win-flasher-build-") as tmp:
        res_obj = Path(tmp) / "resources.o"

        windres_cmd = [
            windres,
            "-I",
            str(here),
            f'-DSINOWISP_EXE_PATH=\\"{sinowisp_rc}\\"',
            f'-DFIRMWARE_HEX_PATH=\\"{hex_rc}\\"',
            str(here / "resources.rc"),
            "-O",
            "coff",
            "-o",
            str(res_obj),
        ]
        print("+", " ".join(windres_cmd))
        subprocess.run(windres_cmd, env=env, check=True)

        gcc_cmd = [
            gcc,
            "-O2",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-s",
            f"-I{here}",
        ]
        if args.version:
            gcc_cmd.append(f'-DFW_VERSION="{args.version}"')
        gcc_cmd.extend([
            str(here / "aula_f75_flasher.c"),
            str(res_obj),
            "-o",
            str(output_path),
        ])
        print("+", " ".join(gcc_cmd))
        subprocess.run(gcc_cmd, env=env, check=True)

    if not args.no_test:
        print("+", str(output_path), "--self-test")
        subprocess.run([str(output_path), "--self-test"], check=True)

    digest = sha256_file(output_path)
    sha_path = Path(f"{output_path}.sha256")
    sha_line = f"{digest}  {output_path.name}\n"
    sha_path.write_bytes(sha_line.encode("utf-8"))

    print(f"Built    : {output_path} ({output_path.stat().st_size} bytes)")
    print(f"Checksum : {sha_path}")
    print(f"SHA256   : {sha_line.strip()}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
