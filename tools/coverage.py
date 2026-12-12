#!/usr/bin/env python3
"""Line coverage of the firmware sources (Sulphon/) under the host test suite.

  tools/coverage.py            build both boards with coverage, run the tests, print the table
  tools/coverage.py --write    also rewrite the coverage block in README.md
  tools/coverage.py --check    exit 1 if a row of the README block differs from the measurement by more than TOLERANCE points

A line counts as executable if either board build instruments it, and as covered if either test run executes it.
Needs: make, g++, gcov, and the Arduino core and libraries the simulator uses (see sim/Makefile).
"""
import json, os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SIM = os.path.join(ROOT, "sim")
README = os.path.join(ROOT, "README.md")
BOARDS = ("c3", "es3c28p")
START, END = "<!-- coverage:start -->", "<!-- coverage:end -->"
TOLERANCE = 1          # percentage points: different g++ versions place a few line markers differently


def run(cmd, **kw):
    return subprocess.run(cmd, check=True, **kw)


def measure():
    lines = {}                                   # file -> {line: hit}
    for board in BOARDS:
        build = os.path.join("build", board + "-cov")
        bdir = os.path.join(SIM, build)
        for f in (os.listdir(bdir) if os.path.isdir(bdir) else []):
            if f.endswith(".gcda"):
                os.remove(os.path.join(bdir, f)) # counters accumulate across runs and go stale after a rebuild
        run(["make", "-s", "-j4", "BOARD=" + board, "COVERAGE=1", "BUILD=" + build], cwd=SIM)
        run([os.path.join(build, "sulphon-sim"), "test"], cwd=SIM, stdout=subprocess.DEVNULL)
        out = run(["gcov", "--json-format", "--stdout", "main.gcda"], cwd=os.path.join(SIM, build),
                  stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout
        for doc in out.decode().splitlines():
            if not doc.strip():
                continue
            data = json.loads(doc)
            base = data.get("current_working_directory", SIM)          # relative names are relative to the compile directory
            for f in data["files"]:
                path = os.path.normpath(os.path.join(base, f["file"]))
                rel = os.path.relpath(path, ROOT)
                if not rel.startswith("Sulphon" + os.sep):
                    continue
                d = lines.setdefault(os.path.basename(rel), {})
                for ln in f["lines"]:
                    d[ln["line_number"]] = d.get(ln["line_number"], False) or ln["count"] > 0
    rows = []
    for name in sorted(lines):
        tot = len(lines[name]); hit = sum(lines[name].values())
        if tot:
            rows.append((name, hit, tot))
    return rows


def render(rows):
    hit = sum(r[1] for r in rows); tot = sum(r[2] for r in rows)
    out = [START, "", f"Line coverage of `Sulphon/` under the host test suite: **{round(100 * hit / tot)} %** ({len(rows)} files).", "",
           "| File | Lines covered |", "|---|---|"]
    out += [f"| `{n}` | {round(100 * h / t)} % |" for n, h, t in rows]
    out += ["", END]
    return "\n".join(out)


def parse(block):
    vals = {m.group(1): int(m.group(2)) for m in re.finditer(r"\| `([^`]+)` \| (\d+) % \|", block)}
    m = re.search(r"\*\*(\d+) %\*\*", block)
    if m:
        vals["total"] = int(m.group(1))
    return vals


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else ""
    if mode not in ("", "--write", "--check"):
        sys.exit(__doc__)
    block = render(measure())
    print(block)
    text = open(README, encoding="utf-8").read()
    if START not in text or END not in text:
        sys.exit("README.md has no coverage block markers")
    old = text[text.index(START):text.index(END) + len(END)]
    if mode == "--write":
        open(README, "w", encoding="utf-8").write(text.replace(old, block))
    elif mode == "--check":
        a, b = parse(old), parse(block)
        drift = [f"{k}: README {a.get(k, 'missing')} %, measured {b.get(k, 'missing')} %" for k in sorted(set(a) | set(b))
                 if k not in a or k not in b or abs(a[k] - b[k]) > TOLERANCE]
        if drift:
            sys.exit("coverage block in README.md is out of date (run tools/coverage.py --write):\n  " + "\n  ".join(drift))
        print("README coverage block is current")


if __name__ == "__main__":
    main()
