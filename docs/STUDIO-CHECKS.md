# Development checks for tracks, motion and the workspace

[Editing guide](STUDIO.md) · [Editing tools and test links](TOOLS.md) · [Build instructions](BUILD.md) · [Release checks](VERIFICATION.md)

These checks were made on development builds on an Apple silicon Mac running macOS 27.2.1 with Qt 6.10.2. They were made during December 2026, on the code that became 0.1.0. The 0.1.0 installer has its own [test and signing record](VERIFICATION.md).

## Workspace

- The [appearance checks](../tests/AppearanceWindow.cpp) cover all four palettes, reading contrast, live preview, cancellation, reset, persistence, a floating viewer, skimming, hiding and clearing thumbnails, and keyboard access to the last of eight projects. They also open Motion Studio on a blank cut and check that no job starts.
- The same film frame was captured in all four palettes with the Mac Metal renderer. A 940 × 360 area of the picture was pixel-identical and the four toolbar samples were distinct. A separate layout sweep measured 49 widths, with and without the Mac title-bar inset, at 1×, 1.5× and 2×. The 294 checks found no overlaps or squeezed buttons in the measured controls. Scaling tests used the offscreen renderer.
- The [viewer test](../tests/MonitorWindow.cpp) checks alignment at odd and even heights. [Track tests](../tests/TrackDeskWindow.cpp) check selection and row colors in the dense overview. [Graphics](../tests/GraphicsWindow.cpp), [mixing](../tests/MixDeskWindow.cpp) and [transition](../tests/TransitionsWindow.cpp) tests exercise direct keyframe navigation, one edit per drag and keyboard application of transitions.
- In [Fit duration](../tests/EditingWindow.cpp), a two-line estimate used to move a checkbox. Reserving space for the summary kept the same click target in 44 repeated trials. The end-to-end editing test checks displayed frames when measuring the target and passed five consecutive runs.
- Clearing the preview cache under Wine originally left a thumbnail file behind during a read. The Windows reader now coordinates with cache maintenance. The test checks that one clear leaves zero bytes in the test cache. The [cache tests](../tests/MediaTests.cpp) also check corrupt and missing strips. Cache, media round-trip and media safety checks passed under AddressSanitizer and UndefinedBehaviorSanitizer.

On a 1,000-clip timeline, 100 random seeks took a median 20.0 ms to display the correct picture with the offscreen renderer. The 95th percentile was 47.1 ms. Five minutes of Metal playback reached the display callback for 7,092 of 7,200 frames during concurrent builds and tests, missing the below-0.5% target. The same probe run separately delivered 7,197 frames and passed. Both runs used the hardware audio clock with zero underruns or incorrect frame assignments. These are preview measurements.

## Editing and persistence

- The [track window test](../tests/TrackDeskWindow.cpp) checks the painted plus signs, clicks each button, names and reorders tracks, places picture and sound independently and scrolls to a double-digit track in a compact window. The [composition tests](../tests/CompositionTests.cpp) compare preview and movie output on the highest numbered tracks.
- The [trim and cue test](../tests/FineEditWindow.cpp) checks actual source images after rapid slider movement, applies trims and tries an obsolete revision. It also tests two film repairs, checks that a repair cannot run twice, and returns from a beat montage to the original cut.
- The [transport test](../tests/PlaybackTests.cpp) uses zero-valued samples with the audio device to check selection boundaries. It tests pausing during an update, the last frame, changing mute state and ordinary playback after a selection.
- Copies of Golden Hour, Before the Rain and First Snow were moved, edited, undone, saved, reopened and exported offline. Golden Hour delivered 192 frames and 384,000 samples. Each of the other two delivered 288 frames and 576,000 samples.

A duration fit was checked in both the Inspector and Ask Aureon. The First Light City clip went from 60 to 96 frames, moving the next edit by exactly 36 frames. Additional tests exercise feeds with separate recorder audio, clip-relative keys and fades, existing locks, whole-percent speed limits and non-ripple collisions.

The timeline was resized across the points where button labels appear and disappear. Each sweep covered 53 docked and 53 floating layouts. The rightmost control stayed on screen in all 106 checks on the Mac. The Windows build passed the same checks twice under Wine, once offscreen with Tahoma and once with the Windows display backend. Wine limited the widest floating window to the available display. The Inspector also remained usable after changing the window’s size and selection.

## Generation and interchange

The [Motion Studio window test](../tests/MotionDeskWindow.cpp) exercises review tokens, the Codex-to-Claude handoff, stale responses, offline mode, draft recovery, frame preparation, scene insertion, Undo and an actual MP4 export. Generation requests to writers and hosted video services use test doubles. Both installed Codex clients also completed a local app-server handshake with temporary profiles. The Claude Code options were checked offline. The local renderer and media tools run for real. No hosted service was billed or tested live.

The [First Light recipe](../assets/motion/first-light.json) was rendered as 288 silent H.264 frames at 1280 × 720, 24 fps. A fresh copy of the zipped project reopened with two cuts. Each retained four media tracks, six clips and six named cues. The longer cut exported 324 frames and held the city for four seconds. Six additional directions each used an approved start picture without lettering. Those shot cards did not create any provider jobs. The local design still contained the titles.

[Night Shift](MOTION-RECIPES.md) was created in a fresh 9:16 project, rendered locally, inserted as three scenes, zipped and reopened in a different directory. Both exports decoded to 192 H.264 frames at 720 × 1280 and 24 fps. The title text and seed reopened with the recipe.

[Echo Station](MOTION-RECIPES.md#build-a-multitrack-cut) combines two local renders, three synthesized sound effects and two editable graphics. The archive reopened on macOS and under Wine. Both builds exported 288 frames at 1280 × 548 with 576,000 stereo sample frames at 48 kHz. The impacts at frames 72 and 216 lined up with the maximum opacity keys for the overlays. The first favored the left channel and the second favored the right. A second test clicked the plus buttons, used the bin to place silent video on V3 and sound on A4, reopened the cut and undid placement, naming and creation separately.

OpenTimelineIO 0.18.1 read the exported timeline and the CMX3600 adapter read the EDL for First Light. Both readers recovered all six source ranges and the 12-second duration. The timeline also retained the named tracks and cues. All three projects were opened both on macOS and in the Windows build under Wine. The four exported timelines agreed exactly as parsed JSON, including the 0.62 time scale on the longer City cut. Echo Station preserved all ten media ranges across five named tracks. It also carried warnings about the graphics, automation and effects that require a separate render. The accompanying OTIOZ files were assembled with the OpenTimelineIO adapter. The editor exports OTIO. Interchange with individual commercial editors remains unverified.

## Reproduce the checks

With the prerequisites in the [build guide](BUILD.md), use a fresh build directory or a current local build. On macOS the test script isolates the mock OAuth callback on loopback, then denies network access for the other tests.

```sh
cmake --build build --target all aureon_ui_qmllint -j4
BUILD_DIR=build TEST_JOBS=2 scripts/test-mac.sh
```

The native run for these checks passed 117 tests, including the loopback test. The core-only build passed five tests. The 19 selected AddressSanitizer and UndefinedBehaviorSanitizer checks cover the edit model, playback, storage, media, motion rendering, handoff, audio analysis, job handling and reviewed edits. Seventeen passed on the first run. Two reported media read failures during concurrent builds. Each passed twice in isolation with the same binaries. No sanitizer diagnostics were reported. These checks do not instrument Qt, Swift or external media binaries.

The [dense timeline probe](../tests/StressProbe.cpp) exercised a five-minute, 1,000-clip edit made from two 1080p24 sources with 720p previews. It read the frame identifier in the actual displayed picture at 100 random positions and at the end. In one 1440 × 900 offscreen software run, the median time to the correct picture was 19.8 ms and the 95th percentile was 57.4 ms. A separate native run played the full five-minute sequence and submitted all 7,200 frames with zero audio underruns or incorrect clock readings. The [short timeline probe](../tests/TimelineProbe.cpp) submitted all 192 frames of an eight-second trim with the audio clock active. The [fractional-rate check](../tests/SyncProbe.cpp) drove a real 48 kHz stereo clock for 30 minutes at 30,000/1,001 fps. Across 86,399,914 stereo sample frames it reported zero clock dropouts, audio underruns or wrong frame assignments. Under concurrent build and test load, 53,464 of 53,946 preview frames reached the display callback. The remaining 482 were skipped in preview. The sample exports decoded at their full frame counts. Results depend on hardware, footage and other workloads. See [extended timing fixtures](BUILD.md#extended-timing-fixtures) for the longer playback tests.

## Packaging limits

The Apple silicon bundle was sealed locally and tested without access to the development SDK, Homebrew media tools or the network. The archived copy passed a deep signature check and matched all 305 original files. The [release record](VERIFICATION.md) covers the signed and notarized universal build.

The portable Windows x64 build passed the picker, setup, detach and dock, sample and example checks under Wine 11 with **Launch with software rendering**. Wine’s default graphics path failed to present the picker reliably. The software launcher sets the Qt rendering options for that session. Native Windows graphics, focus, audio hardware, scaling and credential storage still need verification on Windows.
