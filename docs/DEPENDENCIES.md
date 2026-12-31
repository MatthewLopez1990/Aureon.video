# Component record for 0.4.0

[Documentation](README.md) · [Third-party notices](../THIRD_PARTY_NOTICES.md) · [Release instructions](RELEASE.md)

## What runs on a Mac

Aureon uses Qt’s shared libraries and plugins, an embedded SQLite database and two separate command-line media programs. The Swift helpers use system frameworks only when requested. The application includes the sample images and audio it needs and does not install a background service.

| Dependency | Configuration and provenance |
| --- | --- |
| [Qt 6.10.2](https://doc.qt.io/qt-6/licensing.html) | Dynamic Qt Quick Controls Basic UI. Cocoa, native Darwin multimedia, Secure Transport, GIF, JPEG, SVG and WebP plugins. The distribution uses Qt’s LGPLv3 option. |
| [SQLite 3.55.0](https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip) | The [build script](../scripts/sqlite-mac.sh) verifies the SHA3-256 digest and compiles with `SQLITE_OMIT_LOAD_EXTENSION`. |
| [FFmpeg 9.1](https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz) | The release archive was checked against the FFmpeg signing key. [Shared flags](../scripts/media-options.sh) disable networking, device access and protocol autodetection. Only file and pipe protocols are enabled. |
| [x264 r3222](https://code.videolan.org/videolan/x264/-/tree/b35605ace3ddf7c1a5d67a2eb553f034aef41d55) | Built from a pinned source revision for each architecture and linked statically into FFmpeg and ffprobe. The [universal media build](../scripts/release/media.sh) uses Apple’s system zlib. |
| [VSCO 2: Community Edition](https://github.com/sgossner/VSCO-2-CE) | Recorded orchestral instruments by Versilian Studios, CC0 1.0. [The packing script](../scripts/make-orchestra.py) trims, balances and encodes them into `assets/orchestra`, which is built into the app. |
| [DBS-TIGER](https://huggingface.co/JusperLee/DBS-TIGER-DnR) | The network that hears which part of a shot’s sound is music, Apache License 2.0. [The conversion script](../scripts/make-music-ear.py) keeps the way to the music and writes `assets/ear/MusicEar.mlmodelc` for Apple’s [Core ML](https://developer.apple.com/documentation/coreml). It runs on your Mac and is used by Mac builds only. |
| Swift and OS frameworks | The helpers use [Foundation Models](https://developer.apple.com/documentation/foundationmodels/) and [Image Playground](https://developer.apple.com/documentation/imageplayground/imageplaygroundviewcontroller). System models, frameworks, credential stores and fonts come from the OS. |

The media executables report GPL version 2 or later. Delivery includes H.264 with stereo AAC in MP4 or linear PCM in MOV. MJPEG frames and 16-bit PCM are used for previews. The packaged app uses native Qt multimedia for audio. The Qt FFmpeg plugin is excluded. See [FFmpeg’s licensing page](https://ffmpeg.org/legal.html) for details, including codec considerations for distributors.

The Mac editor links Apple's [Speech](https://developer.apple.com/documentation/speech) and [AVFoundation](https://developer.apple.com/documentation/avfoundation) system frameworks for live, on-device dictation. Vertical framing checks use the macOS Vision and Core Graphics frameworks on sampled frames. Only the editor is signed with the [audio input entitlement](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.security.device.audio-input). This feature adds no bundled speech model or remote transcription service.

## Optional writing clients

The installer does not bundle the Codex or Claude Code executables. A user who chooses these integrations supplies an official installation. The editor uses the [Codex app-server protocol](https://learn.chatgpt.com/docs/app-server) over standard input and output and the [Claude Agent SDK command-line interface](https://code.claude.com/docs/en/headless). Each runs in its own Aureon profile. Local editing and the manual browser workflow need neither executable. Check [provider setup](PROVIDERS.md#writing-and-images) before configuring an account.

## Qt inventory

The [Mac table](notices/macOS/Qt-runtime.tsv) lists 47 runtime files and the [Windows table](notices/windows/Qt-runtime.tsv) lists 49. Each table maps binary names to the SDK’s component, version, declared license options and SPDX identifier. The [Mac](notices/macOS/Qt-third-party.txt) and [Windows](notices/windows/Qt-third-party.txt) attribution records include the third-party libraries, data and headers referenced by those components. The tables exclude development tools and the Qt private interface used by one display test.

Run [the audit script](../scripts/review-qt.sh) with [the pinned sources](../scripts/qt-sources.sha256) to regenerate the records. A missing component or an unexpected direct license stops the audit. Review each plugin change and repeat the audit on the assembled package. Preserve the LGPL and GPL texts and the corresponding sources. See [Qt’s LGPL obligations](https://www.qt.io/development/open-source-lgpl-obligations).

## Other builds and development tools

- **Windows x64** uses [LLVM-MinGW 20261215](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215), the UCRT, Qt 6.10.2 with Windows Media Foundation and Schannel, static SQLite, and separate FFmpeg tools with x264 and zlib 1.4. Keep the LLVM and zlib notices with the portable directory.
- **Debian 13 arm64** uses distribution packages for Qt 6.8, SQLite, FFmpeg and fonts. Check installed licenses in `/usr/share/doc`. Optional secret storage needs libsecret-tools and a running Secret Service.
- **The [Go broker](../broker/)** uses the standard library and targets Go 1.23 or later. Its executable, vendor keys and deployment are separate from the desktop download.
- **Build tools** include CMake, Ninja, aqtinstall, NASM, pkg-config, Xcode, Python, dmgbuild, ds-store and mac-alias. They do not ship in the Mac application. MLT 7.42.0 was used for an [engine comparison](VERIFICATION.md#engine-trial) and is excluded from the runtime.

For redistribution, review any changes to dependencies, third-party notices, platform agreements, source delivery and codec licensing in your target markets. The MIT terms apply to Aureon’s own code and documentation.
