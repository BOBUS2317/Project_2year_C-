"""Check project C++ files, including new files; exclude dependencies and local work."""
import argparse
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("format", "tidy"))
    parser.add_argument("--build", type=Path, default=ROOT / "build/release")
    parser.add_argument("--tool")
    args = parser.parse_args()
    paths = subprocess.check_output(
        ["git", "ls-files", "--cached", "--others", "--exclude-standard", "-z", "--",
         "src", "include", "apps", "tests", "bench"], cwd=ROOT).decode().split("\0")
    files = sorted({ROOT / f for f in paths if f.endswith((".cpp", ".hpp"))
                    and (ROOT / f).is_file()})
    tool = args.tool or ("clang-format" if args.mode == "format" else "clang-tidy")
    if args.mode == "format":
        subprocess.run([tool, "--dry-run", "--Werror", *map(str, files)], cwd=ROOT, check=True)
    else:
        build = args.build.resolve()
        database = json.loads((build / "compile_commands.json").read_text())
        allowed = {f.resolve() for f in files}
        sources = sorted({Path(row["file"]).resolve() for row in database
                          if Path(row["file"]).resolve() in allowed})
        if not sources:
            raise RuntimeError("No project sources found in compilation database")
        failures = 0
        for source in sources:
            print(f"Analyzing {source.relative_to(ROOT)}", flush=True)
            result = subprocess.run([tool, str(source), "-p", str(build), "--warnings-as-errors=*"], cwd=ROOT)
            failures += result.returncode != 0
        print(f"Checked {len(sources)} project translation units; failed: {failures}")
        if failures:
            raise SystemExit(1)


if __name__ == "__main__":
    main()
