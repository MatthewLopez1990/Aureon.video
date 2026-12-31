# Verification for 0.4.0

[Documentation](README.md) · [Installation](INSTALL.md) · [Release process](RELEASE.md) · [Hands-on checklist](ACCEPTANCE.md)

This page says what was checked before 0.4.0 was published, on what, and what nobody has checked yet. It is a beta. Aureon was developed privately in December 2026 before the first public version, 0.1.0. Results from that period are labeled as development checks.

## The release build

The native 0.4.0 build passed all 137 tests on an Apple silicon Mac mini with macOS 27.2.1 and Qt 6.10.2, and QML lint reported no warnings. The tests run with outside networking denied. The six portable edit-model tests and the Go broker tests passed separately.

Apple accepted the Developer ID application and the universal disk image with no reported issues. Both stapled tickets and the Gatekeeper checks passed. The [installer check](../tests/release/check-dmg.sh) covered 53 universal binaries, the Finder install guide, launch after ejection, a note from every built-in instrument, a spoken line whose voice is then taken out of the sound, a tune that is taken out of a windy place, and offline sample and example exports on Apple silicon and under Rosetta.

The 0.4.0 universal DMG has SHA-256 `d0bcfa369f2acbfd5a78c2dfd0b1a814258687ddf1f1305a2932f8b24b4edf62`.

ChatGPT and the media services were simulated in these tests. This release is for Mac only.

### One score in place of the music in the shots

**Taking music out.** [These tests](../tests/MusicTests.cpp) mix a tune into wind and speech and compare what is left with the original wind and speech. The tune drops by about 18 dB and the wind stays within 1.5 dB. The Core ML version of the network gives the same sound as the published one. On a copy of one two-minute film, 14 of the 18 recordings had something taken out. Astra listened to each of those alone and was asked for anything left of the music. It heard none in 11 and a faint trace of held notes in three, and scored the removal 8 to 10 out of 10 and the sounds that stayed 7 to 8.5. Two faults were found this way in earlier builds, and both have tests now: one shot whose sound had been made longer by hand was missed, and quiet notes under louder water or wind stayed behind, such as the high ring of a piano. The first time took about three minutes on an M-series Mac mini, and later scores for the same shots reuse the result.

**The music.** Astra composed for that film more than a dozen times while the instructions were improved. The results were compared with the score that 0.2.0 had made for the film, in both orders and without saying which was which. Heard on their own, the two scores written with the final instructions got 8 out of 10 in all four comparisons and the old one between 5 and 7. In four comparisons of the same notes, the new playing of the orchestra won each time. In the finished film, under the voice and the water, old and new came out level, and the version that played second usually got the higher score. Astra heard no second piece of music there. The judge was Astra, not an audience, and one film says little about other footage.

**Not tested.** No score was ordered from fal for this release. The request, price, waiting and reply were checked against fal’s published description with a simulated service, and an open music model on the test Mac played the part of Eleven Music to try the whole path. How Eleven Music itself sounds under a film has not been heard here.

### One narrator

Checked for 0.3.0. No line was ordered from fal. Its requests, uploads, prices and replies were checked against fal’s published descriptions with a simulated service. To hear the result, the open-source Chatterbox model ran on the test Mac in the place of fal, and the app did everything else as it ships.

Two cuts of one film with seven lines went through it, on copies of the project: one cut by hand and one by Quick Edit. Astra heard each film before and after, without being told which was which. Asked if one person could have recorded the narration in one session, it scored the originals 2 out of 10 and the new versions 9. It rated the new voice about as natural as the old ones. It also heard small faults, such as a breath or a hurried word. An earlier build let the edit’s volume dips swallow two words. That is fixed and has a test. The ready-made ElevenLabs voices have not been heard in a film yet.

### Quick Edit and scores

For 0.2.0, Quick Edit and scores were run for real through a ChatGPT plan, on copies of one project: three full edits, two edits that kept the shots, and one revision of a score. Astra scored a hand-made cut 6.5 out of 10 and the automatic cuts between 6 and 7, without knowing which was which. One film and one judge say little about other footage.

### Updates

[Updater tests](../tests/UpdateTests.cpp) get a file with no developer tools on the path, refuse an unprotected connection and a missing download, and stop when the app closes. [Installation tests](../tests/SelfUpdateTests.cpp) reject a wrong checksum, a changed app, another signer, an older version and a copy that is still open.

## Development checks

| Area | What was checked |
| --- | --- |
| Sanitizers | AddressSanitizer and UndefinedBehaviorSanitizer runs covered the C++ code throughout development. For 0.4.0 they covered the tests for removing music, scores, the orchestra, the narrator, Quick Edit and the provider contracts. LeakSanitizer was off. Qt, Swift and the media tools are not instrumented. |
| Existing projects | 600 projects written by an earlier build reopened without differences. Copies of ten real projects kept their clips through the whole undo history and back. |
| Playback | A five-minute, 1,000-clip timeline submitted all 7,200 frames with no audio underruns on an idle Mac mini. Busy computers skip preview frames. [More measurements](STUDIO-CHECKS.md#reproduce-the-checks) |
| Live services | One ChatGPT plan image and one three-second fal Kling 3 clip were made in an approved test. One result says little about other prompts, accounts or services. |
| Second Mac | The signed app was installed and opened on a MacBook Air as well as the Mac mini that built it. |
| Windows x64 | Test and development builds ran under Wine only. No Windows download is published. |
| Debian 13 arm64 | An early build passed its tests and both sample exports in a virtual machine. No Linux download is published. |
| Go broker | Race checks and `go vet` passed with a fake transport, covering 94.6% of statements. |

[Development checks for tracks, motion and the workspace](STUDIO-CHECKS.md) has the detailed evidence for those features.

## Finished movies

The [independent Mac decoder](../tests/fixtures/VerifyMovie.swift) checks picture and audio timestamps through AVFoundation. It does not reuse the editor’s FFmpeg decoder.

| Movie | Pictures at 24 fps | Audio samples per channel at 48 kHz | What was checked |
| --- | ---: | ---: | --- |
| Golden Hour | 192 | 384,000 | Eight-second edit, frame IDs 0–191, color patches and all eight tick positions. |
| Before the Rain | 288 | 576,000 | Twelve seconds. Two largest picture changes at frames 96 and 216. The strongest audio sample was 14 samples after the ten-second mark. |
| First Snow | 288 | 576,000 | Twelve seconds. The same two cut boundaries. The original on-device suggestions and revised camera directions remain in the shot histories. |

The [release checks](../tests/release/check-downloads.sh) relocate, edit, save, reopen and export each example project, and verify the checksums, ZIPs, matching dependency sources, portable paths, SQLite integrity and foreign keys.

## Engine trial

The initial trial used MLT 7.42.0 and direct FFmpeg decoding on the same numbered footage. MLT passed the two constant-rate trims. The tested variable-rate configuration advanced 40 frame transitions early. The direct mapping matched all 192 expected positions. This is why [the current media path](LOCAL-EDITOR.md#media-path) uses FFmpeg. The optional MLT test is available in [the build guide](BUILD.md#build-on-a-mac).

## What still needs a physical or human check

- **Other Macs.** Both tested Macs use Apple silicon and macOS 27. A physical Intel Mac and a Mac running macOS 13 are untested. Support for them is based on the build settings and Rosetta.
- **Windows and Linux hardware**, including their credential stores.
- **Your accounts.** The tests cannot establish an account’s quotas, model access, final price or live availability. Check those with the provider.
- **Hands-on conditions.** Unplugging a display, phone footage with a variable frame rate, and VoiceOver.
- **New people.** No independent first-time users have been observed yet. That is what the beta is for.

[The manual checklist](ACCEPTANCE.md) describes how to record these results. If you try one, [tell us how it went](https://github.com/MatthewLopez1990/Aureon.video/issues/new/choose).
