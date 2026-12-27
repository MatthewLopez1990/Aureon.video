# Editing in Aureon.video

[Workspace and palettes](APPEARANCE.md) · [All editing tools](TOOLS.md) · [Build checks](STUDIO-CHECKS.md) · [First film](GETTING-STARTED.md) · [Connections and costs](PROVIDERS.md)

This guide covers the tools beyond a first cut. If you are new to the editor, make [your first film](GETTING-STARTED.md) and come back.

## Start with a timeline

1. Open **Try a sample** or bring in a clip. In **Edit**, look at the upper left of the timeline. Choose **+ Video** to add a layer above the picture, or **+ Audio** to add a track below the mix. Both work before you import your first clip.
2. Click a track number such as **V2**. Type a name, choose a color and click **Save label**. The track stays when you move its last clip away. Drag the bottom edge to make more room.
3. Select a clip, then click another track number. Move the picture or sound there without shifting the other part. To place a new clip, click **…** beside its file in the bin. Choose **Choose tracks at playhead** for a movie or **Choose track at playhead** for an audio file. On a movie with sound you can pick **No sound** for a silent cutaway or **No picture** to use just the audio.
4. To change stacking order, click a track number and use **Move up** or **Move down**. Its clips, label and mix move together. Only empty tracks can be removed. Unlock a track before moving it or changing its number.

Each cut can hold 16 video, 32 audio and 8 graphics tracks. The last track of each media type stays available. A new track adds no filler or running time. The first file sets the frame rate even if you add tracks first. Reordering layers keeps the output size. Row heights belong to the workspace position. Timeline changes use normal Undo and Redo.

![Echo Station in Edit with named, colored tracks, titles on their own graphics track, keyframes, cues and the plus buttons for video and audio](assets/studio-timeline.png)

For a worked example with overlapping layers, [build Echo Station](MOTION-RECIPES.md#build-a-multitrack-cut). A pair of light sweeps crosses the picture edits, two messages animate on their own graphics track and a stereo effect lands at the peak of each sweep.

## Motion Studio

**Shots → Motion Studio** creates a playable video using local scene rendering and an H.264 encoder. No account is required. Try this direction with a six-second duration.

> Sunrise over a ridge “FIRST LIGHT” → open ocean → neon city “Nightfall”

Choose **Local sketch → Draft**. Select a beat to change its scene, camera movement, transition in, light, sky or title. Use the small plus beside the beat strip to add a beat. Duplicate one to keep the palette and change just the type. **Time share** controls how the beats divide the total length. **Vary** changes the seed. The same scene, seed and settings reproduce a shot on this build.

![The six-beat First Light design with its city scene selected](assets/motion-studio.png)

Choose **Drafts → Open example · First Light** for a 12-second wide design or **Night Shift** for an eight-second portrait study. The [recipe guide](MOTION-RECIPES.md) includes both beat lists, frame shapes, seeds and directions you can give the writers. Opening an example leaves the timeline, project shape and jobs alone.

Choose **Drafts → Save this draft** to keep a version. Closing a changed, valid design or switching drafts saves your edits. The menu keeps up to 12 recent drafts and 12 recent render requests, including interrupted attempts. If a picture has moved, repair it and choose **Pictures**, or remove the mention and refresh. Updated approvals can change which picture appears on a beat.

**Drafts → Start a new design** opens an independent shot. If the selected card has more than six directions, you can still edit its full text. Shorten it and choose **Draft**, or start a new design. The original card stays intact.

Play or scrub the draft. Select **Render new shot** or **Render take** to make the video. The take enters the normal shot workflow. Compare it, shape it, keep it or insert it. Rendering by itself leaves the timeline alone. With a Motion Studio take selected, reopening Motion Studio recalls its design from the project’s request history. **Recipe** lets you copy and apply the beat list as JSON. Set duration, seed and project shape separately when sharing the recipe.

**Insert** appends the kept take as one clip. **Insert as scenes** appends each visible beat as its own clip on V1 after the end of the film, retaining the take’s trim, speed and look. The editor adds a named cue at each start unless you already have one there. One Undo removes the whole insertion. Titles and transitions in the video itself are baked in. Reopen the recipe to change them and render another version.

### Direct with a writer

1. Connect Codex or Claude Code in **Connections** and enable online access. The designer lists the connected writers.
2. Enter a direction. Choose a writer and review the text before sending it. The writer sees your words, duration, frame shape, picture count and the ordered @names and views of the pictures. Picture files stay local.
3. Inspect the suggested beats. To have another writer revise them, switch writers and select **Refine**. The review now also includes the current beat list. **Swap draft** switches between the last two lists.
4. Adjust the result by hand. Only a valid scene description can reach the renderer. Replies cannot run shell commands, fetch media or add code to your project through the scene format.

For a pictured beat, put an approved reference such as `@Harbor.wide` in your brief and draft again. Select the beat and choose its picture. A reference is one of the images pinned to that shot. If an approved version changes, review it again before rendering.

### Continue with a video model

Pause on the frame you want and choose **Use frame…** or **Use frames…**. Describe how the movement should continue, choose a shot length and click **Create shot with frame**. The frame becomes an approved reference in **Assets** and a new shot uses that image.

For a sequence, turn on **One shot per beat**. Click the beat names to review each midpoint. Choose **Leave out titles** to preserve clean reference pictures while keeping the titles in your original design. The seconds field now applies to every shot. Creating the shots saves a scene group with a separate picture on each card. You can edit each direction before sending anything.

![Six draft shots with the third start frame selected](assets/motion-board.png)

In **Shots**, choose a start-image model. **Compare & fit** lets you test the duration, aspect ratio, image limit, number of takes and sound against the remaining budget. Check the exact prompt and pictures before generating. A words-only model cannot use that frame. Review the estimate and your provider’s limits before submission.

To try an alternate take against an existing cut, keep the take in the bin. Select the original clip in **Edit**, return to its new take in **Shots**, choose **Replace selected picture…**, enter a source frame and choose **Review replacement**. Apply to a new copy to keep both versions.

The local renderer makes six kinds of scenes, animated text and picture compositions. It does not synthesize arbitrary live action or a soundtrack. It supports 1–30 seconds, up to six beats and six pictures, 24 fps and the project’s frame shape. Preview playback may skip ahead on a busy computer. The encoder renders each frame. A local render can run alongside a hosted video job.

## Try an edit in words

Choose **Ask** in the timeline, or press **⌘J** on a Mac. **Built in · no AI** handles common English requests offline. Numbers follow the main picture track from left to right. Try these individually on the six scenes of First Light. Undo one before trying the next.

| Request | Expected result |
| --- | --- |
| Make clip 1 warmer and a bit brighter | Review the two color changes together |
| Limit every clip to 2 seconds | Only City is shortened, by 12 frames |
| Slow clip 3 down so it lasts 4 seconds | City lasts exactly 96 frames and the edit lasts 13.5 seconds |
| Lay clip 4 over clip 1 | Aurora becomes a cutaway over Ridge |
| Add a half second gap between clips 2 and 3 | Insert 12 frames of black before City |
| Keep only 0:02 to 0:05 | Keep 72 frames, including Ocean and part of City |

The review lists planned and skipped changes. Use **Before** and **After** to inspect the proposal. Tick **Apply to a new copy of this cut** to keep both versions, or apply it in place and use Undo.

![Reviewing a four-second retime of the third clip](assets/ask-fit-duration.png)

## Precision edits and rhythm

### Fit an exact duration

Select one clip and open **Inspector → Clip → Fit duration**. Enter seconds or an exact number of frames. Aureon converts seconds using the project rate. With **Move following clips** checked, later clips move by the final change in length. Turn it off to keep them in place. A fit that would overlap another clip is blocked.

Speeds use whole percentages. If a percentage alone would miss the target, the review shows how many retimed frames will be trimmed inside the selected source. For example, a 60-frame shot fitted to 96 frames uses 62% speed and a one-frame trim. Aligned audio follows the new length. Timeline cues keep their absolute times. Move later cues if you want them to follow the new edit points. If no speed from 25% to 400% preserves the source boundaries, try a different duration.

![Entering a 151-frame target, with a preview of the rate and the length of the film](assets/fit-duration.png)

### Move the cut or the source

Select a single unlocked clip and press **Shift+T**. The pictures show source frames around the proposed cut, before effects. Adjust the slider or use the one- and five-frame buttons. The limits protect other clips and the available source material.

| Mode | What moves |
| --- | --- |
| Slip | The source inside a fixed timeline span |
| Slide | The selected clip and both cuts around it |
| Roll start | The cut between this clip and the one before it |
| Roll end | The cut between this clip and the one after it |

Closely linked sound follows an aligned edit. A deliberately offset sound edge can stay in place. A roll or slide needs a neighboring clip on each affected side. Undo restores trimmed keys that would otherwise lie outside the new edges.

### Cut to a beat

Press **Shift+B** for **Cut to the beat**. Mark In and Out first to limit the operation. Enter or tap a tempo, choose **Analyze mix** for detected beats and accents, or reuse markers. Click a hit on the strip to inspect that frame. **Every** controls the spacing. **Offset** skips initial hits. If the detector hears a double tempo, try every second hit.

- **Add markers** merges the proposed points with existing cues.
- **Split selected** cuts inside one selected clip, keeping linked audio together.
- **Make montage** cycles through the videos you pick, advancing inside each source on later uses. It builds picture-only cutaways on a new track in a separate cut. The old edit and its audio remain available.

Analysis uses the audible mix, so you can solo a track first. It looks for a steady pulse between 48 and 210 BPM. Irregular speech, very soft attacks, tempo changes and short sections can give uncertain results. Check the marks before applying a cut.

## Review, mix and deliver

- **⌘⌥M** opens **Markers & chapters**. Type a name, choose a color, search cues, or enter another frame to move one. Click a cue name to seek or right-click it to edit. Zoom in if the names are too close together to fit. Use **M** for a quick plain marker.
- **Review tools** in the viewer offers comparison, crop guides, zoom and looping. **H** holds a reference, **X** switches between it and the live picture and **Z** toggles zoom. These are viewing aids. Zoom enlarges the preview. It cannot reveal source detail beyond the proxy resolution.
- **Color Footage → Looks** provides saved grades, versions, strength and matching. Check the waveform, RGB parade and vectorscope alongside the image. A cast can be intentional, so compare a correction against the original.
- **Words** can find phrases, review replacements and highlight hard-to-read captions. Text has its own session history. **Undo text** changes the transcript. Project Undo restores cuts. Long subtitle lines can be balanced on export.
- **Sound → Mixer** accepts precise level and pan entries. Copy sound settings to reuse EQ and cleanup without replacing the receiving clip’s volume automation. A solo affects the movie as well as playback.
- **Check film** inspects timing, footage, color, sound and delivery. A warning can describe an intentional creative choice. Inspect the moment first. Apply a suggested repair only if you want it. Each repair is undoable.

## Hand off a cut

In **Export → Hand off…**, choose a new local filename. The export leaves the cut and existing files alone.

| File | What travels |
| --- | --- |
| OpenTimelineIO | Multiple picture and sound tracks, names, time ranges, markers and supported transitions and speed changes. Relink media in the receiving app. Some mix details travel only as metadata. Grade, graphics and captions require a separate render. |
| CMX3600 EDL | Main video track, including representable cuts, gaps and dissolves. Mixed rates, variable frame rates, retiming and drop-frame sources can require a different export. |
| Clip list or media list | Spreadsheet-ready events, or an inventory to help match files |
| Markers | Cue names, colors, timings and the visible picture at each cue |
| Chapters | Timed titles beginning at zero. Allow at least three chapters of ten seconds each. |
| Review page | A standalone HTML timeline map and space for printed notes |

File, clip, marker and project names can reveal details about a production. Check your handoff before sharing it. A timeline file does not bundle the footage. Use **Make a portable copy** to collect the project and originals.
