#!/usr/bin/env python3
"""Package the JAR that passed CI; never rebuild or bundle a renderer/native runtime."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import xml.etree.ElementTree as ET
import zipfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--commit", required=True)
parser.add_argument("--run-url", required=True)
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
output = root / "build/release"
output.mkdir(parents=True, exist_ok=True)
version = next(line.split("=", 1)[1].strip() for line in (root / "gradle.properties").read_text().splitlines() if line.startswith("mod_version="))
jar = root / f"build/libs/PrismaNativeEngine-{version}.jar"
packs = sorted((root / "dist").glob("PrismaNative-*.zip"))
reports = [ET.parse(p).getroot() for p in (root / "build/test-results/test").glob("TEST-*.xml")]
totals = {name: sum(int(report.attrib[name]) for report in reports)
          for name in ("tests", "failures", "errors", "skipped")}
if not jar.is_file() or len(packs) != 4 or not totals["tests"] or any(totals[k] for k in ("failures", "errors", "skipped")):
    raise SystemExit("Release requires the tested JAR, four packs and passing JUnit XML")
for source in [jar, *packs]:
    shutil.copyfile(source, output / source.name)
with zipfile.ZipFile(output / f"PrismaNative-Sample-Packs-{version}.zip", "w", zipfile.ZIP_DEFLATED) as archive:
    for source in packs:
        archive.write(source, source.name)
    for name in ("README.md", "THIRD_PARTY_NOTICES.md"):
        archive.write(root / name, name)
evidence = {"version": version, "sourceCommit": args.commit, "ciRun": args.run_url, "junit": totals,
            "androidCompilerReport": "validation/android-shaderc-2026-10-31.json",
            "minecraftRenderingTested": False, "androidLwjglJniTested": False,
            "gpuPerformanceTested": False}
(output / "build-evidence.json").write_text(json.dumps(evidence, indent=2) + "\n")
with zipfile.ZipFile(output / f"PrismaNative-Validation-{version}.zip", "w", zipfile.ZIP_DEFLATED) as archive:
    for name in ("reports/tests/test", "test-results/test", "native-smoke"):
        for source in sorted((root / "build" / name).rglob("*")):
            if source.is_file() and "binary" not in source.parts:
                archive.write(source, str(source.relative_to(root / "build")))
    for source in sorted((root.parent / "docs/validation").glob("*")):
        archive.write(source, "validation/" + source.name)
    for name in ("README.md", "THIRD_PARTY_NOTICES.md", "samples/templates/ATTRIBUTION.txt",
                 "samples/templates/UPSTREAM-LICENSE.txt"):
        archive.write(root / name, name)
    for source in (root / "build").glob("spirv-validation*.json"):
        archive.write(source, "reports/" + source.name)
    archive.write(output / "build-evidence.json", "build-evidence.json")
assets = sorted(path for path in output.iterdir() if path.name != "SHA256SUMS")
(output / "SHA256SUMS").write_text("".join(hashlib.sha256(path.read_bytes()).hexdigest()
                                        + "  " + path.name + "\n" for path in assets))
print(f"Packaged {len(assets)} assets from {args.commit}; {totals['tests']} passing JUnit tests")
