# Desktop editor internals

## Boundaries

| Part | Responsibility |
| --- | --- |
| [Edit model](../core/edit/Sequence.hpp) and [commands](../core/edit/Commands.cpp) | Portable C++20 types, arithmetic, linked clips, locks, effects, proposals and edit validation. These files have no Qt, SQLite, network or vendor dependencies. |
| [Project](../storage/Project.cpp) and [graph records](../storage/Graph.cpp) | One writer, expected revision, grouped changes, per-cut history, read-only access, backup and migration. |
| [Media](../media/Engine.hpp) | Inspect local media, verify content, prepare and lease previews, mix, composite, render, verify and publish a new file. |
| [Production book](../creative/Book.hpp) | Scripts, stable mention names, approved image versions, shot history and chosen takes. |
| [Jobs](../providers/Jobs.cpp) and [adapters](../providers/Remote.cpp) | Request approval, costs and receipts, reconciliation and verified attachment. |
| [Speech](../core/edit/Speech.hpp) and [Dialogue](../apps/desktop/Dialogue.cpp) | Words on each source’s own clock. Captions, phrase cuts, filler and pause removal are derived from these words and the current cut. |
| [Edit requests](../creative/EditRequest.hpp) | Describe a cut for a writer, read a reply or an [English request](../creative/EditWords.cpp) as steps, and plan them as one reviewed change. |
| [Studio](../apps/desktop/Studio.cpp) and [Film](../apps/desktop/Film.cpp) | Project queue, committed snapshots, user selection, take production, review and progress. |
| [Transport](../apps/desktop/Transport.cpp) | One playback clock and frame reader shared by all docked and floating panels. Separate preview transports live only for explicit comparisons. |
| [Workspace UI](../apps/desktop/ui/Main.qml) | Room changes, guided actions, local panel arrangements, tool search and keyboard routing. |

## Story, dictation and production

The [creation guide](../apps/desktop/ui/CreationGuide.qml) offers Story, Assets, Shots, Edit, Graphics and Sound. The [planning code](../creative/FilmPlan.cpp) fits a duration to the model's accepted increments and to estimated spend after reservations. Only Shots can plan a whole outline, a section or highlighted text. Text to video skips automatic image assignment, including during model matching. Match assets enables visual planning. Each directed shot keeps the literal direction and references you choose, so removing a picture and mentioning its subject by name will not bring the picture back. The original story and assets stay available. Use an approved @name.view to pin a specific angle. Review model inputs and cost before generating. Accepting the result preserves the outline and any newer edits. A saved outline never triggers media on its own. For a long film a connected writer can supply up to 48 story beats in a request. The local planner fits these beats to the individual clips. The template and Apple writer use three base beats.

[Dictation](../apps/desktop/Dictation.cpp) owns one user-initiated session. [Mac input](../apps/desktop/platform/MacSpeech.mm) checks microphone permission, speech authorization and local recognition support. It sends level readings and partial transcripts to the focused field's dialog. The final text goes to the original selection only if the field is still editable and unchanged. Closing it cancels capture. Speech samples are never written to a recording.

[Generation](../apps/desktop/Batch.cpp) stores the new cards and the whole job reservation together. A shared project writer commits results in order while up to five independent image requests, one video or sound request and one Motion Studio render run in the background. Each has a separate cancellation flag and retry timer. Image Playground presents one system picker at a time. A successful character front can become a same-set guide for an unsubmitted Codex or Image Playground view. The ledger binds the exact image version before submission. A forced exit cancels unsent work on reopen. Unknown provider results stay in history for reconciliation. Removed pictures and takes remain addressable by historical IDs and disappear from normal selection.

[Motion Studio](../apps/desktop/MotionStudio.cpp) accepts a bounded [beat list](../creative/MotionRecipe.hpp). Both [preview and encoding](../creative/MotionPaint.cpp) use the same recipe, aspect ratio and approved image order. The preview worker skips obsolete requests. The project keeps recent designs in the `motion-drafts` document and the full recipe in the approved local job. [Inserting scenes](../creative/MotionCut.cpp) uses each displayed frame’s original source time, so trim and speed adjustments travel with the take. Drafting video shots from frames saves the references, cards and design together. Generation is a separate action.

## Windows and color

The [Window menu](../apps/desktop/ui/WindowMenu.qml) and panel headers use the same workspace state. A [live panel](../apps/desktop/ui/LivePanel.qml) moves the existing controls between the main layout and a separate native window. That preserves local state such as unsaved text, expansion choices and the timeline zoom. The current selection, project history and playback clock stay with the original session. Display removal returns floating panels to the workspace.

Each clip stores its grade alongside keyframes and fades. The original eight color and compositing values still describe neutral or basic grades. Non-neutral advanced controls add an array of five numbers for shadows, highlights, tint, black level and white level. Each is bounded from −1 to 1.

## Timing and edits

The saved graph starts with three video and eight audio tracks. Reading a shorter track array fills the remaining tracks with defaults, and the writer keeps the short form until a higher track is used. Explicitly added tracks stay present after the last clip leaves. Track labels, colors and the flag that keeps a track visible share a seventh track field. An empty layout follows the first source’s frame rate. Removing the final clip keeps an established clock. A layer reorder retains the canvas source so that mixed-size clips keep the project raster. A named or colored marker stores its frame, title and color together. Plain markers remain frame numbers. A version of the app that does not know a record refuses the project instead of dropping the record, so open a shared film with the same version or a newer one.

The cut uses half-open frame ranges at an integer rational rate. At 24 fps, [0, 192) includes frame 191 and excludes frame 192. Stereo audio runs at 48,000 Hz. Each boundary is calculated from its absolute frame position. Subtracting the boundaries avoids a repeated rounding error at fractional rates. The display uses frame numbers and nondrop time labels.

A clip can own picture, sound or both. Its two source ranges and timeline positions can differ. A sound lead or tail can use another lane without shifting the picture. A command group is checked against the active sequence ID and revision, source bounds, locked tracks, timing, effect limits and collisions. The writer saves the entire group, the previous and next immutable states, and a new revision in one transaction. Undo and redo move through those stored states and append revisions. A draft starts on its own sequence head. A single pointer drag previews its change and commits once on release.

Replacements use the same command path. A linked original can retain its sound separately while the new picture preserves timing and adjustments. Shortening and closing a gap requires an explicit choice. The review identifies clips whose positions will change. Applying on a copy retains the old cut.

Speed, a dissolve, the frame shape, captions and ducking are stored only when they are used, as extra values at the end of a record. Earlier versions refuse such a record instead of ignoring it. Transcripts are a separate project document outside Undo, because correcting a word does not change the cut.

## Media path

The original [engine trial](VERIFICATION.md#engine-trial) compared MLT 7.42.0 with a direct FFmpeg adapter. The numbered variable-rate fixture exposed 40 premature image changes in the MLT test configuration. The production path uses bounded FFmpeg subprocesses, normalizes timestamps, and holds the correct picture until a variable-rate transition. Explicit constant output timing preserves the last frame on the tested FFmpeg 7, 8 and 9 builds.

A direct single-source cut can use a fast path. Multiple clips, overlays, mix changes and effects use [the same compositor](../media/Composition.cpp) for proxy playback and original-media rendering. Picture placement, opacity, blend, motion, fades and color are evaluated nondestructively. Each audio lane contributes gain, balance, fades, mute and solo to an interleaved stereo mix. The export pins its revision, checks original hashes and free space, writes a temporary file on the destination volume, verifies the decoded streams and publishes without replacing an existing name. An out-of-date export remains a receipt for its original revision.

The audio device clock drives audible playback. Silent playback falls back to a monotonic clock. An indexed MJPEG preview provides random access up to 1280 × 720 while retaining the source aspect ratio. The reader prefetches the next frame, discards older requests and keeps a bounded decoded-frame cache. Narrow shots at overview scale share one painted surface. Zooming restores the individual clip controls.

## Files, privacy and recovery

| Location | Contents |
| --- | --- |
| `manifest.json` | Format-envelope version 1 and a matching project ID. |
| `project.sqlite` | Schema 2, media records, sequence graphs, histories and versioned creative and job documents. |
| `project.backup.sqlite` | A consistent snapshot created by Save. |
| `project.v1.sqlite` | The pre-upgrade database when a writer first opens a version 1 project. Older backups get distinct names. |
| `Media/` | Copied media and sample originals, named by content hash. |
| `Assets/` | Sanitized PNG references and take posters. |
| `Takes/` | Verified generated or imported media kept separately from source footage. |
| Device-only settings | Account aliases, preferred services, online access, budget preferences, recent folders, export receipts, guide and window layouts. The OS vault holds API keys. Codex and Claude Code manage their own separate sign-in profiles. |
| Device-only preview cache | MJPEG frames, byte offsets, PCM, waveform peaks and thumbnails. These are regenerated when missing. |

The Mac default project parent is Movies/Aureon. Use other local locations through New project. Linked originals are verified when opened, on exact relink and before export. A different file cannot silently stand in for a missing original. If a matching original is unavailable, restore or reconnect the source first. A portable copy checks every registered original, including media used by undo, and copies takes and reference versions. It compacts the copied database after rewriting linked locations. Personal settings, export files, caches, application logs and credentials stay outside the copy. Prompts, approved references, model and account labels, request details and provider receipts remain part of the production history. Review them before sharing a project with another person.

The [project picker](APPEARANCE.md#browse-your-work) saves up to five source identifiers and frame positions per recent project on this device. It reads existing filmstrip thumbnails in the background. The project list has a separate **Hide previews** setting.

The preview cache defaults to 4 GiB. Help → Preview storage offers 1, 2, 4, 8, 16 or 32 GiB and a cleanup action. Active readers hold leases. Cleanup skips unrelated files and symbolic links. Each optional strip index uses a fixed layout, bounded dimensions, a data checksum and atomic replacement. The app rebuilds damaged strips from the proxy. A missing or changed original still blocks export.

A project writer uses a process lock. A simultaneous opener gets read-only access. A forced exit leaves the last committed state. Opening a damaged database can offer recovery into a new folder from the last saved snapshot. Schema upgrades preserve the original database. Keep an independent backup of the whole folder and linked footage. A synced drive that changes files beneath the database may cause I/O errors. Use a local working copy and move it when closed.

## Graphics, sound and sharing

Open **…** on the timeline for range, interview and delivery tools. Set the in point on the first frame and the out point on the last included frame. The tools show an exclusive out frame, so frames 24 through 47 appear as In 24 and Out 48. You can also type the boundaries.

**Media library.** Open the project bin’s **…** menu. Choose a source and enter its bin and tags. Filter by bin and search by name or tag. Identical file contents are flagged even if filenames differ. **Search camera card** scans a chosen folder on the project worker. It only reconnects matching linked originals after checking their content and media format. Relinks apply to all cuts in the project. Keep the camera card connected until the search finishes.

**Interview.** Import both cameras and the recorder with their audio. Choose **Interview & angles** on the timeline. Select camera A, camera B and the master, then create a synchronized cut. This preserves the existing cut. The editor correlates 10 ms audio levels, aligns to the nearest project frame and trims to the common duration. Use distinctive audio and starts within 30 seconds. A marker at the end flags detected drift. Check lip sync manually, especially with repetitive material. No time stretching is applied to correct drift. Camera A starts on V1 and camera B starts hidden on V2. **Show B in range** finds the synchronized camera by label, even after reordering. It places the switch on an **Angle B** layer above the pictures, leaving other cutaways intact. Select that switch to revert it without changing the master recorder on A1.

**Fill a range.** Choose a video from the bin to fill an empty space on V1 or cover it with a picture on V2. Both options preserve existing audio. To generate an alternative, write a direction, select text or one approved still, then review a compatible model, duration, request and price. Saving the request adds a shot. Only approval starts generation. Preview and keep the take before using it. Reopen the range tool to insert it. An occupied target lane, a short take or an incompatible model requires a different choice.

**Shot variants.** Use the copy button beside Edit shot. Compare two directions, words unique to each, reference versions, prices and selected takes. Locked duplication checks the exact approved views before creating a separate card. Unlock to change angles. The original choice and timeline stay intact. The lock applies when duplicating. Later edits on the new shot remain possible.

**Vertical review.** Choose **Vertical copy & review** to make a 9:16 version. Reopen the tool for review links. On macOS, Vision samples faces at the start, middle and end of each visible picture clip. On other systems the report flags framing risks for manual review. Check movement between these samples and any title wrapping. The report describes the copy at creation time and lives in this session.

Graphics sit on their own see-through tracks, G1 to G8, above the picture. They never become part of a clip. Open **Graphics** and describe what you want, or choose one of 18 animated templates. Either lands at the playhead. A design needs a connected ChatGPT plan. It receives small frames of the cut, clip names, the saved story and the transcript, returns a graphic, checks it once over the film and places it. **Whole film** places a set of up to eight. Without a connection, a description picks the closest template and uses any words in quotation marks.

Drag a graphic along its track or to another one, pull an edge to change its time, and use `S`, `⌘D` and Delete as you would on a clip. Hold Shift to ignore snapping. Splitting keeps one animation running through both halves. On the picture, drag the frame to place the graphic and a corner to size it. The panel changes its words, colors and layers. Select a layer for its type, light, blend, entrance, exit and loop. A diamond keeps a setting at the playhead as a keyframe. **Change** hands the selected graphic back to ChatGPT with your words. Titles and logos that an older film kept inside clips still play, and **Move to track** converts them in one undoable edit. **Safe area** draws a guide 5% inside the viewer. A graphic does not extend the duration of a sequence.

![A title and a gold ring on the G1 track above the clip, with the ring's settings open in the Graphics panel](assets/graphics-track.png)

Select a clip with sound in **Sound → Mixer**. Pause and move the playhead, set a level, then choose **Add key**. For a music dip, place four keys at 100%, 25%, 25% and 100%. Dragging the slider alone changes no audio. The mix interpolates gain between keys and holds the nearest level outside them. Clip and track gain, fades, pan and ducking still apply. **Reset** clears volume keys. The low and high shelves and mid bell accept ±12 dB. Choose **Apply EQ**, **Voice** for a dialogue preset or **Flat** to remove EQ. Drag a gold point on the selected waveform to move it in time or change its gain. **Dip** creates four points for a marked range. **Bypass** switches off EQ while keeping the settings. **Noise gate** reduces quiet background sound between phrases and can be toggled during playback. **Mix limiter** limits stereo sample peaks at about −1 dBFS. The 400 ms momentary LUFS readout uses K-weighting. Check the exported file for codec peaks before delivery.

These settings travel with the cut.

After a successful export choose **Publish to YouTube**. This is an optional connection separate from generation services. Enable YouTube Data API v3 for a Google Cloud project, configure consent and create a Desktop app OAuth client. Choose its downloaded JSON file or set `AUREON_YOUTUBE_CLIENT_JSON` to its absolute path before starting the app. Keep it outside your project and source control.

Create a thumbnail in the sheet or choose a JPEG or PNG. Pictures over YouTube’s 2 MB limit are resized. The thumbnail can change until the upload starts. Add SRT or WebVTT captions (up to 10 MB) before signing in. **Use this film’s captions** saves and attaches the transcript when the export matches the current cut. Enter its language code. Use [Google desktop OAuth](https://developers.google.com/identity/protocols/oauth2/native-app) in the system browser. Aureon requests upload and read-only channel access. Including captions adds the [YouTube caption management scope](https://developers.google.com/youtube/v3/docs/captions/insert). Confirm the selected channel and visibility before sending. Private is the default and subscriber notifications are disabled. Attachments transfer after the movie. If an attachment fails, keep the uploaded movie and add the missing file in Studio.

**Resume upload** checks the [server’s saved byte position](https://developers.google.com/youtube/v3/guides/using_resumable_upload_protocol) before continuing. When the OS credential vault is available, it stores the upload session address, channel ID and privacy setting. Closing clears the access token. To restore, open **YouTube · last export** in the bin with the same unchanged file, choose the same OAuth client, restore the transfer, reselect attachments and sign in again. Without a working vault, keep the sheet open to resume. If the session expires, check YouTube Studio before starting another upload.

## Updates on Mac

`apps/desktop/Updates` looks up the latest public release and downloads its disk image over HTTPS with the system’s `curl`. It needs no account and no developer tools. `apps/desktop/SelfUpdate` compares the SHA-256, copies the app out of the image, and requires a valid signature from this team and bundle identifier plus Gatekeeper approval. The checked copy waits in the app’s support folder. After the editor closes, or at the next launch, it is verified again and the bundles are exchanged with a single atomic rename. Development builds, copies on a disk image and folders that cannot be changed are never updated.

## Shot repair and film checks

`media/Seam` compares 96 × 54 pictures of neighboring frames. It finds where an AI continuation carries on the motion (`motionSeam`) and which frames step back, repeat or flash (`findGlitches`). A noise floor measured from the shot itself keeps grain from hiding a replay. `media/Repair` removes the named frames, retimes the neighbors with motion interpolation and writes a silent copy with the same frame count. The clip then shows that copy and keeps its original sound, look, trim and position as one undoable edit. Originals stay in the project.

A paid change sends a silent H.264 excerpt. Ranges shorter than the model’s minimum are padded with neighboring frames, which are billed but not used. The result is laid over the chosen range with four-frame blends at cuts inside the shot. The request itself records the shot, source and range, so a finished version can still be applied after a restart. It is refused if the shot has changed since.

For advice, ChatGPT gets thirty numbered frames across the shot and larger crops of the area that moves, which `movingArea` finds from the median change so falling snow or grain does not count. It also gets the original description, the speed of each piece and any frames already flagged. **Make it again** (`remakeShot`) treats neighboring pieces of one extended take as a single shot. The new take replaces the first piece, the others keep only their sound, and the group is one undoable edit.

`creative/FilmCheck` holds the rules for the export check. It reads the preview copies and the current mix, so it does not decode the originals. Loudness uses BS.1770 gating. Thumbnails made by a model stay in the project’s Assets folder, apart from references, and travel with a portable copy.

## Formats and practical limits

- Video containers include MOV, MP4, M4V, MKV, WebM, 3GP, 3G2, AVI, MXF and MPEG transport streams (TS, MTS and M2TS). Rebuild bundled FFmpeg tools with the updated media options when upgrading a developer checkout. Audio inputs include WAV, MP3, AAC, M4A, FLAC and Ogg. Actual codec support depends on the decoder. One picture stream and the first suitable sound stream are used. Reference images accept PNG, JPEG and WebP.
- The import path accepts up to 36 minutes per original. Long proxies encode in two-minute chunks with an 8 GiB video-data ceiling per source. Detailed or high-rate material can reach that earlier. Supported project rates are 1–120 fps. Supported sizes are 16–8192 pixels per dimension, with a 34-megapixel cap. BT.2020 non-constant luminance sources tagged PQ or HLG get a comparison and a tone-mapped SDR working view. The original file, orientation and source timecode metadata are retained. Non-square pixels, unsupported rotation, interlacing and other non-Rec. 709 tags require conversion. Untagged SDR assumptions are shown during review.
- A sequence allows up to 36 minutes, 5,000 clips, 16 picture lanes, 32 sound lanes and 5,000 markers. The first placed source establishes the timebase. The first picture source on the lowest populated picture lane sets the output canvas. Odd dimensions receive even-pixel padding. A sound-only sequence has a 1280 × 720 canvas.
- Export supports H.264 in MP4 with stereo AAC or MOV with stereo PCM when sound is present. The current color pipeline is SDR Rec. 709. Color Footage, luminance and RGB histograms and interpolated transform keys are included. HDR delivery, multichannel buses, a full curves editor, arbitrary effect plugins and collaborative simultaneous writing are outside this build.
- Large audio previews use file mappings. The main mixer streams blocks to disk during export. Retiming, speech analysis and other processing can still require additional memory. The storage setting controls disk cleanup. Long sessions with many unique originals can cost more memory than the repeated-source stress fixture. GPU memory accounting and automatic resolution changes under pressure still require additional engineering.
