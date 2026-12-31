<p align="center">
  <img src="apps/desktop/platform/aureon-video.png" alt="" width="88">
</p>
<h1 align="center">Aureon.video</h1>
<p align="center">
  <strong>Turn an outline or your own footage into a short film.</strong><br>
  Plan shots, direct AI models, cut picture and sound, and export from one desktop editor.
</p>
<p align="center">
  <a href="https://github.com/MatthewLopez1990/Aureon.video/releases/download/v0.4.0/Aureon.video-0.4.0-macOS-universal.dmg"><strong>Download for Mac</strong></a>
  &nbsp; · &nbsp; <a href="https://github.com/MatthewLopez1990/Aureon.video/releases/tag/v0.4.0">v0.4.0 release</a>
  &nbsp; · &nbsp; <a href="#your-first-movie">Get started</a>
  &nbsp; · &nbsp; <a href="#example-films">Example films</a>
  &nbsp; · &nbsp; <a href="docs/README.md">Documentation</a>
</p>
<p align="center">macOS 13 or later &nbsp; · &nbsp; Apple silicon and Intel &nbsp; · &nbsp; Signed with Developer ID &nbsp; · &nbsp; Notarized by Apple</p>

[![First Snow in Aureon.video. A fox crosses a snowy clearing above three edited shots and separate wind, footsteps and chimes tracks.](docs/editor.png)](docs/editor.png)

<p align="center"><em>First Snow</em> · 12 seconds, three shots and three sound tracks. <a href="#example-films">Open the editable project</a></p>

> [!WARNING]
> **Aureon.video is in beta.** It is still being built and tested. Expect bugs, unfinished parts and changes between versions, and do not rely on it alone for work you cannot redo. Keep separate copies of your footage and projects, and check each exported movie before you share it. Paid AI services bill you directly, so check their price before you approve a request. The software comes [without a warranty](LICENSE).
>
> Trying it out helps. [Tell us what went wrong](https://github.com/MatthewLopez1990/Aureon.video/issues/new/choose), or see [what has not been tested yet](docs/VERIFICATION.md#what-still-needs-a-physical-or-human-check).

## Index

[Install](#install-on-mac) · [First movie](#your-first-movie) · [Story to edit](#from-idea-to-edit) · [Models and costs](#ai-and-privacy) · [Color and windows](#color-and-windows) · [Examples](#example-films) · [Export](#save-and-export) · [Help](#help) · [Build](#build-and-contribute) · [License](#license)

## Install on Mac

1. Download the [universal Mac disk image](https://github.com/MatthewLopez1990/Aureon.video/releases/download/v0.4.0/Aureon.video-0.4.0-macOS-universal.dmg).
2. Open the disk image and drag **Aureon.video** into **Applications**.
3. Eject the disk and open **Aureon.video** from **Applications**. You can edit, play and export offline without an account.

<details>
<summary>Show the installation animation</summary>

<p align="center">
  <img src="docs/assets/install.gif" width="610" alt="Drag the Aureon.video icon onto the Applications folder and eject the disk once the copy finishes.">
</p>

</details>

**Updates.** New versions [install themselves](docs/INSTALL.md#updates-and-removal) when you quit. You can turn that off in **Check for Updates**.

[Installation and troubleshooting](docs/INSTALL.md) · [Download checksums](https://github.com/MatthewLopez1990/Aureon.video/releases/download/v0.4.0/SHA256SUMS.txt) · [Build on Windows or Linux](docs/BUILD.md)

## Your first movie

Open **Projects → Tutorials** and choose a walkthrough. Click the highlighted control to try it, use **Next** or **Back** to explore, or **Skip** to leave. You can replay either tour from **Help → Interactive tours**.

| Learn the editing basics | Make a film with AI |
| :---: | :---: |
| [![The editing tour highlights Play beside the practice clip](docs/assets/editing-tour.png)](docs/assets/editing-tour.png) | [![The AI filmmaking tour highlights the Story outline field](docs/assets/ai-tour.png)](docs/assets/ai-tour.png) |
| Practice playback, trimming, undo and export. | Start with an outline, choose a budget and plan your first shot. |

**Try an eight-second edit.** Choose **Try a sample** on Projects. Press <kbd>Space</kbd> to watch the balloon flight. Choose **Trim to 8 seconds → Save your movie → Export movie**. Select **Play movie** to watch the result or **Show in folder** to find it.

**Bring your own footage.** Drop a clip on Projects, keep **Copy the original into this project** checked and choose **Add to timeline**. Press <kbd>S</kbd> to split at the playhead or <kbd>T</kbd> for an exact trim.

## From idea to edit

Choose **New project → Create project**. Connect a service or choose **Skip setup** to practice with **Quick plan**, **Sample art** and **Storyboard**. These tools run locally. You can switch rooms at any time or choose **Start in Edit**.

### Story

Write the overall idea in [Story](docs/assets/story-plan.png). On a supported Mac, use the [microphone](docs/GETTING-STARTED.md#dictate-text-on-mac) to dictate. Try this outline with a 12-second target.

> An orange fox steps into the first snow. A branch drops white flakes on her nose. Her tracks lead home.

Choose **Draft story outline** for writing help or **Find assets** to identify characters, places and props. Saving your story leaves the shot board alone.

### Assets

Choose **Sample art** to practice with the included illustrations or a connected image model to create your own. Check the view count and estimate, then click once to start the set. Characters get separate front, profile and back pictures. Ask for a close-up or long shot to add those views.

| While images are running | When the views are ready |
| :---: | :---: |
| [![Five sample images in progress with separate stop controls for the fox’s front, profile and back](docs/assets/fox-batch.png)](docs/assets/fox-batch.png) | [![Three individual fox reference pictures ready for use in shots](docs/assets/reference-views.png)](docs/assets/reference-views.png) |

- **Generate all** fills missing views across the library. Up to five independent images can run together. You can keep editing while they finish.
- Use the [pencil on one view](docs/assets/view-editor.png) to change just that angle. **Stop this view** leaves the others running. The trash button removes an unwanted picture from future selections.
- For matching characters, Codex creates the front image first and uses it to guide the other views. Apple Image Playground asks you to choose each result in its own window.

### Shots

Choose a video model, then **New shot** to write a single direction. Your model stays until you change it. In **Plan from Story**, choose **Text only** to plan without pictures, or **Match assets** to use approved images. A text model can work directly from an outline. Without a connected video provider, Storyboard makes a local preview. In **Shots → Plan from Story**, select a section, highlight a few words or use the full story. Set the length for that passage. Your original outline stays intact.

| Plan a section | Review the shot board |
| :---: | :---: |
| [![The middle sentence selected for a five-second plan](docs/assets/plan-section.png)](docs/assets/plan-section.png) | [![Three storyboard shots with a selected reference, duration and take](docs/assets/shots-board.png)](docs/assets/shots-board.png) |

Use **Edit** on a proposed shot to change its scene, title, timing or full direction. Select a subject to attach it or select it again to remove it. **Use text only** detaches all pictures. Use the microphone in a prompt on a supported Mac. Saved shots have **Edit shot** and version history.

Choose **Shots only** to edit the directions first, or use the button showing the number of videos or storyboards to start the batch. A **take** is a version of one shot. [Compare takes side by side](docs/assets/compare-takes.png) and keep the one you want.

### Edit and Sound

Press <kbd>⌘</kbd> <kbd>J</kbd> to [ask for an edit](docs/GETTING-STARTED.md#ask-for-an-edit), or open **Words** to [cut by reading the transcript](docs/GETTING-STARTED.md#edit-by-reading).

**Let Astra cut the film.** With ChatGPT connected, [Quick Edit](docs/GETTING-STARTED.md#make-a-tighter-cut) looks at frames of every shot and listens to its sound, then trims, joins and mixes a new version. Sounds overlap and lead into the next shot instead of stopping at each cut. Choose **Keep my shots** to polish a cut you made yourself.

**Give it one score.** Generated shots often bring their own music, which starts over at every cut. [Make a score](docs/GETTING-STARTED.md#give-the-film-one-score) in Sound takes that music out, keeps the voices and natural sounds, and writes one piece for your story, timed to the exact seconds of your cut. Real recorded instruments inside the app play it for free, or a music model on fal does.

**Give it one narrator.** Generated shots often speak with a different voice each time. [One narrator](docs/GETTING-STARTED.md#give-the-film-one-narrator) has a single voice say every line again and keeps the sounds around it. Use a voice from your film, a ready-made one, or your Mac’s own for free.

Choose **Build starter cut** to arrange your shots on a new timeline. If the review appears, choose **Create new cut**. Your earlier cut stays available. Trim the picture in **Edit**, then choose **Next · Sound** to place cues and balance tracks.

## AI and privacy

Choose **Set up video & AI** on Projects or **Aureon.video → Connections** on Mac. You can add, switch or remove accounts later. Online access starts off.

| Connection | What it does |
| --- | --- |
| [Video APIs](docs/assets/connections.png) | Connect fal, Runway, Replicate, Grok, Luma or WaveSpeed with a key, or use a private Higgsfield broker. A website subscription may require separate API credits. |
| [Writing and images](docs/PROVIDERS.md#writing-and-images) | Use ChatGPT through Codex or Claude through Claude Code for writing. Codex can generate images when your plan supports it. For manual model selection, open ChatGPT and import the result. Gemini supports copy and paste. |
| [Local tools](docs/PROVIDERS.md#start-locally) | Practice with sample artwork and storyboard cards. On compatible Macs, use Apple’s on-device writer or Image Playground. You can also connect a local Ollama model. |

### Choose a video model

Use the magnifying glass beside a video or image selector to [compare hosted models](docs/PROVIDERS.md#supported-models). The browser lists 49 video and 11 image options. Where available, Elo shows how people rated the model against others performing the same task. Choose **fal catalog** while online to browse additional models. Use **Set up** to configure one for the open project.

Compare options such as Kling 3 and 4, LTX 2.3, Wan, Gen-4.5, Veo 3.1 and Seedance. Filter for text, a starting frame, multiple images or audio. Each option lists its supported lengths and estimated rate.

For a shot with the fox’s approved profile, try `@Fox.profile lifts her nose as snow falls from the branch above her. Locked camera. Keep the pines still.` Choose **ⓘ** in Shots to see the exact wording and attached images before sending.

| Check what fits the budget | Inspect the model input |
| :---: | :---: |
| [![A five-second example estimated at $0.42 with a $0.25 project limit, a suggested limit and a free preview option](docs/assets/shot-budget.png)](docs/assets/shot-budget.png) | [![The resolved video prompt and the approved fox profile that will accompany it](docs/assets/video-prompt.png)](docs/assets/video-prompt.png) |

**Control spending.** Projects start in **Free only** mode. In this example, the **&#36;0.25** preset is below the **&#36;0.42** estimate for five seconds of video. Choose the suggested limit or **Free preview**. Changing a limit never orders media. The suggested amount includes earlier reservations and recorded charges. Providers set the final bill and subscription limits.

**Recover an interrupted request.** Open **Jobs** and choose **Resume** to check a saved request. For a missing receipt, look up the **Request ID** in your provider’s history before trying again. Stopping a submitted request may still incur a charge.

[Set up each service](docs/PROVIDERS.md#connect-a-hosted-service) · [Defaults and limits](docs/PROVIDERS.md#defaults-and-spending) · [Supported models](docs/PROVIDERS.md#supported-models) · [What gets sent](docs/PROVIDERS.md#what-approval-covers) · [Security](SECURITY.md)

## Color and windows

Select a picture clip in **Edit**, then choose **Window → Color Footage**. Start with exposure, contrast, temperature and saturation. Open **Advanced** for shadows, highlights, black and white levels and tint. Use **Scopes** to see a luma or RGB histogram.

| Grade the picture | Balance the soundtrack |
| :---: | :---: |
| [![Advanced Color Footage controls and brightness histogram beside the balloon clip](docs/assets/advanced-color.png)](docs/assets/advanced-color.png) | [![The First Snow sound room with a score for the whole film and separate wind, footsteps and chimes tracks](docs/assets/sound-mixer.png)](docs/assets/sound-mixer.png) |

Use **Window** to show or hide panels. Drag the divider between two panels to resize them. Choose **Detach** at the top right of a panel to move it to another screen. **Reattach** returns it to the editor. [Arrange your workspace](docs/GETTING-STARTED.md#arrange-your-windows).

## Example films

[Download all three editable projects and MP4s](https://github.com/MatthewLopez1990/Aureon.video/releases/download/v0.4.0/Aureon.video-0.4.0-examples.zip). Unzip the folder, choose **Open project** and select a whole `.aureon` folder. The stills below come from the released movies.

| Golden Hour · 8 s | Before the Rain · 12 s | First Snow · 12 s |
| :---: | :---: | :---: |
| [![Balloon over an alpine lake](docs/assets/film-golden-hour.jpg)](docs/assets/film-golden-hour.jpg) | [![A man crosses a half-built deck under gathering clouds](docs/assets/film-before-the-rain.jpg)](docs/assets/film-before-the-rain.jpg) | [![A fox raises her nose in the snow](docs/assets/film-first-snow.jpg)](docs/assets/film-first-snow.jpg) |
| Match the frame numbers to the one-second ticks. | Hear the footsteps begin before the picture cuts. | Explore [the finished cut](docs/assets/first-snow.png) and compare shot revisions. |

You can open *Before the Rain* directly from Projects with **Explore a 12-second film** or **Example film**. [See the artwork and prompts behind the films](docs/artwork/README.md).

## Save and export

- **Save** creates a backup inside the project. Aureon records edits as you work. The default Mac project location is `~/Movies/Aureon`.
- **Make a portable copy** in the project menu gathers originals, takes, references and history. Review prompts and account labels before sharing.
- **Export** writes an H.264 movie from the revision you started with. Choose MP4 for AAC audio or MOV for uncompressed PCM.

The [editor guide](docs/LOCAL-EDITOR.md#graphics-sound-and-sharing) covers the Graphics tab, volume keyframes, EQ and optional YouTube upload.

Aureon supports up to 36 minutes per source and sequence, 16 video tracks, 8 graphics tracks and 32 audio tracks. Supported HDR phone clips are tone-mapped for SDR editing and delivery. Detailed footage can reach preview limits sooner. [Formats and practical limits](docs/LOCAL-EDITOR.md#formats-and-practical-limits)

## Help

| Goal | Action |
| --- | --- |
| Learn a control | Hover over it for a hint. Press <kbd>⌘</kbd> <kbd>K</kbd> on Mac or <kbd>Ctrl</kbd> <kbd>K</kbd> elsewhere to find a tool. |
| Reopen a tutorial | Choose **Help → Interactive tours**. For the short editing guide, use **Help → Replay editing guide**. |
| Recover a panel | Choose **Window → Bring all panels back** or press <kbd>⇧</kbd> <kbd>⌘</kbd> <kbd>0</kbd> on Mac. |
| Reconnect footage | Choose **Locate** and select the original file. |
| Restore a project | Choose **Restore a copy** if a saved backup is available. The original stays in place. |
| Check the installed version | Choose **Aureon.video → About Aureon.video** on Mac. |

[All guides](docs/README.md) · [Known limitations and test results](docs/VERIFICATION.md) · [Report a bug](https://github.com/MatthewLopez1990/Aureon.video/issues/new/choose) · [Report a security concern](SECURITY.md)

## Build and contribute

The C++20 edit model can be tested without Qt. The desktop app uses Qt Quick, SQLite and separate FFmpeg tools. An optional Go broker supports hosted generation.

[Build the application](docs/BUILD.md) · [Explore the architecture](docs/LOCAL-EDITOR.md) · [Contribute](CONTRIBUTING.md) · [Changelog](CHANGELOG.md)

## License

Aureon.video’s original code and documentation are available under the [MIT License](LICENSE). See the [third-party notices](THIRD_PARTY_NOTICES.md) and [matching dependency sources](https://github.com/MatthewLopez1990/Aureon.video/releases/download/v0.4.0/Aureon.video-0.4.0-third-party-sources.zip) for Qt, FFmpeg, x264 and other components.

[Back to the index](#index)
