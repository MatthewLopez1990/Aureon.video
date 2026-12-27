# Usability and release checks

This sheet is for the remaining hands-on evaluation. The [automated checks](VERIFICATION.md) have separate results. No independent participants have been recruited or counted.

## Story and voice

- Start a blank project. The first room should be Story. Draft an outline, change the time and budget, then find assets. Check that saving the outline, the Assets step and simply opening Shots never request a plan. Verify that **Plan from Story** requires an image or an explicit skip. Compare the full text after planning one highlighted sentence.
- With the tester's permission, dictate into a selection in Story and a name in the reference form. Confirm the input indicator, live level, cancellation, microphone release and cursor position. Repeat after denying permission. Check that keys and budget fields never offer a microphone.
- In a local sample project, request front, profile, back, close-up and wide in one description. Check the count before starting, the active and waiting views during generation, and removal of a single result. Generate all previews and check the starter cut duration. Reopen after stopping a batch to check that no request repeats.

## Image jobs and guided controls

- With a simulated service, start a character set and a second asset. Change a different angle, edit the story and stop one view. Check pending counts and costs against the requests received. Confirm the remaining views finish independently.
- Set Free only, choose a paid option, try the suggested limit, then return to a free model. Changing the limit alone must make no requests. Check the model browser at a narrow window size and follow one unconnected option to its setup instructions.
- Open both tutorials. Follow the highlight, go back and skip. Hide the viewer, use Window to restore it and resume the lesson. Check slider and disabled-control hints with a pointer and keyboard.
- Open a trim or move in one window and select a different clip in a detached panel. The older change must never apply to the second clip.

## First session

Start each participant with an empty application profile, the delivered build and no verbal coaching. Use the same display size and an empty, writable movie destination. Do not connect a cloud account.

Give the participant one instruction. **Use the practice footage to make an eight-second movie, then find and play the saved file.**

Start the timer when Projects appears. Stop when the participant finds the file and demonstrates playback. Record the first control chosen, verbs they misunderstood, any accidental edits, lost focus or scrolling problems. Record help before offering it. After the timed task ask them to change the first cut, locate Mixer, move a panel into a separate window and return to one screen.

The goal is for at least four out of five new users to complete the export in five minutes. Track locating and playing the file separately to reveal an unclear completion screen.

| Session | Time to export | Found file | Changed cut | Found Mixer | Restored one screen | Help or confusion |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Pending | | | | | |
| 2 | Pending | | | | | |
| 3 | Pending | | | | | |
| 4 | Pending | | | | | |
| 5 | Pending | | | | | |

## Experienced editor

Start with the three picture and three sound originals from Before the Rain in a separate test copy. Ask the editor to assemble the scene at 24 fps. Verify the resulting edit frame by frame.

| Item | Start frame | Exclusive end frame |
| --- | ---: | ---: |
| Wide | 0 | 96 |
| Follow | 96 | 216 |
| Strike | 216 | 288 |
| Footsteps | 84 | 228 |
| Impact | 240 | 288 |
| Wind | 0 | 288 |

Check that linked picture trims preserve their intended sound offsets, tracks cannot collide, a locked lane blocks a conflicting edit, and undo restores the exact previous cut. Ask the editor to save a custom layout, switch presets, load it, close and reopen the file and verify both export formats.

## Hardware and provider gates

- Run fresh installations on a clean Apple silicon Mac and Windows x64 laptop, including the 16 GB targets. Verify startup after reboot, sleep/wake, driver support and file dialogs. Repeat with a real variable-frame-rate phone capture and a range of storage devices.
- Physically disconnect the second display while playing and separately during export. Check the timeline, viewer and all dialogs stay reachable. Listen for duplicate or interrupted audio. Repeat with different display scales.
- Exercise the entire first session using VoiceOver and a Windows screen reader. Verify keyboard focus, text announcements on edits, errors and exports, contrast, reduced motion and 125%, 150% and 200% scaling.
- Use a disposable account to exercise each native credential store with owner authorization. Verify supported Apple image generation, cancellation and return of a selected image. Validate an installed local Ollama model. Verify approved live fal and Higgsfield operations only after an explicit budget, account and input review.
- Collect, move and re-export an original production with the provider accounts disconnected. Capture output timing, user-visible errors, memory use and any unexplained changes. Treat lost edits, wrong frame boundaries, surprise spending or a silent fallback to a different vendor as release blockers.
