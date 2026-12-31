# Your first film

[Documentation index](README.md) · [Install on Mac](INSTALL.md) · [Sample projects](../README.md#example-films)

On Projects choose **Tutorials**. **Learn the editing basics** guides you through playback, trim, undo, sound and export. **Make a film with AI** explains how a story becomes references, shots and an edit. Click the highlighted controls or choose **Next** to look ahead. Use **Back** to repeat a step, **Skip** to leave or **Help → Interactive tours** to start again. Hold the pointer over a button, slider or handle to learn what it does.

![An AI filmmaking tour highlights the Story field, with a step counter, Back, Next and Skip](assets/ai-tour.png)

**Try a sample** is the fastest way to practice. When the balloons appear, press Space to play and again to pause. Choose **Trim to 8 seconds** in the guide. Select **Save your movie**, then **Export movie**. The receipt shows the exact location. Choose **Play movie** or **Show in folder**.

![Projects with the Golden Hour practice clip and Try a sample button](assets/projects.png)

## Choose your services

Use **Set up video & AI** on Projects or follow the guide after creating your first project. **Skip setup** leaves you in your project and keeps the local tools available. To return, choose **Help → Connections**.

- **Video** explains where to get your private key, what to paste and how to check access without making a video. A website subscription may require separate API credits.
- **Writing & images** lets you sign in with ChatGPT through Codex or with Claude through Claude Code. If you prefer a browser, add copy and paste for ChatGPT, Claude or Gemini. No password belongs in a video key field.
- **Defaults & limits** saves your model choices on this device. Each project has its own API spending limit. **Free only** keeps paid APIs off. The $0.25 preset works for small requests. When a request costs more, use the suggested limit or switch to a free local option. Check provider pricing and set a provider-side limit if you need a firm cap. Subscription plan usage is separate.

See the [walkthrough for each service](PROVIDERS.md#connect-a-hosted-service). The sample and example film skip this setup.

## Tracks, motion and the workspace

Open **Window → Appearance** or search for **appearance** to change the interface palette. See [the workspace guide](APPEARANCE.md) for the controls and keyboard shortcuts.

See [Studio](STUDIO.md) to add tracks, make motion videos from words, cut to a beat, review the picture or exchange a multitrack edit.

## Edit footage you already have

1. Drop a video onto Projects or use **Choose video**. On the review screen, leave **Copy the original into this project** checked to make the project easier to move. Choose **Add to timeline**. A linked file stays at its current location.
2. Click or drag along the time ruler to move through the movie. Select a clip. Drag an end inward to shorten it, or press **T** and enter seconds. The frame fields let you make an exact cut.
3. Move inside the clip and press **S** to split. Once the bin has five files, you can search by name. Use the bin’s **Add** button to append another clip. The three-dot menu lets you insert, overwrite or choose part of the source.
4. Open **Sound** to add an effect or import audio. Play the mix and use the track names to find each sound.
5. Choose **Export** when the cut plays the way you want.

### Make a tighter cut

Choose **Quick Edit**. Astra watches frames of every shot and listens to its real sound, then cuts the film: it trims weak starts and ends, chooses cuts and dissolves, brings sounds in early or lets them run on under the next shot, and sets every level so the narration stays in front.

- **Edit my footage** chooses and trims the shots. **Keep my shots** leaves your picture cut alone and works on the transitions and the sound.
- **Tell the story** keeps most of the footage. **Tight highlights** and **Dialogue** cut harder.
- **One score for the whole film** removes the music that came with single shots and writes one piece for the cut. It is ticked for you when the project has generated shots.
- Add a direction if you have one, such as “Open on the rider approaching the bridge. End on the crowd’s reaction.”

It usually takes two to four minutes. The result is a new version, and the project bin keeps the original. **Without AI** makes a simpler pass on your computer. [Review exactly what Astra receives](PROVIDERS.md#quick-edit).

### Give the film one score

Shots made one at a time often come with their own music, and it starts over at every cut. **Sound → Make a score** takes that music out of the shots and gives the whole film one piece of its own.

1. Choose who plays it under **Played by**. **The built-in orchestra** is free and plays real recorded instruments on your computer. **Eleven Music 2.5** is a music model on fal that performs from the composer’s description. It costs $0.60 for each started minute, and the button shows the total.
2. Choose the **Composer**: Astra through ChatGPT, Claude, or the one built into Aureon, which needs no account. The composer first works out what your film is about, whose story it is, where it turns and where silence says more. Then it writes the music to the exact seconds of your cut.
3. Say how it should feel, or leave it empty.
4. Keep **Take out the music my shots came with** ticked. Voices, water, wind and rooms stay. This runs on your Mac and can take a few minutes the first time.

The score gets its own **Score** track, changes where your story turns and makes room for voices. Your recordings do not change, and **Undo** takes back everything at once.

<img src="assets/score.png" width="480" alt="Make a score, with a choice of player and composer, a direction, the tick that takes out the music the shots came with, and the price on the button">

- **Change it later.** Open it again and ask, such as “Slower and softer until the strike, then silence.” What was written travels with the project, so a score can be changed on another computer.
- **Bring the old music back.** Choose **Shots’ own music**. The score stays.
- **Only remove the music.** Choose **Only take music out**. Nothing new is written.
- **If something is missing.** The parts are told apart by ear. A flute in the picture or a singing bird can be taken for music. Undo, or untick the box to keep every shot as it came.

### Give the film one narrator

Shots made one at a time often come back with a different voice in each. Open **Sound → One narrator** to have one voice say every line again.

<img src="assets/narrator.png" width="620" alt="One narrator, with a choice of voice and three lines that can be changed, left out, played or used as the narrator’s voice">

1. Aureon listens for every line in the cut. Correct the words if they were heard wrong, or write something better.
2. Choose the **Voice**. **Your narrator’s own voice** learns from a line in your film: play a few and choose **Use this voice** beside the best one. The ready-made voices need no sample. **This Mac** is free and offline, so you can hear how it works before you pay. It sounds like a computer.
3. Untick lines where you see someone talking. A new reading does not follow their lips.
4. Check the price on the button and choose **Send & record**. Most films cost a few cents.

The new voice goes in by itself when the last line is ready. Each line starts where the old one did, or up to half a second earlier if it is longer. The sounds around it stay as you mixed them, captions change with the words, and a score made in Aureon makes room at the new moments. Aureon listens to the result and marks any line to check. Choose the arrow beside a line to have it read again.

One **Undo** takes the new voice out, and **Original voices** brings the old ones back later. Your recordings never change, and readings you paid for stay with the project.

### Ask for an edit

Choose **Ask** on the timeline or press **⌘J**. Describe the change and press Return. You can combine several.

- “Remove the pauses and ums, then fade out over 2 seconds.”
- “Make clip 2 half speed and dissolve between every clip.”
- “Make it vertical with captions and lower the music under the voices.”

Clips are numbered from left to right along the main picture track. “This clip” means the selected one. The review lists each step and names anything that was left out. Choose **Preview** under Before or After, then **Apply all**, or tick the box to work on a new copy. One **Undo** takes the whole request back.

**Built in · no AI** reads common requests in English on your device. For other wording or another language, choose an assistant in the same window. [Check what an assistant receives](PROVIDERS.md#ask-aureon).

### Edit by reading

Select **Words** beside Clip, Color and Motion. Choose **Transcribe this cut** on macOS 26 or later. Apple’s speech model runs on your Mac and may need one download from Apple for a new language. On an earlier Mac, choose **Import subtitles** to use an SRT or VTT file.

1. Click a word to go to it. Drag or Shift-click to choose a phrase, then **Cut from film**. The picture and sound go together and later clips move earlier.
2. Use **Remove** beside the gold words to take out every “um” and “uh”. Choose **Find pauses** to close long silences. Music on another track plays on.
3. Use **Fix spelling** to correct a word without changing the cut.
4. Open **Captions** to show the words on the picture. Set the position, size, background and word color. **Save subtitles** writes a separate SRT or VTT file.

Check names and numbers before you publish. The transcript belongs to the footage, so the captions stay in time when you trim, split or change speed.

### Shape the timeline

- Drag a clip along its track to change the order, or up and down to another track. Hold **Shift** to ignore snapping.
- Press **Q** or **W** to trim the start or end to the playhead. The up and down arrows jump between cuts.
- Use **⌘C**, **⌘X**, **⌘V** and **⌘D** to copy, cut, paste and duplicate.
- Set **Speed** and **Dissolve** in the clip settings. A dissolve needs unused footage past the cut.
- Use the frame button under the viewer to choose a vertical, square or wide film.
- In the mixer, lower a music track under voices.

## Build from an idea

Choose **New project**, name the film and choose **Create project**. Finish the optional connection guide or choose **Skip setup**. For footage you already have, choose **Start in Edit**. The tabs always let you move between rooms.

1. **Story** starts as an outline. Type, dictate or choose **Use an example**. **Draft story outline** suggests a beginning, a turning point and an ending. Use **History** to recover earlier text.
2. **Film plan** sets the aspect ratio and a project budget. Use the slider or enter exact US dollars. A zero-dollar limit still allows local previews and linked plan usage.
3. To work without pictures, go to step 5. To use pictures, choose **Find assets** to see suggested characters, settings and objects. Review the count and image source. The primary button creates the listed pictures in one batch. **Add without images** gives you text to edit or illustrate yourself.
4. In **Assets**, create pictures or import one. Choose **Next · Shots** or **Skip assets** to work without pictures. Moving between rooms never buys a generation.
5. In **Shots**, choose a video model. The connected model with the highest Elo is selected the first time, and your choice stays until you change it. If the model works from words, it won’t see a shot’s pictures. The shot says so and offers a model that would. Choose **New shot** to write a shot directly. Alternatively, choose **Plan from Story**, pick **Text only** or **Match assets**, and select the full outline, one section or a highlighted passage. Set the time for that passage. Review the proposed shots and their lengths. Use **Edit** beside a shot to change its name, scene, duration and full direction. The subject buttons attach or detach approved images. **Use text only** removes all pictures from this shot. After saving, change the words in **Shot details**, or choose **Edit shot** for the name, scene and length, to create another version without regenerating a take. Choose **Match & link shots** to compare suitable models and prices per shot. Switch the video model on the draft to recheck timing and cost without requesting new writing. Choose the button showing the number of videos or local previews to create them together. **Shots only** saves the directions without generating. If you choose this option, you can edit, import a take or generate the missing videos together later.
6. Choose **Build starter cut**. A complete board opens its new cut in Edit. If a shot needs a choice, review the plan and select **Create new cut**. Shots without a chosen take can use animated cards. The built-in fox story can also use **First Snow** when you skip assets and leave three empty shots.
7. In **Edit**, trim or grade the new sequence. Explore [Graphics, audio automation and YouTube publishing](LOCAL-EDITOR.md#graphics-sound-and-sharing). Use **Next · Sound** to add cues, then **Export**. Switch versions in the project bin to return to a previous cut.

![A story outline beside the aspect ratio and project budget](assets/story-plan.png)

![A single sentence highlighted for planning in Shots](assets/story-passage.png)

## Dictate text on Mac

Place the cursor where the words should go, or select text to replace. Click the microphone, allow microphone and speech recognition access on first use, and speak. Check the live transcript, then choose **Stop & insert**. **Cancel** discards the recording without changing the field. Each recording lasts up to 60 seconds. You can dictate another paragraph immediately.

![Live words, audio level and Stop and Cancel controls](assets/dictation.png)

Dictation uses [on-device speech recognition](https://developer.apple.com/documentation/speech/sfspeechrecognitionrequest/requiresondevicerecognition). Audio stays on this Mac. The inserted text behaves like typed text, including local story autosave. If you later send the text to a writer or generation service, the normal connection rules apply. If dictation is unavailable, check **System Settings → Sound → Input**, **Privacy & Security → Microphone** and **Speech Recognition**, and **Keyboard → Dictation**. Availability depends on the Mac and language. Password fields, numeric controls and read-only displays have no microphone.

## Turn words into a shot or image

**One generation click starts the requests shown.** Check the model and the API estimate or plan usage beside the action. A connected writer asks before sending text. A generation button starts the selected media straight away. Choose the text-only option if you want to change a draft first. For a manual shot, choose **New shot**, write the action and select a model. Choose **Save & generate video** or **Save & make storyboard** to start immediately. **Save only** adds the card without buying anything. For local practice, choose **Sample art** and **Storyboard**. Sample art uses included examples. Choose a connected image model for your own subject.

Use the magnifying glass on the video selector to browse all the options. New shots start at a duration the selected model supports. If you enter an incompatible length, the button beside the seconds field offers a nearby value. Use the ⓘ button to inspect the exact prompt and ordered references without sending anything. Filter by service, text, starting image, multiple references or audio. For the strongest match, use an approved image and name one action, a camera movement and what must remain still. Try “Locked camera. @River.front walks to the blue gate and stops. Keep the bicycle and background still.” Check the [input guide](PROVIDERS.md#choosing-a-video-input) before using multiple pictures.

![Three simultaneous image requests and independent stop buttons in a simulated batch](assets/generation-progress.png)

The bar shows how many pictures and videos are in progress. Choose **Stop this view** to stop one angle or use the group stop button to stop queued and cancellable requests. A provider can still bill for submitted work. **Jobs** shows each result. After an interruption, use **Resume** to check a saved receipt or **Request ID** to match an uncertain request to the provider’s records. Opening a project never restarts a purchase.

To choose a model directly in ChatGPT, use **ChatGPT · open app**, then **Open** on the view. Copy the prepared prompt to the app, save its result and import it. Apple Image Playground also requires a selection in its own window.

### Tweak a shot before you edit

**Change the words.** Type in the direction box under **Shot details**. **Camera**, **Framing**, **Light**, **Focus** and **Pace** add a phrase, and a second choice from the same menu replaces the first. Choose **Save direction** to keep the words, or **Save & generate video** to make a take from them. **Put back** returns to the saved words.

**Shape the take.** Choose **Shape this take** under a take. Pull the gold ends of the filmstrip, or play and choose **Start here** (`I`) and **End here** (`O`). Set the speed, zoom in and drag the picture, pick a look, adjust the color and set the volume. This is free and never alters the original. The changes are saved with the take and used by **Add to edit**, **Insert** and **Build starter cut**. A clip already in your timeline stays as it is.

![A take in the shaping view with its trimmed filmstrip, speed, framing and color settings](assets/shape-take.png)

**Change the picture with AI.** Choose **Tweak with AI…** under a take, or describe the change beside the player. Say what should be different, such as “Give the fox four legs, not five.” Aureon either changes the picture of that take or makes another take with the same look, and shows the price before you send. The new version joins the takes of the same shot, so you can compare them and keep the best. A shot that uses pictures is matched with a model that accepts them, and the sheet says so when it had to pick another one.

## Keep images consistent

Click **Add reference**, choose a type, enter a name and describe the subject. For example, “A bicycle courier in a red jacket, silver helmet and green boots. Show the front, back and side, plus a close-up.” The dialog lists the separate images before you start. **Save only** saves the text for later. **Edit** changes the notes while preserving existing mentions. Choose **Save changes** for text alone or **Save & remake** to update the active views together. Deleted angles stay out of the set.

A character normally gets Front, Profile and Back. Asking for a close-up or long shot adds separate views. Check the list before starting, especially if your notes contain several camera instructions. One click starts the set. Up to five independent pictures can run together. For a Codex character set, the other angles wait for the new front picture so the subject matches. Image Playground opens one system window at a time.

Use the pencil on an image to change that angle alone. Other views can keep generating. **Remake** requests one new version. Use the trash button to remove a picture or open its version number to manage earlier images. **Generate all** fills missing views across the library and skips busy or intentionally removed views.

![A character with individual views and controls for version history and removal](assets/reference-views.png)

Use **Import → Use this image** to select an imported picture. Choose **Use in a shot** for a single frame or a text description suited to your video model. You can also mention an angle such as `@River.front`. An earlier take retains its original picture. Choosing **Use updated references** creates a new shot version. Removing a picture or take from the board preserves versions required by project history and existing edits. Review a portable project before sharing it.

## Fix or change a shot

1. In **Edit**, click the shot and press `P`, or choose **Fix shot** in the timeline toolbar. Aureon checks every frame of the shot in the background.
2. If the motion steps back, sticks or flashes, the frames are listed. **Show** moves the playhead there. **Smooth it out** removes those frames and spreads the motion around them over the gap. This runs on your computer and is free. The shot keeps its length and sound.
3. If you see something the list misses, or are not sure what would help, choose **Let ChatGPT watch the shot and decide**. You can describe the problem first or leave the box empty. This needs a connected ChatGPT plan and sends numbered, silent frames with close-ups of whatever moves. It suggests frames to smooth, a picture change, or making the shot again. Nothing changes until you choose a button.
4. To change what is in the picture, choose **Change the picture**, describe the change and pick the whole shot, a few seconds around the playhead, or your In to Out range. Choose a model, then **Review change** to see the price before sending. This needs a fal account.
5. If the motion itself is wrong, such as a character that steps back for a moment, choose **Make it again**. The whole shot is generated new. It starts from its first frame, unless your words ask for another opening. Aureon fills in the description and model it was made with, and you can change both. If the shot was extended and sits on the timeline in several pieces, all of them are replaced. Check the price in **Review new take** before sending.
6. While a version is being made, a moving bar on the clip shows the time so far, and you can keep editing. Click it when it says the version is ready. The version waits in its own window. Preview it, then choose **Use in shot**. **Undo** brings the earlier picture back. Versions you did not use stay listed in the same sheet.

![The fix sheet offers to smooth, change or remake a shot and lists a four-frame step back with its time](assets/fix-shot.png)

Smoothing works best on short faults. Edit models redraw the footage and a remake is a new performance, so check faces and fine detail before using a version. A remake can run up to 15% faster to fit the place of the old shot.

## Make tracks taller

Tall tracks make volume lines and keyframes easier to see and drag.

- Drag the line at the bottom of a track name. Keep holding at the edge of the panel to go further.
- Double-click that line to switch a track between tall and normal.
- Hold **Option** and scroll over a track.
- Use the height button beside **Fit** for every track, only video or only audio.

Each track keeps its own height, on this computer, until you change it. Press **⌥+** or **⌥−** for all tracks and **⌥0** for the normal size.

![The first audio track stretched so its waveform and a volume keyframe fill the timeline](assets/tall-track.png)

## Check the film before you export

Opening **Export** starts a check in the background. Choose **Review** to see what it found, or find **Check film** in Find a tool. It looks for broken motion, black gaps, shots of only a few frames, distorted sound and a mix far from the level of online video. You can export without fixing anything. Footage that holds frames throughout, such as hand-drawn animation, is not reported.

![Check film lists a step back in the motion with a Fix button and a quiet mix with a Turn up button](assets/film-check.png)

## Make a YouTube thumbnail

1. Export the movie and choose **Publish to YouTube**, then **Create thumbnail**.
2. Pick a frame. The first is the picture in your viewer, and the others come from across the film.
3. Type a short **Headline** if you want one, and choose its side. Aureon draws the words itself, so they are always spelled as you typed them.
4. To have a model make a picture, describe it, choose a look, then choose **From this picture** to keep your characters and place, or **Words only**. A connected ChatGPT plan is enough. Pick one to three versions and check the plan usage or price beside the button.
5. Choose **Use this thumbnail**. It is saved beside the movie and attached to the upload. You can still change it after signing in.

![The thumbnail sheet with a film frame, a headline and controls for an image model](assets/thumbnail.png)

## Color your footage

1. In **Edit**, click the picture clip you want to adjust. Move the playhead to a frame that shows the subject. Choose **Color** in the toolbar or **Window → Color Footage**.
2. In **Basic**, start with **Exposure** and **Contrast**. Move **Temperature** right to warm the image or left to cool it. Use **Saturation** for color intensity and **Midtone curve** for the middle of the brightness range.
3. In **Advanced**, adjust **Shadows** and **Highlights** independently. **Black level** and **White level** move the ends of the tonal range. **Tint** shifts between green and magenta.
4. Choose **Scopes** to compare the distribution of brightness in **Luma** or the three color channels in **RGB**. The graph shows the current viewer frame. You can detach the graph to keep more space for the sliders.

Release a slider to apply an adjustment. The arrow keys make fine changes. **Undo** steps back through changes, and **Reset color** clears the selected clip’s grade without removing motion, opacity, blend or fades. The source file stays intact.

![Advanced color settings and a brightness histogram next to the viewer](assets/advanced-color.png)

## Arrange your windows

**Window** appears in the project toolbar and on the Mac menu bar. A checkmark means a panel is open. Choose a name to show or hide it. Some panels belong to a particular room. In Edit, the clip Inspector, Color Footage and Motion share one dock when attached. Detach a page to see it alongside the other controls.

![The Window menu shows checkmarks beside open panels](assets/window-menu.png)

Drag the short line between two panels to give one of them more room. Every room has these dividers. In Edit, drag the one above the timeline to make the viewer larger or smaller. In Shots, there is also one under the direction box and one under the take player. Double-click a divider for its usual size. With the keyboard, tab to a divider and use the arrow keys. Sizes are remembered on this device and saved with a workspace.

Use **Detach** in the top right of a panel. You can move its new window to another display. **Reattach** returns it to the editor. Closing just that window has the same effect. The **Window → Detach or reattach** submenu also works from the keyboard.

![A separate timeline window with Reattach at its top right](assets/detached-timeline.png)

Try **Window → Mixer** while editing to keep your picture, timeline and track levels together. Closing a panel in Story, Assets, Shots or Sound leaves a labeled tab. Click it to open the panel again. If you hide every panel in a room, use its **Show panels** action. **Window** also lists them all. To return all floating panels at once, choose **Window → Bring all panels back**. Use **Window → Workspace** to save a layout or opt in to restoring separate windows on matching displays. **Reset layout** restores the current preset.

## Match shots and sound

**Before generating**, open **Shots → Match & link shots** for missing clips, or **Match with assets** for text directions that name your approved images. In the review, **One model** uses the same endpoint for every shot, even if a different model would score better on one shot. Try a shared direction such as “Soft watercolor, muted greens, cool morning light.” The line stays with the project and goes with every shot made after it. To share the same palette reference, choose an approved Style image. Check the thumbnails and prices before generating. If there is no common model, change the lengths or references, or turn off One model.

**One look and one sound.** Video models make each shot on its own, so Aureon tells every one of them the same things. In a shot’s settings choose **Set one look and sound** to describe the look and the narrator’s voice once for the whole film. Unless you allow it there, every shot that makes sound is asked for its natural sound with no music, so one shot never has a score while the next has none. Everyone and everything a shot names is described from its card in **Assets**, in full. Choose the **info** button beside **Generate video** to read exactly what will be sent.

A linked set also includes the end of the preceding direction in the same scene. The provider does not see the previous video, so a model can still vary a design, change a voice or add music. Make another take of that shot, or give the film [one score](#give-the-film-one-score) and [one narrator](#give-the-film-one-narrator).

**For existing clips**, assemble a cut and choose **Sound → Match shots & sound**. Choose the adjustments you want and select **Create matched cut**. The original timeline stays in the bin.

- **Color** samples V1 shots and gently adjusts exposure, warmth and saturation toward the film’s median values. It leaves manual adjustments on those controls alone. It cannot redraw characters or change the style of an illustration.
- **Level** reduces jumps in linked video sound and softens clip edges. Existing volume keys and manual gain settings take precedence.
- **Split** processes audible linked video audio locally in stereo. Effects includes ambience, impacts and other sounds. Music estimates sustained tonal content. Voices, musical attacks and effects can bleed across tracks. Separately added cues stay in place. You need two unlocked lanes available after separating the video sound.
- **Music** starts muted by default. In Mixer use **Solo** to check each track, **Mute** to silence it, and **Volume** to balance it. Select a single sound segment for per-clip changes. The WAV files contain the mix as it sounded when split. Redo the split from the original cut if you change the picture timing.
- For a continuous soundtrack, tick **Add one score for the whole cut** before making the new cut, or use **Make a score** afterward. It uses an additional track. Or choose **Import score** to place your own music at the start, then trim the ending if needed.

## Add sound at the right moment

In Sound, move the playhead and choose **Set start**. Move to the end and choose **End at playhead**. Generate a cue or import your own audio. For a generated cue, listen, then **Keep** and **Insert**. The full source remains available when you insert a shorter range. For dialogue or footsteps, select a linked clip and choose **Sound edges** to adjust the sound separately.

In **Before the Rain**, listen for footsteps just before the second picture appears. They continue after the next cut. The hammer lands at the ten-second marker. Solo one track at a time in Mixer to hear the layers.

## Save, move and recover

Each edit saves locally. Use **Save** to keep a recovery snapshot inside the project folder. Keep a separate backup of the folder and any linked footage.

To move a project, open the menu beside its name and choose **Make a portable copy**. Choose a destination, then **Make copy → Show copy**. Your current project stays open. On the other computer, use **Open project** and choose the complete new folder ending in `.aureon`. Review [what travels with a copy](LOCAL-EDITOR.md#files-privacy-and-recovery) before sharing it.

If a project will not open and a saved backup is available, choose **Restore a copy**. The restored version opens in a separate folder. If the error names a missing file, reconnect the original using **Locate → Verify and relink**.

## Find your way back

| Goal | Action |
| --- | --- |
| Replay either tutorial | Choose **Help → Interactive tours** or press ⇧⌘G on Mac. |
| Check the installed version | On Mac, choose **Aureon.video → About** or **Check for Updates**. New versions [install themselves](INSTALL.md#updates-and-removal). |
| See keyframes better | Drag the line under a track name, or press **⌥+**. |
| Find a control | Press ⌘K or Ctrl+K and type a word such as “volume”. |
| Show or hide the guide | Use the book button. Help also has **Replay guide**. |
| Move by one frame | Use the left or right arrow while the editor has focus. |
| Try an edit safely | Choose **Ask** on the timeline. Preview Before and After. Choose a new copy if you want to keep both cuts. |
| Fix brightness or position | Open **Window → Color Footage** or **Window → Motion and keyframes**. |
| Work across displays | Choose **Detach** at the panel’s top right, then **Reattach** to bring it back. |
| Get back to one screen | Choose **Bring all panels back** or press ⇧⌘0 or Ctrl+Shift+0. |
| Free disk space | In Help choose **Preview storage**. Open projects keep the previews they are using. |
| Find a finished movie | Use **Show in folder** on the export receipt or **Last export** in the project bin on that device. |
| Find missing footage | Use **Locate** and select the matching original. Keep linked originals available until a portable copy is complete. |

An export uses the revision you started with. You may continue editing, and a later change will appear in your next export. The first generated take can fill an empty shot. It enters the timeline only when you insert it or build a cut.
