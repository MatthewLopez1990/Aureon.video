# Build and check Aureon.video

[Documentation](README.md) · [Mac](#build-on-a-mac) · [Windows](#windows-x64-from-the-same-mac) · [Debian](#debian-13) · [Core only](#core-without-qt) · [Mac DMG](RELEASE.md)

Run commands from the repository root. Use a local developer directory with free disk space. Keep the checkout and output outside cloud-synced folders. File providers can attach Finder metadata to app bundles or change a live project database. The initial dependency downloads need a connection. Editing, sample generation and the default tests can run offline. Use a new output directory for each package or example run.

## Build on a Mac

The tested host was an M4 Mac mini with Xcode 27.2, Apple Clang 21, Swift 6.4.2 and macOS 27.2.1. Use an SDK with FoundationModels and ImagePlayground. The two Apple helper executables check OS and model availability when requested. Desktop builds require Qt 6.8 or later. The Mac and Windows packages were built with 6.10.2.

Install Python 3, uv, pkg-config, Homebrew x264 and a development FFmpeg with ffprobe, x264, libvpx and libopus. The extended tests use those extra encoders to create inputs. The two programs shipped inside the Mac bundle are built separately with narrower capabilities.

```sh
scripts/build-mac.sh --setup
scripts/build-mac.sh --check
scripts/build-mac.sh
scripts/test-mac.sh
open build/Aureon.video.app
```

For a local single-architecture bundle with its own FFmpeg binaries, run the two additional steps below. For a **universal disk image** follow the [release guide](RELEASE.md) instead.

```sh
scripts/media-mac.sh
scripts/package-mac.sh "$HOME/Library/Developer/Aureon.video/New/Aureon.video.app"
```

Setup prepares an isolated Python environment with CMake 4.2.3, Ninja 1.13.2, aqtinstall 3.3.0 and clang-format. It fetches the Qt modules and verifies the SQLite 3.55.0 archive before compiling a static library. Keep the Qt SDK at the default nonhidden path in `build-tools` or supply `QT_ROOT`. The Qt helper executables must match the target version. Enable Qt’s WebP plugin to decode [the bundled sample images](artwork/README.md). The Mac package also uses the GIF plugin for the install walkthrough.

`scripts/test-mac.sh` runs the mock YouTube callback test with loopback access only, then denies all networking and checks that even loopback is blocked for the rest of the suite. It runs QML lint and CTest. Temporary homes, caches, credentials and projects are separate from user data. Some native windows appear during the tests. An unavailable on-device writer is reported as skipped.

The packaging script uses `macdeployqt`, removes unused optional style imports, follows the remaining framework links, includes the system helpers, art and the two FFmpeg executables, and checks the actual package with no SDK or Homebrew access. Set `MEDIA_TOOLS` to the directory with the two standalone binaries if built outside the default location. No distribution certificate is required for these local checks.

To exercise the release media binaries with the developer test harness, place copies of the two tools next to the test executables, then run the suite. Test fixture creation can still use the separately installed developer FFmpeg. To reproduce the optional MLT trial, install the avformat development files, run `scripts/build-mac.sh --setup-mlt`, then `scripts/check-engine.sh`.

### Instrumented build

```sh
export BUILD_DIR=build-checked
export LLVM_PROFILE_FILE="$PWD/build-checked/profiles/%m-%p.profraw"
mkdir -p build-checked/profiles
scripts/build-mac.sh -DCMAKE_BUILD_TYPE=RelWithDebInfo -DAUREON_SANITIZE=ON \
  -DCMAKE_CXX_FLAGS="-fprofile-instr-generate -fcoverage-mapping"
ASAN_OPTIONS=halt_on_error=1:detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 scripts/test-mac.sh
unset BUILD_DIR LLVM_PROFILE_FILE
```

Address and undefined-behavior instrumentation cover the C++ builds. LeakSanitizer is disabled. Third-party media processes, Qt frameworks and Swift system APIs are outside that instrumentation.

## Windows x64 from the same Mac

Use the native build above to create the fixtures and Qt host tools. Install NASM and pkg-config on the build host. The cross-build script uses LLVM-MinGW with the UCRT, Qt for Windows LLVM-MinGW, the host's matching Qt code generators and the verified SQLite amalgamation. The Windows media build compiles x264 and zlib from pinned archives. The cross-build does not run target tools on the host.

```sh
scripts/build-windows.sh --setup
scripts/media-windows.sh
scripts/build-windows.sh
scripts/package-windows.sh "$PWD/output/Windows/Aureon.video"
```

The scripts use `$HOME/Library/Caches/video.aureon.build` for downloaded toolchains and sources. Set `TOOLS`, `WINQT`, `MINGW` and `WIN_FFMPEG` for alternate locations. The packager copies the Basic style, runtime plugins and the transitive DLL imports. Distribute the whole portable directory together if distribution is later authorized.

Start the portable build with `Aureon.video.exe`. If the picker stays blank on a machine with limited graphics support, open `Launch with software rendering.cmd` in the same folder. It switches only that session’s Qt interface to software rendering. Keep the whole directory together.

For native validation, extract the folder to a path with spaces on an x64 Windows machine without developer tools. Test both bundled examples and a real user-selected file. Confirm Unicode paths, sound, focus, scaling, detachment, hardware display changes and credential storage. Use an empty test account and a disposable local project. These hardware checks remain open after the Wine smoke tests.

## Debian 13

The tested architecture was arm64. Build in a Debian 13 environment with the development packages below. Other distributions may split QML imports differently.

```sh
sudo apt-get install cmake g++ ninja-build libsqlite3-dev ffmpeg qt6-base-dev qt6-declarative-dev \
  qt6-multimedia-dev qt6-svg-dev qt6-qpa-plugins qt6-image-formats-plugins fonts-dejavu-core \
  qml6-module-qtcore qml6-module-qtqml qml6-module-qtqml-models qml6-module-qtqml-workerscript \
  qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-templates \
  qml6-module-qtquick-layouts qml6-module-qtquick-window qml6-module-qtquick-dialogs \
  qml6-module-qtquick-shapes qml6-module-qtquick-effects qml6-module-qt-labs-folderlistmodel
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ctest --test-dir build --timeout 200 --output-on-failure
scripts/package-debian.sh
```

The Debian packager installs only into a temporary staging root. It creates a .deb for the current architecture with a desktop entry and an `aureon-video` launcher. For network isolation on compatible Linux hosts, run CTest through `unshare --user --map-root-user --net`. The optional X11 tests use Xvfb and xauth. Use a running Secret Service implementation and `libsecret-tools` for optional stored connections.

## Core without Qt

```sh
cmake -S . -B build-core -DAUREON_CORE_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-core
ctest --test-dir build-core --output-on-failure
```

## Reproduce and move example films

```sh
scripts/test-mac.sh demo "$PWD/output/NewGoldenHour"
build/make_examples "$PWD/build/fixtures/Golden Hour.mov" "$PWD/output/NewExamples" rain
build/make_examples "$PWD/build/fixtures/Golden Hour.mov" "$PWD/output/NewExamples" apple
build/verify_movie "$PWD/output/NewExamples/Before the Rain.mp4" 0 288 --rain
build/verify_movie "$PWD/output/NewExamples/First Snow.mp4" 0 288 --winter
```

Use `winter` in place of `apple` to create the fox example with the deterministic planner on a machine without the Apple model. The example tool preserves the proposed cards as version 1 and explicitly edits framing and timing for the three cinematic shots. Test relocation on a disposable project copy with `build/move_check COPY.aureon 288 NEW.mp4`. Use 192 for the trimmed Golden Hour example. This check writes a marker, undoes it, makes a backup, reopens and exports. It intentionally creates two new revisions.

## Release checks

- Run the installed application with `--measure-startup`, `--verify-sample` and `--verify-example` separately. Expect PICKER_READY, SAMPLE_OK and EXAMPLE_OK. The developer packages are built with CTest probes enabled.
- Use `scripts/test-mac.sh benchmark /path/to/Aureon.video.app/Contents/MacOS/Aureon.video` for warm launches, recent opens and the single-clip timeline tests. Use `build/launch_probe APP 30 --fresh` for fresh profiles and `APP --measure-idle` for the Mac footprint. See [verification](VERIFICATION.md) for the extended workloads.
- Run `scripts/review-qt.sh --sources` once with the matching SDK and sources. Pass an assembled application directory, the target Qt SDK directory and a fresh report directory to `scripts/review-qt.sh`. Compare the resulting Qt table and attribution file with the correct directory in [notices](notices/). Resolve differences before rebuilding the package.
- Review [the dependency record](DEPENDENCIES.md) and [provider setup](PROVIDERS.md). Public distribution, account enrollment, vendor billing and deployment of the optional broker are outside the local build.

## Optional account check on a Mac

The default build and automated suite use no live media requests. The [connected check](../tests/LiveMedia.cpp) is a separate developer-only build option, `AUREON_MANUAL_MEDIA_CHECK`. The distribution build forces it off and checks the executable for the test switch. Keep it off when building for anyone else.

The manual check exercises one generated reference and one three-second silent take using an isolated project and the Mac user’s saved connections. It requires explicit permission for both plan usage and the API charge. It checks the unit rate and request estimate and records a one-use marker before dispatch. Review the original provider receipt on interruption. Treat its settings, generated media, and project history as private data. Never upload that folder with a release.

## Extended timing fixtures

The full runs are deliberate developer actions. They use silent stereo audio to exercise the hardware clock. On Mac, run them on a visible display with an available 48 kHz stereo device. The two long checks together take about 35 minutes. Use an empty destination folder each time.

```sh
dir="$PWD/build/measurement-fixtures"
mkdir -p "$dir"
clip="$PWD/build/fixtures/Golden Hour.mov"
ffmpeg -v error -n -i "$clip" -vf scale=1920:1080 -af volume=0 -c:v libx264 -crf 14 -preset veryfast -c:a pcm_s16le -ar 48000 "$dir/a.mov"
ffmpeg -v error -n -i "$clip" -vf hflip,scale=1920:1080 -af volume=0 -c:v libx264 -crf 14 -preset veryfast -c:a pcm_s16le -ar 48000 "$dir/b.mov"
ffmpeg -v error -n -i "$clip" -vf fps=30000/1001 -af volume=0 -c:v libx264 -crf 14 -preset veryfast -c:a pcm_s16le -ar 48000 "$dir/rate.mov"
profile='(version 1) (allow default) (deny network*)'
/usr/bin/sandbox-exec -p "$profile" build/stress_probe "$dir/a.mov" "$dir/b.mov" "$dir/open" open
/usr/bin/sandbox-exec -p "$profile" build/stress_probe "$dir/a.mov" "$dir/b.mov" "$dir/play" play
/usr/bin/sandbox-exec -p "$profile" build/sync_probe "$dir/rate.mov" 1800
```

The stress probe reads the visible frame IDs on the lower layer after 100 randomized ruler clicks. Its playback mode counts distinct scene-synchronized window swaps. The fractional probe checks each delivered frame against the exact interval of the audio clock and reports hardware fallback separately.
