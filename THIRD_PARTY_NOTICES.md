# Third-party notices

The [MIT License](LICENSE) covers Aureon.video’s original source and documentation. It does not relicense the tools, libraries or data listed here. Keep the applicable copyright, license and attribution files with redistributed copies.

## macOS release 0.4.0

[Download the matching third-party sources](https://github.com/MatthewLopez1990/Aureon.video/releases/download/v0.4.0/Aureon.video-0.4.0-third-party-sources.zip) from the [same release](https://github.com/MatthewLopez1990/Aureon.video/releases/tag/v0.4.0). The ZIP contains the five Qt source modules, FFmpeg, x264, the SQLite amalgamation, build recipes, source digests and notices. The editor’s source and build files are also available at [the version tag](https://github.com/MatthewLopez1990/Aureon.video/tree/v0.4.0).

| Component | Use in this distribution | Terms and records |
| --- | --- | --- |
| **Qt 6.10.2** | Dynamically loaded frameworks and plugins for the desktop UI, media devices, TLS and image formats | [GNU LGPL v3](docs/notices/common/LGPL-3.0-only.txt), [GNU GPL v3](docs/notices/common/GPL-3.0-only.txt), [runtime inventory](docs/notices/macOS/Qt-runtime.tsv) and [bundled attributions](docs/notices/macOS/Qt-third-party.txt) |
| **FFmpeg and ffprobe 9.1** | Separate command-line executables built with GPL components enabled | [GNU GPL v2 or later](docs/notices/common/GPL-2.0.txt) and [FFmpeg license notes](docs/notices/common/FFmpeg.md) |
| **x264 r3222** | Statically linked into the media tools for H.264 encoding. Copyright © 2003–2025 x264 project | [GNU GPL v2 or later](docs/notices/common/x264-COPYING.txt) |
| **SQLite 3.55.0** | Upstream amalgamation, statically linked with loadable extensions disabled | [SQLite public domain dedication](https://www.sqlite.org/copyright.html) |
| **VSCO 2: Community Edition** | Recorded orchestral instruments by Versilian Studios, trimmed, balanced and repacked in `assets/orchestra` for playing scores | [CC0 1.0 public domain dedication](https://creativecommons.org/publicdomain/zero/1.0/), from [sgossner/VSCO-2-CE](https://github.com/sgossner/VSCO-2-CE) |
| **DBS-TIGER** | Trained network by Bingzhe Zhang, Kai Li and Xiaolin Hu that tells music from voices and other sounds, converted to Core ML as `MusicEar.mlmodelc` | [Apache License 2.0](docs/notices/common/Apache-2.0.txt), with an MIT-licensed part and [what was changed](docs/notices/common/DBS-TIGER.md) |
| **zlib** | System library for the Mac media tools | [zlib license](https://zlib.net/zlib_license.html) |

This software is based in part on the work of the Independent JPEG Group. The FFmpeg JPEG routines are supplied without local source modifications. The bundled Qt notices identify additional authors, fonts, data files, codecs and libraries, including the FreeType Project. See [the component record](docs/DEPENDENCIES.md).

## Replacing libraries

The Qt libraries are dynamically linked. You may modify and replace the LGPL components with compatible versions and reverse engineer the application for debugging those modifications. No restriction on that right is intended. The [release guide](docs/RELEASE.md#replace-qt-in-a-local-build) explains how to rebuild or repackage a local copy with a compatible Qt build. Changing a framework invalidates the existing app seal. Only work on a separate copy.

On Mac, choose **Show Package Contents** on the application in Finder and open `Contents/Resources/Notices` to read the text licenses and inventories. The local Windows build keeps a `Notices` folder beside the executable and includes [its own inventory](docs/notices/windows/Qt-runtime.tsv). Linux builds use distribution packages.

## Artwork and services

The Aureon.video name and mark identify this project. No trademark or endorsement rights are granted. The included film artwork was generated for Aureon.video using ChatGPT’s image model. [Prompts and reference relationships](docs/artwork/PROMPTS.md) accompany the images. The editor composites them with its own motion, weather and sound code. Scores are played with the recorded instruments listed above. The only trained model included is DBS-TIGER, listed above. No third-party stock footage or downloaded fonts are included.

Your own footage, uploads, provider credentials and service agreements remain separate from the project license. Consult the [provider guide](docs/PROVIDERS.md) before connecting any service.
