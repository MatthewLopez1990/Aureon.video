#!/bin/bash
# Usage: review-qt.sh [--sources] or review-qt.sh APPLICATION SDK NEW-REPORT-DIRECTORY
# The first form fetches the five audited, pinned source archives. Report generation stays offline.
set -euo pipefail
tools="${TOOLS:-$HOME/Library/Caches/video.aureon.build}"
root="$(cd "$(dirname "$0")/.." && pwd)"
scanner="${QT_ROOT:-$root/build-tools/Qt/6.10.2/macos}/libexec/qtattributionsscanner"
if [[ "${1:-}" == --sources ]]; then
    mkdir -p "$tools/sources" "$tools/attribution"
    cd "$tools/sources"
    while read -r digest file; do
        if [[ ! -e "$file" ]]; then
            curl -fLsS --retry 3 "https://download.qt.io/archive/qt/6.10/6.10.2/submodules/$file" -o "$file"
        fi
        echo "$digest  $file" | shasum -a256 -c -
        tar -xf "$file"
        "$scanner" --silent --output-format json "$tools/sources/${file%.tar.xz}" >"$tools/attribution/${file%%-*}.json"
    done <"$root/scripts/qt-sources.sha256"
    exit
fi
if [[ "$#" != 3 ]];then echo 'Pass the application, Qt SDK, and a new output directory.' >&2; exit 2;fi
test ! -e "$3" && test ! -L "$3" || { echo 'Choose a new report directory.' >&2;exit 1; }
python3 - "$1" "$2" "$tools" "$3" <<'PY'
from pathlib import Path
from collections import defaultdict
import csv, json, os, sys

root, sdk, sources, out = map(Path, sys.argv[1:5])
platform = "macOS" if (root / "Contents").is_dir() else "Windows"
modules = ("qtbase","qtdeclarative","qtimageformats","qtmultimedia","qtsvg")
packages = {}
records = {}
files = {}
edges = defaultdict(set)
for module in modules:
    spdx = json.loads((sdk / "sbom" / (module + "-6.10.2.spdx.json")).read_text())
    records.update({x["Id"]: x for x in json.loads((sources / "attribution" / (module + ".json")).read_text())})
    for item in spdx["packages"]:
        packages[item["SPDXID"]] = item
    owners = {}
    for rel in spdx["relationships"]:
        owner = rel["spdxElementId"]
        other = rel["relatedSpdxElement"].split(":")[-1]
        if rel["relationshipType"] == "CONTAINS":
            owners[other] = owner
        if rel["relationshipType"] in ("DEPENDS_ON","STATIC_LINK","DYNAMIC_LINK"):
            edges[owner].add(other)
    for file in spdx.get("files", []):
        package = owners.get(file["SPDXID"])
        if package in packages:
            files[Path(file["fileName"]).name] = (module, package)

installed = []
runtime = set()
for binary in sorted(root.rglob("*")):
    if binary.is_symlink() or not binary.is_file():
        continue
    plugin = binary.suffix in (".dylib", ".dll")
    framework = binary.name.startswith("Qt") and ".framework/Versions/" in str(binary) and not binary.suffix
    if not plugin and not framework:
        continue
    if binary.name in ("libc++.dll","libunwind.dll"):
        continue
    if binary.name not in files:
        raise SystemExit(f"No matching SDK entry for {binary.name}")
    family, key = files[binary.name]
    package = packages[key]
    license = package["licenseDeclared"]
    if "LGPL-3.0-only" not in license:
        raise SystemExit(f"Review {binary.name} separately, declared {license}")
    installed.append([str(binary.relative_to(root)), family, package["name"], package["versionInfo"], license, key])
    runtime.add(key)

dependencies = set()
pending = list(runtime)
while pending:
    item = pending.pop()
    if item in dependencies or item not in packages:
        continue
    dependencies.add(item)
    pending.extend(edges[item])
aliases = {"BundledPcre2":"pcre2","BundledZLIB":"zlib","BundledLibpng":"libpng",
           "BundledLibjpeg":"libjpeg","BundledLibjpeg16bits":"libjpeg","BundledLibjpeg12bits":"libjpeg",
           "BundledFreetype":"freetype","BundledHarfbuzz":"harfbuzz-ng","BundledTLSF":"tlfs"}
ids = set()
for key in sorted(dependencies):
    name = packages[key]["name"]
    if "_Attribution_" in name:
        ids.add(name.split("_Attribution_",1)[1])
    elif name in aliases:
        ids.add(aliases[name])
if not installed or "libwebp" not in ids or "libjpeg" not in ids:
    raise SystemExit("Missing runtime or image codec attributions")
absent = ids - set(records)
if absent:
    raise SystemExit("Missing source attributions " + str(sorted(absent)))
out.mkdir(parents=True, exist_ok=True)
with (out/"Qt-runtime.tsv").open("w",encoding="utf-8",newline="") as target:
    writer=csv.writer(target, delimiter="\t", lineterminator="\n")
    writer.writerow(["Relative path","Qt source module","SDK component","SDK version","Declared licenses","SPDX identifier"])
    writer.writerows(installed)
with (out/"Qt-third-party.txt").open("w",encoding="utf-8") as text:
    print(f"Qt 6.10.2 runtime notices for {platform}", file=text)
    print("Attribution records from the matching Qt sources and SDK bills of materials.", file=text)
    for code in sorted(ids):
        record = records[code]
        print("\n"+"="*72+"\n"+record["Name"],file=text)
        print(record.get("Homepage",""),file=text)
        print("License",record["LicenseId"],file=text)
        print(record.get("Copyright",""),file=text)
        for file in [record.get("CopyrightFile"),record.get("LicenseFile"),*record.get("LicenseFiles",[])]:
            if file:
                path=Path(file).resolve()
                if not path.is_relative_to((sources/"sources").resolve()):
                    raise SystemExit("Attribution source outside the downloaded modules")
                print(path.read_text(encoding="utf-8",errors="replace"),file=text)
print(platform, len(runtime), "Qt components and",len(ids),"attributions")
print("IDs", " ".join(sorted(ids)))

PY
