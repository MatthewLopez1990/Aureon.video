#!/bin/bash
# Check every tracked local documentation link and fragment without sending content anywhere.
set -euo pipefail
cd "$(dirname "$0")/../.."
python3 - "${1:-}" <<'PY'
from html import unescape
from pathlib import Path
from subprocess import check_output
from urllib.parse import unquote, urlsplit
import re, sys
root = Path.cwd().resolve()
if (root/".git").exists():
    files = check_output(["git","ls-files","-z","--cached","--others","--exclude-standard"]).decode().strip("\0").split("\0")
    included = set(map(Path, files))
else:
    included = {p for p in Path(".").rglob("*") if p.is_file()}
docs = sorted(p for p in included if p.suffix == ".md" and p.exists())
issues = []
checked = 0
def anchors(path):
    result = set()
    for text in re.findall(r"^#+ (.*)$", path.read_text(), flags=re.M):
        label = re.sub(r"[^\w -]", "", text.lower()).strip().replace(" ", "-")
        result.add(label)
    return result
for path in docs:
    if "notices" in path.parts:
        continue
    source = re.sub(r"```.*?```","",path.read_text(),flags=re.S)
    for target in re.findall(r'(?:\]\(|href="|src=")([^"\s)]+)',source):
        url = urlsplit(unescape(target))
        if url.netloc or url.scheme:
            continue
        dest = (path.parent / unquote(url.path)).resolve() if url.path else path.resolve()
        checked += 1
        if not dest.is_relative_to(root) or not dest.exists() or (dest.is_file() and dest.relative_to(root) not in included):
            issues.append(f"{path} links outside the source tree or to a missing file {target}")
        elif url.fragment and unquote(url.fragment) not in anchors(dest):
            issues.append(f"{path} links to a missing heading {target}")
version = re.search(r'project\(Aureon VERSION ([0-9.]+)',Path('CMakeLists.txt').read_text()).group(1)
if sys.argv[1] and version != sys.argv[1]:
    issues.append(f"Expected {sys.argv[1]}, found {version} in CMake")
readme = Path('README.md').read_text()
for entry in ('LICENSE','CONTRIBUTING.md','docs/README.md','docs/assets/install.gif','docs/editor.png','docs/GETTING-STARTED.md','docs/BUILD.md','SECURITY.md'):
    if entry not in readme or not Path(entry).is_file():
        issues.append("Missing README destination "+entry)
changelog = Path('CHANGELOG.md').read_text()
latest = next((line for line in changelog.splitlines() if line.startswith('## ')), '')
download = version
if latest.startswith(f'## {version} (local build)'):
    # A local DMG must never be advertised as a GitHub download.
    published = re.search(r'^## \[(\d+\.\d+\.\d+)\]\(https://github.com/MatthewLopez1990/Aureon.video/releases/tag/v\1\)', changelog, re.M)
    if not published or f'Local build [{version}](CHANGELOG.md)' not in readme:
        raise SystemExit('Document the local build and last published release.')
    download = published.group(1)
    if tuple(map(int,download.split('.'))) >= tuple(map(int,version.split('.'))):
        issues.append('Local version must follow the last published release')
    print(f'Local build {version}. Checking GitHub downloads for {download}.')
elif f'releases/tag/v{version})' not in latest:
    issues.append("Changelog needs the new release tag")
prefix=f"releases/download/v{download}/"
for doc, asset in [('README.md','macOS-universal.dmg'),('docs/README.md','macOS-universal.dmg'),
                   ('docs/INSTALL.md','macOS-universal.dmg'),('README.md','examples.zip'),
                   ('THIRD_PARTY_NOTICES.md','third-party-sources.zip')]:
    contents = Path(doc).read_text()
    if download != version and f'releases/download/v{version}/' in contents:
        issues.append(f'{doc} links to an unpublished local build')
    if prefix+f"Aureon.video-{download}-{asset}" not in contents:
        issues.append(f"{doc} needs its {download} {asset} link")
if prefix+'SHA256SUMS.txt' not in Path("docs/INSTALL.md").read_text():
    issues.append("Installation guide needs the matching checksums")
if issues:
    raise SystemExit("\n".join(issues))
print(f"Verified {checked} links and anchors across {len(docs)} Markdown files for {version}.")
PY
