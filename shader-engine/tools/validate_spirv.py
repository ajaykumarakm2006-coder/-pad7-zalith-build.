#!/usr/bin/env python3
"""Run the independent SPIR-V validator on emitted compiler smoke artifacts."""
import argparse
import json
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--root", type=Path, required=True)
parser.add_argument("--validator", default="spirv-val")
parser.add_argument("--report", type=Path)
args = parser.parse_args()
files = sorted(args.root.rglob("*.spv"))
if not files:
    raise SystemExit("No SPIR-V modules found; run the shaderc smoke tests first")
results = []
for path in files:
    result = subprocess.run([args.validator, "--target-env", "vulkan1.2", str(path)], capture_output=True, text=True)
    results.append({"module": str(path.relative_to(args.root)), "passed": result.returncode == 0,
                    "diagnostic": result.stdout + result.stderr})
if args.report:
    args.report.write_text(json.dumps(results, indent=2) + "\n")
for result in results:
    print(("PASS " if result["passed"] else "FAIL ") + result["module"])
    if result["diagnostic"]:
        print(result["diagnostic"])
raise SystemExit(0 if all(result["passed"] for result in results) else 1)
