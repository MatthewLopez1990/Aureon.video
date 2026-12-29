# Prepare a Mac release

[Documentation](README.md) · [Build guide](BUILD.md) · [Test record](VERIFICATION.md) · [Dependencies](DEPENDENCIES.md)

Aureon uses the version declared in [CMakeLists.txt](../CMakeLists.txt). The Mac download is a universal disk image. A local build stays on your machine. The explicit distribution mode submits signed artifacts to Apple for notarization. Publishing on GitHub is a separate maintainer action.

## Start a new iteration

1. Change the project version in CMake and update the current download links in [the README](../README.md), [documentation index](README.md), [installation instructions](INSTALL.md) and [third-party notices](../THIRD_PARTY_NOTICES.md).
2. Write [release notes](../CHANGELOG.md) for the changes users will see. Keep earlier entries intact. Check the dependency inventory and record the new verification results.
3. Run `tests/release/check-docs.sh` with the new numeric version to catch stale links before building. Use a fresh destination for every release and keep previous tags and checksums unchanged.

The steps below cover [setup](#1-prepare-a-mac), [tests](#2-test-the-editor), [signing](#3-make-the-disk-image), [downloads](#4-prepare-projects-and-sources) and [publishing](#5-review-signing-and-publish).

For a local-only iteration, mark the first changelog heading `## X.Y.Z (local build)`, link the version to the changelog under **Local build** in the README, and keep all GitHub download links on the most recent published release. The documentation check validates both versions. Switch to tagged release notes and matching links only when publishing.

## 1. Prepare a Mac

Use a local checkout, Xcode with the Apple frameworks in the [build guide](BUILD.md), a working command line developer toolchain, Python 3.13 via uv, pkg-config, NASM and a full development FFmpeg with ffprobe. Use the official universal Qt 6.10.2 SDK. The disk-image tools require a current macOS build host. The editor targets macOS 13.0 and later.

Run the following from the repository root. The setup commands fetch pinned dependencies and the matching Qt sources. The media build downloads the pinned archives if absent.

```sh
scripts/build-mac.sh --setup
scripts/build-mac.sh --check
scripts/release/dmg.sh --setup
scripts/review-qt.sh --sources
scripts/release/media.sh
```

## 2. Test the editor

```sh
scripts/build-mac.sh
scripts/test-mac.sh
tests/release/check-docs.sh
```

Run the [instrumented suite](BUILD.md#instrumented-build) and the [additional acceptance checks](ACCEPTANCE.md) relevant to your changes. The local broker tests never need live credentials.

## 3. Make the disk image

Use a fresh destination. Both modes build arm64 and x86_64 slices of the editor, SQLite and both Swift helpers. They collect Qt frameworks and plugins, add the media executables and licenses, and audit the installed Qt inventory.

### Local testing

The default mode creates an ad hoc build ending in `-local.dmg`. This tests local operation only. A successful developer launch cannot establish that a browser download will pass Gatekeeper.

```sh
release="$HOME/Library/Developer/Aureon.video/ReleaseCheck"
scripts/release/prepare-mac.sh "$release/Local"
```

### Distribution through GitHub

The maintainer needs a valid **Developer ID Application** signing identity with its private key, a saved `notarytool` Keychain profile and authorization to submit the app and DMG to Apple. Use `security find-identity -v -p codesigning` to locate the exact identity name. An Apple Development certificate is for development only. Set the following values in your current shell. The profile name refers to a Keychain entry. Keep account secrets and certificates out of the checkout.

```sh
release="$HOME/Library/Developer/Aureon.video/ReleaseCheck"
export AUREON_DEVELOPER_ID='Developer ID Application: Your Organization (TEAMID)'
export AUREON_NOTARY_PROFILE='your-saved-profile-name'
scripts/release/prepare-mac.sh "$release/Mac" --distribution
```

The preflight confirms that the named identity is available and Apple accepts the profile. To use a particular local signing keychain, set `AUREON_SIGNING_KEYCHAIN` to its path. The default is the user’s Keychain search list.

### Sign on a separate trusted Mac

For a team that keeps its signing key on a dedicated host, set `AUREON_SIGNING_HELPER` to the absolute path of an owner-controlled executable outside the repository. Leave it unset for local signing. The signing key stays on the signing host. The build machine still needs the saved notary profile.

| Helper invocation | Required behavior |
| --- | --- |
| `check` | Confirm the expected identity, private key, and host are available. Exit with a nonzero status on failure. |
| `app /absolute/path/Aureon.video.app` | Sign nested plugins, frameworks, helpers and the app, in that order. Return the signed bundle at the same path. |
| `dmg /absolute/path/…dmg` | Sign the disk image with a secure timestamp and return it at the same path. |

Verify the host key and the transferred file digest before signing. Restrict the helper to trusted build inputs. Run [seal.sh](../scripts/release/seal.sh) with `--distribution` on the signing Mac. It accepts a matching Keychain identity and needs no notarization credentials. The local release process independently checks the returned identity, signature and timestamp before submitting anything to Apple.

Keep [seal.sh](../scripts/release/seal.sh) and [Microphone.entitlements](../scripts/release/Microphone.entitlements) together on the signing Mac. Update its copies whenever these files change. An older `seal.sh` leaves new helper programs without a Developer ID signature. Only the main application requests audio input. Both slices must have the microphone and speech privacy descriptions, and the [application check](../tests/release/check-app.sh) verifies the signed entitlement. The UI speech test uses a simulated microphone. Test live dictation separately on a consenting user’s Mac.

Distribution mode signs the nested code and app with the hardened runtime and secure timestamps. It submits a ZIP of the signed application, checks Apple's acceptance and staples the app ticket before making the disk image. It then signs, submits, staples and verifies the disk image itself. The final distribution filename is produced only after the installed copy passes the checks. Review `app-notary.plist` and `dmg-notary.plist` and the Apple notary logs before publishing. If a submission is interrupted, check its status with Apple before repeating it.

The [artwork tool](../tools/InstallArtwork.cpp) draws a 680 × 410 Finder background at two resolutions and the 80-frame drag guide. The real disk shows the application and an Applications link. Opening the app on this read-only disk plays the guide. The copied app opens to Projects. After an artwork change, review the new GIF, replace `docs/assets/install.gif` and rebuild so the embedded guide and the repository agree.

The [disk test](../tests/release/check-dmg.sh) verifies a disposable copy of the DMG, mounts it read-only, inspects Finder metadata, confirms the animation advances, copies the app into a folder containing spaces and ejects the disk. It deletes the disposable installer before relaunching the app with Launch Services. The original DMG stays intact. The [app test](../tests/release/check-app.sh) checks both architectures of every executable and library, minimum OS versions, signatures, notice files and dependency paths. It exercises the picker, three-step connections guide, Window controls, every built-in instrument and both sample exports offline on each runnable architecture. The setup check uses an empty profile, verifies the provider choices, opens Color Footage and detaches and reattaches the timeline. It exits without a key, a generation or a spending allowance. The distribution check also requires a Developer ID signature, a valid stapled ticket and successful Mac policy assessments. Rosetta coverage should be identified explicitly.

Do not change the bundle after sealing it. In particular, setting Finder metadata on the application to hide its extension invalidates strict verification on some systems. The disk layout leaves that preference to Finder. Keep the loose build in a local, unsynced directory. If a file provider adds Finder information to bundles, rebuild outside that folder. Move the verified DMG for distribution. See [Apple’s code-signing guidance](https://developer.apple.com/library/archive/qa/qa1940/_index.html).

## 4. Prepare projects and sources

Use the native developer build from step 2 for the example and verification tools. Each directory must be new. The `winter` action uses Quick plan. Use `apple` instead for a supported on-device shot plan. Both paths revise the plan and keep the earlier directions in history.

```sh
version="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' build/CMakeCache.txt)"
sample="$PWD/build/fixtures/Golden Hour.mov"
scripts/test-mac.sh demo "$release/Practice"
build/make_examples "$sample" "$release/Films" rain
build/make_examples "$sample" "$release/Films" winter
scripts/release/stage-mac.sh "$release/Mac" "$release/Practice" "$release/Films" "$release/Assets"
```

The [staging script](../scripts/release/stage-mac.sh) assembles the signed DMG, examples ZIP, third-party sources ZIP and SHA-256 checksums. The upload folder appears only after all four downloads pass [verification](../tests/release/check-downloads.sh). Check the extracted projects for personal information and unexpected files. The archive test also decodes all three movies and tests a disposable edit, save, reopen and export for each project.

## Replace Qt in a local build

The app dynamically loads Qt. Use a compatible universal SDK with the same module set. The [source archive](../THIRD_PARTY_NOTICES.md) includes qtbase, qtdeclarative, qtmultimedia, qtsvg and qtimageformats. Use [Qt’s macOS build guide](https://doc.qt.io/qt-6/macos-building.html) for the base and build the other modules against it with the same deployment target. Keep a copy of your modifications and the original notices.

Set `QT_ROOT` to the new SDK prefix. Use an empty `BUILD_DIR`, run `scripts/release/build-app.sh` and run `scripts/package-mac.sh` with `MEDIA_TOOLS` set to the directory containing the universal media executables. The SDK needs macdeployqt and the QML tools. If you replace compatible framework binaries inside an existing local test copy, run `scripts/release/seal.sh /path/to/copy/Aureon.video.app` to refresh the ad hoc seals. Verify the copy before testing. A modified SDK may require a new inventory to distribute the resulting app.

## 5. Review signing and publish

**Check the exact download.** Download all four assets from the GitHub draft into a new folder, then run the following check. For a separate hands-on check, use a Mac that has never opened the app. Download in a browser, copy the app in Finder, eject, delete the DMG and launch the copy twice from Applications with the network disconnected. Check the [installation guidance](INSTALL.md) against the observed behavior.

```sh
tests/release/check-downloads.sh "$release/Downloaded" "$version"
```

[Negative tests](../tests/release/distribution-policy.sh) accept a local-only DMG and its version and confirm that ad hoc signatures, missing credentials and mistyped flags fail closed. See Apple’s [distribution packaging](https://developer.apple.com/documentation/xcode/packaging-mac-software-for-distribution), [notarization](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution) and [trusted execution diagnostics](https://developer.apple.com/forums/thread/706442).

**GitHub.** Confirm the remote, intended version, repository visibility and exact commit with the owner. Tag that tested commit as `v<version>` and push the branch and tag. Follow [GitHub’s release guide](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository) to create a draft against the existing tag. Attach the four files, add the install animation and list the architecture, signing status, checks and known limits. Review the draft and publish it when authorized. Download all four files into an empty folder, verify checksums and rerun the disk and archive checks.
