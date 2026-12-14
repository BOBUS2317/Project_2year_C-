"""Run CTest and measure production include/ + src/ + apps/ line coverage with LLVM."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def run(command, **kwargs):
    return subprocess.run(list(map(str, command)), check=True, **kwargs)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--llvm-cov", default="llvm-cov")
    parser.add_argument("--llvm-profdata", default="llvm-profdata")
    parser.add_argument("--ctest", default="ctest")
    parser.add_argument("--minimum", type=float, default=70)
    args = parser.parse_args()
    build = args.build.resolve()
    output = build / "coverage-report"
    output.mkdir(exist_ok=True)
    objects = [build / "tests/particles_tests", build / "tests/particles_pool_allocation_probe",
               build / "particles_cli", build / "particles_render", build / "particles_demo"]
    if not all(p.is_file() for p in objects):
        raise RuntimeError("Build all project targets with PARTICLES_COVERAGE=ON first")
    with tempfile.TemporaryDirectory(prefix="profiles-", dir=output) as profiles:
        env = os.environ | {"LLVM_PROFILE_FILE": str(Path(profiles) / "%m-%p.profraw")}
        run([args.ctest, "--test-dir", build, "--output-on-failure", "--no-tests=error"], env=env)
        # demo is a separate supported entry point; exercise it in addition to CTest.
        run([objects[-1]], env=env)
        # Identify LLVM's module signature using a harmless invocation. Do not mix
        # profiles of different executables: shared inline names can have different
        # unused (hash=0) coverage mappings in those executables.
        binary_profiles = {}
        for index, binary in enumerate(objects):
            prefix = f"identify-{index}-"
            identify_env = os.environ | {"LLVM_PROFILE_FILE": str(Path(profiles) / (prefix + "%m.profraw"))}
            arguments = ["--gtest_list_tests"] if index == 0 else ["--help"]
            run([binary, *arguments], env=identify_env, stdout=subprocess.DEVNULL)
            identified = list(Path(profiles).glob(prefix + "*.profraw"))
            if len(identified) != 1:
                raise RuntimeError(f"Cannot identify profile signature: {binary}")
            signature = identified[0].name[len(prefix):-len(".profraw")]
            raw = sorted(Path(profiles).glob(signature + "-*.profraw"))
            if not raw:
                raise RuntimeError(f"No test profile collected for {binary}")
            profile = output / f"binary-{index}.profdata"
            run([args.llvm_profdata, "merge", "-sparse", *raw, "-o", profile])
            binary_profiles[binary] = profile
    # Disjoint file groups: one binary per group avoids duplicate COMDAT coverage
    # mappings (including unused hash=0 mappings) from different executables.
    library_files = sorted([*ROOT.glob("src/**/*.cpp"), *ROOT.glob("src/**/*.hpp"),
                            *ROOT.glob("include/particles/**/*.hpp")])
    demo_entry = ROOT / "apps/demo/main.cpp"
    render_entry = ROOT / "apps/render/main.cpp"
    cli_files = sorted(p for p in [*ROOT.glob("apps/**/*.cpp"), *ROOT.glob("apps/**/*.hpp")]
                       if p not in {demo_entry, render_entry})
    groups = [("library", objects[0], library_files),
              ("cli", objects[2], cli_files),
              ("demo-entry", objects[4], [demo_entry]),
              ("render-entry", objects[3], [render_entry])]
    files = []
    with (output / "report.txt").open("w") as stream:
        for name, binary, selected in groups:
            common = [binary, f"-instr-profile={binary_profiles[binary]}"]
            exported = subprocess.check_output([args.llvm_cov, "export", *map(str, common),
                                                "-summary-only", *map(str, selected)])
            allowed = {str(p.resolve()) for p in selected}
            data = json.loads(exported)
            files.extend(f for chunk in data["data"] for f in chunk["files"]
                         if f["filename"] in allowed)
            stream.write(f"Group: {name}\n")
            stream.flush()
            run([args.llvm_cov, "report", *common, *selected], stdout=stream)
            run([args.llvm_cov, "show", *common, *selected, "-format=html",
                 f"-output-dir={output / 'html' / name}"])
    if not files or len({f["filename"] for f in files}) != len(files):
        raise RuntimeError("Missing or duplicate production coverage files")
    lines = sum(f["summary"]["lines"]["count"] for f in files)
    covered = sum(f["summary"]["lines"]["covered"] for f in files)
    percent = 100 * covered / lines if lines else 0
    report = {"metric": "LLVM executable source lines", "covered": covered,
              "count": lines, "percent": percent, "minimum": args.minimum,
              "files": [{"file": str(Path(f["filename"]).relative_to(ROOT)),
                         "lines": f["summary"]["lines"]} for f in files]}
    (output / "summary.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"Production line coverage: {covered}/{lines} = {percent:.2f}% (required {args.minimum}%)")
    if percent < args.minimum:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
