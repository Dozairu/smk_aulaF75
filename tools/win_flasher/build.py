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


def find_tool(name: str, toolchain_dir: Path | None) -> str:
    candidates: list[Path] = []
    if toolchain_dir is not None:
        candidates.append(toolchain_dir / f"{name}.exe")
        candidates.append(toolchain_dir / name)
    candidates.extend([
        Path(r"C:\msys64\ucrt64\bin") / f"{name}.exe",
        Path(r"C:\msys64\mingw64\bin") / f"{name}.exe",
    ])
    for candidate in candidates:
        if candidate.is_file():
            return str(candidate)
    found = shutil.which(name)
    if found:
        return found
    sys.exit(f"error: could not find {name} in toolchain paths or on PATH")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 16), b""):
            h.update(chunk)
    return h.hexdigest()


def c_string_literal(value: str) -> str:
    escaped = value.replace("\\", "\\\\").replace('"', '\\"')
    return f'"{escaped}"'


def main() -> int:
    here = Path(__file__).resolve().parent
    repo_root = here.parent.parent
    workspace_root = repo_root.parent

    parser = argparse.ArgumentParser(description="Build aula-f75-flasher.exe and generate its .sha256 checksum file.")
    parser.add_argument("--sinowisp", type=Path, default=workspace_root / "sinowisp.exe", help="Path to sinowisp.exe")
    parser.add_argument("--hex", type=Path, default=repo_root / "build-vial" / "aula-f75_default_smk.hex", help="Path to firmware .hex")
    parser.add_argument("--output", type=Path, default=workspace_root / "aula-f75-flasher.exe", help="Output .exe path")
    parser.add_argument("--version", default=None, help="Optional firmware version string embedded as FW_VERSION")
    parser.add_argument("--toolchain-dir", type=Path, default=None, help="Optional directory containing windres and gcc")
    parser.add_argument("--no-test", action="store_true", help="Skip running --self-test after building")
    args = parser.parse_args()

    sinowisp_path = args.sinowisp.resolve()
    hex_path = args.hex.resolve()
    output_path = args.output.resolve()

    if not sinowisp_path.is_file():
        sys.exit(f"error: sinowisp.exe not found: {sinowisp_path}")
    if not hex_path.is_file():
        sys.exit(f"error: firmware .hex not found: {hex_path}")

    windres = find_tool("windres", args.toolchain_dir)
    gcc = find_tool("gcc", args.toolchain_dir)

    env = os.environ.copy()
    tool_dirs = [str(Path(windres).parent), str(Path(gcc).parent)]
    env["PATH"] = os.pathsep.join(tool_dirs + [env.get("PATH", "")])

    output_path.parent.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="win-flasher-build-") as tmp:
        tmp_dir = Path(tmp)
        res_paths = tmp_dir / "resource_paths.h"
        res_paths.write_text(
            f"#define SINOWISP_EXE_PATH {c_string_literal(sinowisp_path.as_posix())}\n"
            f"#define FIRMWARE_HEX_PATH {c_string_literal(hex_path.as_posix())}\n",
            encoding="utf-8",
        )
        res_obj = tmp_dir / "resources.o"

        windres_cmd = [
            windres,
            "-I",
            str(tmp_dir),
            "-I",
            str(here),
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
            "-static-libgcc",
            "-s",
            f"-I{here}",
        ]
        if args.version:
            gcc_cmd.append(f"-DFW_VERSION={c_string_literal(args.version)}")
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
