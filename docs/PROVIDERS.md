# Connect video and writing accounts

[First film](GETTING-STARTED.md) · [Video setup](#connect-a-hosted-service) · [Writing and images](#writing-and-images) · [Costs](#defaults-and-spending) · [Provider references](#sources-for-request-and-response-mapping)

On **Projects**, choose **Set up video & AI**. You can also create a project first, including by importing your own clip. The guide opens when a video or writing connection is missing. Choose **Skip setup** to keep editing without being asked again. **Help → Connections** brings it back. Starting a built-in sample or reopening a project skips the guide.

![The first step in a new project lists the seven video services](assets/connections.png)

## Start locally

**Motion Studio** works without an account. Its local sketch, preview, frame export and H.264 rendering need no account. It renders six built-in scene types with editable camera movement, colors, typography and optional approved pictures. An optional writer receives the reviewed brief, duration, frame shape, picture count and the ordered @names and views you approved. **Refine** includes the current beat list. The writer receives no image or video files. The editor validates the reply against a small data format. It never runs scripts from the reply. **Use frames** can prepare one local shot for each beat, with or without the lettering. Choosing a hosted video service and generating a take is a separate action under the service’s usual limits. See [the walkthrough](STUDIO.md#motion-studio).

The writer adapters pass a scene schema using [Codex app server](https://learn.chatgpt.com/docs/app-server) `outputSchema` or the [Claude Code command line](https://code.claude.com/docs/en/cli-reference) `--json-schema` option. See [Structured Outputs](https://developers.openai.com/api/docs/guides/structured-outputs) for schema support. The [scene reader](../creative/MotionRecipe.cpp) independently checks the reply, including the actual number of approved images.

No server starts at launch. The Quick planner, three-angle sample art, animated boards and six synthesized sounds run locally. The Apple writing helper is available on supported systems with the language model enabled. The separate image helper requires macOS 26.4 or newer and Image Playground availability. It starts only after review, disables personalization, and can use an approved front, wide or main image when creating another view. Confirm a selection in the system window, then approve the new version in Assets. Cancelling keeps the current view.

An optional Ollama connection targets only the chat route on loopback port 11434. Start and manage your own local model separately. Enable connections, select Ollama in Story or the edit assistant, enter the installed model name and review the text. Aureon does not download a model or control how a third-party server processes its input. Use a trusted runtime with cloud forwarding disabled.

## Connect a hosted service

A video site can sell two different things. A monthly plan lets you make videos on its website. An **API key** is a private code that lets another app request a video from your account. Check the provider’s API credits and billing before using it in Aureon. Having a website subscription does not guarantee API credit.

1. Choose your service in **Video** and use its **Open** button. Sign in on the provider’s site. You can skip this step if you already have the key.
2. Create a key for running models. Use a name such as “Aureon” so it is easy to revoke later. Copy the full key while the site shows it. Keep passwords, session cookies and administrator keys out of Aureon.
3. Return to the same service. Keep **Personal** as the account name or give it a unique label. This label can appear in a shared project. Paste the secret into the masked field and choose **Save account**. Saving does not test the key or buy anything.
4. Turn on **Allow online access** when you are ready. On supported services you can choose **Check key**. This sends the key to the provider for a read-only account, credit or price check. It sends no script, images or project files. A successful response cannot guarantee model access or sufficient credits.
5. Continue to writing or choose **Defaults & limits**. In a project, open **Story** to check the time and budget before requesting media.

![Runway setup explains how to create a key and where to paste it](assets/key-setup.png)

| Service | Where to get access | Read-only check |
| --- | --- | --- |
| [fal](https://fal.ai/dashboard/keys) | Create a key for inference. Include the colon if shown. | Model pricing |
| [Runway](https://dev.runway.com/) | Create or open a developer project and choose **API Keys**. | Organization |
| [Replicate](https://replicate.com/account/api-tokens) | Create a token in **API tokens**. Paste the token by itself. | Account |
| [Grok](https://console.x.ai/) | Choose the team paying for video and open **API Keys**. | Key status |
| [Luma](https://lumalabs.ai/dream-machine/api/keys) | Use Dream Machine API keys with Ray 2 access. | Credits |
| [WaveSpeed](https://wavespeed.ai/accesskey) | Choose **Generate** under **API Keys** in the right organization. | Balance |
| Higgsfield broker | Ask your administrator for a trusted HTTPS server address and a private token. Keep the vendor key pair on the broker. | Ask the administrator |

An unavailable system credential store blocks saving. For the broker, use an HTTPS origin without a path, embedded credentials or query. Review the server and billing before acknowledging the trust checkbox.

**Change accounts.** Open a service to add another account, switch the active account or disconnect one using the trash button. Finish pending jobs before disconnecting. A replacement key gets a new identity even if you reuse an account label. To revoke a key for every app, visit the provider’s site.

## Ask Aureon

**Built in · no AI** and Apple’s writer work on this device. Ollama uses the server you chose. ChatGPT and Claude use your connected plan and show the exact text for approval first. Copy and paste is available for ChatGPT, Claude and Gemini.

**What is sent.** An assistant receives your request, the frame rate and length, a numbered list of clips with their file names, times, tracks and speed, the selection, the playhead and as much of the transcript as fits if there is one. The text is limited to 7,500 characters. Pictures, sound and file locations stay on this device.

**What comes back.** The reply can only choose from a fixed list of edits. Aureon checks every value against your cut, plans the result on a copy and leaves out any step that does not fit. Nothing changes until you choose **Apply**.

## Quick Edit

Start in **Edit → Quick Edit**. To recut from everything you have, open your original full-length assembly in the project bin first. The AI edit uses GPT-6.3 Astra through the connected ChatGPT account, and its subscription limits apply.

- **The edit** makes two requests. In the first, Astra looks at a sheet of frames from every shot, listens to its real sound, logs what happens and what is heard, and plans the cut. Aureon builds that cut on a copy. In the second, Astra checks pictures of every join together with the finished sound and corrects what it finds. If the second reply cannot be used, the first plan stands and the result says so.
- **What it can do.** Trim and order shots, cut, dissolve or dip to black, start a shot’s sound before its picture or let it run on after, put overlapping sounds on two tracks, reuse a sound elsewhere, duck a pop, and set each sound as voice, effect or background. Aureon checks every value, keeps cuts out of words, balances loudness and matches color between shots that share a place.
- **Keep my shots** returns every shot once, in your order, with your in and out points. Only the joins and the sound change.
- **Max length** sets a ceiling of 1–1,800 whole seconds. Leave it blank for flexible timing.
- **One score for the whole film** adds one request to compose it. It also takes the music out of the shots, on your Mac. If composing fails, the built-in composer writes the score and the result says so.
- **Without AI** keeps your shots in order, overlaps and levels their sound, matches color and joins places with a dissolve. Nothing is sent.

**What is sent.** Frames and the sound of up to 64 visible shots, their names and descriptions, the frame rate, the transcript, your direction and the saved story. Grades, crops and overlays do not hide the source frames. Remove sensitive footage or hide its track first. File names, paths and your logo stay on this device. Words are transcribed on this computer first when a transcript is missing.

**What is saved.** A new version in the project bin. The original keeps its layers, music tracks and markers. Nothing is exported.

## Scores

**Sound → Make a score** has two parts: a composer who writes the music, and a player who performs it.

| Played by | How it works | Price |
| --- | --- | --- |
| Built-in orchestra | Plays every written note with the recorded instruments inside the app | Free |
| [Eleven Music 2.5](https://fal.ai/models/elevenlabs/music/v2.5) on fal | Plays from a description of every part, timed to your cut | $0.60 for each started minute |

The price was checked on 30 December 2026 and is on the button before anything is sent.

**How the composer works.** Astra or Claude first does what film composers call [spotting](https://en.wikipedia.org/wiki/Spotting_(filmmaking)): it reads the story, what is said and what each shot shows, and decides what the film is about, whose theme it needs, where it turns and where music should stay out of the way. Every section then gets one job in the story, and its mood follows from that. The advice it gets on speed, harmony and instruments for each mood is a digest of how film composers work, with help from a study of [how listeners hear emotion in film music](https://zenodo.org/records/17488748), a dissertation on [harmony that sounds like wonder](https://scholarsbank.uoregon.edu/bitstreams/9f1fff42-205e-4ccd-95df-48dab2abfdc5/download) and [research on scoring film clips with language models](https://arxiv.org/html/2503.08147v1). **Built in · no AI** writes a simpler score from your cuts and what happens in them.

**What is sent.** Astra receives one small frame from every shot. Astra and Claude both receive your direction, the saved story, what each shot shows, when it starts, what is said and when. A change to a score also sends the current one, and Astra hears the film’s sound. fal receives only a description of the music for each part, with its length. Your pictures, voices and project name do not go there. **Built in · no AI** with the built-in orchestra sends nothing.

**What is saved.** The notes or the description stay in the score’s sound file inside the project, so you can change it later. An ordered score counts toward the project limit and waits in the project until its cut is open.

**Taking the old music out** happens on your Mac and sends nothing. A trained network, [DBS-TIGER](https://huggingface.co/JusperLee/DBS-TIGER-DnR), tells music from voices and other sounds. Aureon then removes only the tones that stand out from the place around them, so water, wind and rooms keep playing. Each recording gets a second sound without its music, and your original files never change. A shot whose own sound is musical, such as a singing bird or a street musician, can lose some of it.

## One narrator

**Sound → One narrator** sends text to a voice model on fal and gets a recording of each line back. Prices were checked on 30 December 2026.

| Voice | Model | Price for 1,000 characters |
| --- | --- | --- |
| Your narrator’s own voice | [Chatterbox HD](https://fal.ai/models/resemble-ai/chatterboxhd/text-to-speech) | $0.04 |
| Ready-made voices | [ElevenLabs v4](https://fal.ai/models/elevenlabs/tts/eleven-v4) | $0.08 |
| This Mac | The voice chosen in System Settings | Free |

**What is sent.** The text of each line you ticked. For your narrator’s own voice, also one sample of up to 15 seconds, with the sounds around the voice taken out. The film, its pictures and its project name stay on your computer, and so does everything when you choose **This Mac**. If the narrator is a real person, ask them before you copy their voice.

**What stays here.** Finding the lines, telling the voices apart, taking the old voice out of a recording and checking the new one all happen on your Mac, with Apple’s voice isolation and speech recognition. Lines count toward the project limit like any other order. If one fails, the rest go in and only that line is ordered again.

## Change a finished shot

**Fix or change this shot** in Edit can send part of a shot to a video editing model on fal. Prices were checked on 23 December 2026 and include the footage sent and returned.

| Model | Price per second | Length |
| --- | --- | --- |
| [Kling 4 Edit](https://fal.ai/models/kling/v4/video-to-video/edit) · 720p | $0.188 | 3–30 s |
| [Kling 4 Edit](https://fal.ai/models/kling/v4/video-to-video/edit) · 1080p | $0.282 | 3–30 s |
| [Grok Imagine Edit](https://fal.ai/models/xai/grok-imagine-video/edit-video) · 720p | $0.08 | 1–8 s |

**What is sent.** The text and a silent copy of the chosen range. The review shows the model, length and total before anything leaves your computer.

**Let ChatGPT look at the shot** uses the connected plan. It sends your words, up to 300 small numbered frames of that shot and the frames the local check suspects. Sound, filenames and paths stay local. Its answer can only suggest frames to smooth or a description to review.

## Make thumbnails

The YouTube sheet lists ChatGPT first when its plan is connected. With **From this picture**, one frame goes with the text, and fal offers [Nano Banana 2](https://fal.ai/models/fal-ai/nano-banana-2/edit) ($0.08), [Nano Banana Pro](https://fal.ai/models/fal-ai/nano-banana-pro/edit) ($0.15) and [Nano Banana](https://fal.ai/models/fal-ai/nano-banana/edit) ($0.0398) for each picture. With **Words only**, no picture is sent and every connected image model is available. The headline is drawn on your computer and is not part of the request.

## Match video models

**One model** limits the review to endpoints compatible with every included shot. The strategy chooses among these options within the combined budget. The prompts include the shared direction and the preceding shot’s action in the same scene, if available. The optional style selection adds an approved reference to the reviewed shots. Review prompts, thumbnails and total price before submitting. Turn off One model for independent choices. See [Match shots and sound](GETTING-STARTED.md#match-shots-and-sound).

**Use generated images.** Naming a character in plain text does not attach an image to a saved shot. Check the pictures shown on each shot. Choose **Match with assets** to suggest approved views for text-only shots with no take. Review the matched images, models and costs. Generating saves new versions and starts new billable requests. Backing out keeps the existing shots unchanged. For exact control, edit the direction and use mentions such as `@Fox.profile` and `@Forest.wide`. Select **References** for a new composition or **Start image** to animate a single picture, including its background.

**Recover an interrupted batch.** If a shot is paused, choose **Review blocked job** or select the shot and choose **Resume**. Resume checks the existing receipt, and does not order another take. Use the original account with online access enabled. When the video is ready, review it before generating missing shots. **Not sent** means the app stopped the item before submission. A job marked **Check provider** has no confirmed receipt. Check your provider’s history and use **Request ID** in Jobs. A provider can expire results, so save any available copy and import it before ordering a replacement.

For scripted recovery, start the editor with `--resume-video /absolute/path/Project.aureon RECEIPT` using a receipt from Jobs. The project must be writable and the video must already be paused with that exact saved receipt. This command does not enable online access, accept a different receipt or submit new media. Opening the project normally does not run this check.

In **Shots**, use **Match & link shots** on a proposed shot plan or on the list of missing takes. Use **Match model to shot** for a single saved direction. The review uses connected video services with known estimates. It checks the complete expanded prompt, duration, aspect ratio, reference count, sound requirement and remaining project budget. No footage is ordered until you choose **Generate**. Review the displayed account and cost for every shot, since the selection can span providers.

**Prefer detail** gives priority to indexed images for multiple characters, higher output resolution and Pro variants. **Lowest cost** selects the least expensive compatible set. Both retain the current approved references. A plan can include a text-only establishing shot and a separate reference model for character action. To animate a specific still, attach the intended image and say “Animate this image” in the shot direction. For an original scene with the same cast, name the people actually visible and describe the setting. The estimates and capability rules cannot predict artistic quality. The manual model selector remains available.

## Writing and images

Choose **Writing & images** and select a writer. Signing in uses a separate profile for Aureon on this device. The official client handles login and refresh. You may need to sign in again even if your normal desktop app is already signed in. No developer API key is needed for these subscription options.

![Writing options for ChatGPT, Claude and Gemini](assets/writing-services.png)

- **ChatGPT** uses the [Codex app server](https://learn.chatgpt.com/docs/app-server) and its [managed ChatGPT login](https://learn.chatgpt.com/docs/auth). Install a recent ChatGPT Mac app with Codex or the [official Codex CLI](https://developers.openai.com/codex/quickstart/), choose **Check again**, then **Sign in with ChatGPT**. Finish in your browser. Account and workspace policies determine availability.
- **Claude** uses the [Agent SDK through Claude Code](https://code.claude.com/docs/en/headless). Install [Claude Code](https://code.claude.com/docs/en/quickstart), choose **Check again** and sign in with the Claude account that includes access. See [Claude plan usage](https://support.claude.com/en/articles/15036540-use-the-claude-agent-sdk-with-your-claude-plan).
- **Gemini** uses **Add copy & paste**. This option is also available for ChatGPT and Claude. Choose it in Story, copy the prepared prompt and paste it into the provider’s app. Paste its complete reply back in Aureon. A structured shot list or reference list needs the reply in the requested format. The Google sign-in stays in Gemini. See [Google’s guidance on third-party access](https://antigravity.google/docs/faq/).

In Story, choose **Draft story outline** to work on the narrative or **Find assets** to list visual references. For shots, use **Shots → Plan from Story** and select the passage to share. Writing suggestions are drafts. **Add without images** and **Shots only** save editable text. A button showing a generation count starts the entire batch. To improve one description, use **Refine prompt** in the shot or reference form. **Use prompt** returns the wording to the open form. Revised shot prompts must keep the original approved references in order.

**ChatGPT pictures.** Select **ChatGPT · Codex** when the connected client reports image generation. Codex chooses the [built-in image model](https://github.com/openai/codex/blob/main/codex-rs/ext/image-generation/src/tool.rs). A character set creates the front first. Aureon passes a verified copy of that result to later angles in the same set using the client's [local image input](https://developers.openai.com/codex/app-server/). A single-view remake sends the description without attaching older images. The provider controls identity matching and plan limits.

For other image models, use **ChatGPT · open app**, paste the prepared prompt, select an available model in ChatGPT and save the result. Choose **Import saved image** and **Use this image** to make it available to a shot. The same steps work with Gemini. The provider's website controls the available model list.

**Disconnect** removes a subscription choice. With online access enabled, Aureon also asks the client to sign out of its Aureon profile. Offline removal can leave a session at the provider. Use the provider’s session controls if necessary. **Remove copy & paste** removes a browser option. None of these actions cancel a subscription.

## Defaults and spending

The **Defaults & limits** step remembers your preferred video model, writer and image model on this device. The first video account you connect starts on its highest-rated model by Elo. After that, only you change the model. You can also change them in the editor. Online access starts off and remembers your choice. Launching Aureon, opening a project or restoring settings never starts a generation or verifies a key in the background.

Every project begins in **Free only** mode with a **$0 API limit**. Try **$0.25**, enter an exact cap or use the suggested amount to cover the current request, any reservations and recorded charges. Setting a limit never starts a generation. Use **Story → Film plan** to set an API budget in USD. You can also set the limit in Connections. The estimate accounts for confirmed charges, reservations, planned images, model price and supported clip lengths. For example, at Runway’s [Gen-4.5 rate](https://docs.dev.runwayml.com/guides/pricing/), $30 allows up to 250 seconds at $0.12 per second before other charges. The app uses the nearest supported duration within the requested time and available budget. A goal below the minimum clip length uses one minimum-length clip when affordable.

The planner uses [bundled rates](../providers/Routes.cpp). These are estimates and may differ from the provider’s latest prices. It reserves whole decimal megapixels for [FLUX Schnell](https://fal.ai/models/fal-ai/flux/schnell), rounding a 1024 × 1024 image up to two units as a conservative allowance. An unknown estimate or outstanding cost blocks paid requests under a limit. **No app limit** permits unpriced generation. Provider rates, taxes and extra usage may change the final bill. For a strict maximum, also set a limit with the provider.

Writing subscriptions and the Codex image tool use your provider plan. The local API budget cannot control a provider’s overage, credit or extra usage settings. Check those separately. A failed plan request never switches to a paid API key. While offline, you can still use local tools or manually copy a prompt to another app.

## Supported models

**Compare quality.** Elo reflects preferences in paired comparisons. Higher scores indicate more wins against other models on the same board. Small differences may be within the uncertainty of the results. Aureon bundles a December 21, 2026 snapshot of the Artificial Analysis v2.1 boards for [text to video](https://artificialanalysis.ai/video/leaderboard/text-to-video), [image to video](https://artificialanalysis.ai/video/leaderboard/image-to-video) and [text to image](https://artificialanalysis.ai/image/leaderboard/text-to-image). Choose **Highest Elo** to sort within each task. Compare text prompts with text prompts and starting frames with starting frames. Scores describe the tested model, and your settings may differ. A missing score means no verified match for that variant or input. Ratings choose the starting video model for a new setup. They do not change your own choice, automatic matching, prices or existing approvals.

**Browse fal.** Use the magnifying glass beside a video or image selector. The initial list shows Aureon’s supported API options. With online access on, **fal catalog** reads a page of up to 100 active endpoints from the public [fal models API](https://api.fal.ai/v1/models?category=text-to-video&status=active&limit=100). Switch the category to explore a different input type. **Load more** extends the searchable list. If fal limits requests, wait and retry the same page. The lookup sends no API key, project content or search text. Your account may have different access. **Aureon models** returns to the built-in list.

**Use a live model.** Choose **Set up** for any additional video or image endpoint. Aureon requests its input schema from fal. Check the suggested JSON, fill in any required values marked `null`, then choose **Use model**. Connect a fal account if prompted. The model appears in the picker while the project stays open. The video model you use is also kept, with its inputs, after you close the project or restart. Use the same catalog entry to change its inputs. Generate from Assets or Shots as usual.

- Keep `"$prompt"` to use the current direction. `"$seconds"` passes an integer shot length and `"$ratio"` passes the project framing. When the model uses a fixed duration, a string such as `"5s"` or an enum, use a value the model accepts. Check the model’s settings against the planned length.
- `"$image"` passes one approved shot reference or the asset’s approved view, falling back to its first view. `"$images"` passes a list. For other inputs, including audio and video, provide the appropriate public media URLs. The **Model API** button opens fal’s documentation. If a schema is unavailable, enter the model’s inputs manually.
- Jobs store these fields in the project. Do not include secrets or private links. A selection sends no generation request. Custom models have variable prices and require **No app limit**. Check provider charges and account limits first. Keep a spending limit active to block unpriced jobs.
- The provider validates the full request. Access, capacity, model-specific options and media requirements can still prevent generation. Aureon reads the first standard image or video result from a trusted media host. For other response types check the request on fal before retrying to avoid duplicate charges.

| Selection in the app | Accepted inputs in this build | Output |
| --- | --- | --- |
| fal Kling 3 Standard | Text or a separate start-image route with one approved image, 3–15 seconds | Standard video, optional generated sound |
| fal [Muse Video 2](https://fal.ai/models/meta/muse-video-2/text-to-video) | Text or one start image, 4–30 seconds | 720p with native sound |
| fal [Veo 3.1](https://fal.ai/models/fal-ai/veo3.1), [Fast](https://fal.ai/models/fal-ai/veo3.1/fast) and [Lite](https://fal.ai/models/fal-ai/veo3.1/lite) | Text or one start image, 4, 6 or 8 seconds | 720p, optional generated sound |
| fal [Kling 4](https://fal.ai/models/kling/v4/text-to-video) | Text or one start image, 3–30 seconds | 1080p SDR, start image sets framing |
| fal Kling 4 references | 1–10 stills, 3–30 seconds, separate numbered image cues | 1080p SDR |
| fal Kling 3 Pro | Text or one start image, 3–15 seconds | Pro video, optional generated sound |
| fal LTX 2.3 Fast | Text or one start image, even durations from 6 to 20 seconds | 1080p at 25 fps, optional generated sound |
| fal Wan 3.0 Draft | Text or one start image, 2–30 seconds | 480p, optional generated sound |
| fal Wan 2.7 | Text or one start image for 2–15 seconds, or 1–4 subject references for 2–10 seconds | 720p, with a 1080p reference option |
| fal FLUX Schnell, [Dev](https://fal.ai/models/fal-ai/flux/dev), FLUX.2 [Dev](https://fal.ai/models/fal-ai/flux-2), [Pro](https://fal.ai/models/fal-ai/flux-2-pro) and [Max](https://fal.ai/models/fal-ai/flux-2-max) | Text from the selected asset view | One PNG |
| fal Nano Banana [original](https://fal.ai/models/fal-ai/nano-banana), [Pro](https://fal.ai/models/fal-ai/nano-banana-pro) and [2](https://fal.ai/models/fal-ai/nano-banana-2) | Text from the selected asset view | One PNG |
| fal Nano Banana [2.1](https://fal.ai/models/google/nano-banana-2.1) and [3](https://fal.ai/models/google/nano-banana-3) | Text from the selected asset view, variable token pricing blocked under an active spending limit | One 1K PNG |
| fal ElevenLabs Sound Effects v3 | Text and 1–30 seconds | MP3 at 44.1 kHz, normalized to 48 kHz for editing |
| Higgsfield PixVerse V6 | Text or a separate route for the first and optional last images, 1–15 seconds | 720p, optional generated sound |
| Higgsfield Wan 2.7 | Text for 2–15 seconds or 1–5 references for 2–10 seconds | 720p |
| Higgsfield Soul 2 Standard | Text from an asset view | One image |
| Runway Gen-4.5 | Text up to 1,000 characters, with a separate first-frame route for one image, 2–10 seconds | 720p, 16:9 |
| Runway Gen-4 Turbo | One start image and up to 1,000 characters, 2–10 seconds | 720p |
| Runway Veo 3.1 and Veo 3.1 Fast | Text or one start image, up to 1,000 characters, 4, 6 or 8 seconds | 720p, optional generated sound |
| Runway MiniMax H3 Max Draft | Text or one start image, 5–15 seconds | 480p |
| Replicate Seedance 1 Lite | Text, one start image or 1–4 subject references, 5 or 10 seconds | 720p |
| Replicate Seedance 1 Pro Fast | Text or one start image, 2–12 seconds | 720p |
| Replicate Seedance 1 Pro | Text or one start image, 2–12 seconds | 1080p |
| Luma Ray 2 and Ray 2 Flash | Text, 5 or 9 seconds | 720p, 16:9 |
| Grok Imagine Video | Text, 1–15 seconds | 720p, 16:9 |
| Grok Imagine Video 1.5 and 1.5 Lite | Text, 1–15 seconds | 720p, optional generated sound |
| WaveSpeed Wan 2.2 | Text, 5 or 8 seconds | 720p, 16:9 |
| ChatGPT through Codex | Text and an optional same-set front frame | One image, model selected by Codex |

**Practice without a charge.** Leave the limit at $0. Select **Sample references** to see how the different angles work with included pictures, then select **Storyboard** for animated preview cards. No account is needed.

The [route registry](../providers/Routes.cpp) and [request mapper](../providers/Remote.cpp) specify the exact endpoint names and implemented fields. The model menu explains incompatible inputs. A whole character can supply several references. For a one-image model, bind one view such as `@Noah.profile` or change the model yourself. A model that works from words makes the shot without its pictures. The shot says so before you generate, and the pictures stay attached to it.

### Choosing a video input

Open the magnifying glass next to the current video model. The browser lists connected and unconnected services together. Choose a provider, search for a model or filter by the type of input. Connecting an option saves your choice. The information button in Shots shows the prompt after reference names are resolved and lists the attached views in order. It never sends a request.

![Video browser with provider and input filters, lengths and estimated prices](assets/model-browser.png)

- **Text** gives the model a written direction. Describe what moves, the framing, timing and what should stay unchanged. A precise example is “Locked camera. A red bicycle crosses from right to left. Keep the lighthouse centered.”
- **Start image** uses one approved frame to establish composition. Specify motion and any camera move you want. A front, profile or back image describes your starting point. Aureon replaces its internal mention with the subject’s display name before sending.
- **References** lets a compatible model use several approved pictures for identity or setting. Each picture is sent separately in the order of the mentions. The editor labels the subjects when it sends more than one.
- For a lower-cost first take, compare a short [Wan 3.0 Draft](https://fal.ai/models/alibaba/wan-3.0/text-to-video/api), [Seedance 1 Pro Fast](https://replicate.com/bytedance/seedance-1-pro-fast) or [Imagine Video 1.5 Lite](https://docs.grok.com/developers/models/grok-imagine-video-1.5-lite) request. Check the estimate before starting. Text and image variants can use the same provider account.

Aureon disables automatic prompt expansion on Wan text and start-image requests and on Runway MiniMax H3 Max. Wan 2.7 reference requests ask for a single continuous shot. For Seedance, starting a sentence with “Locked camera.” or “Static shot.” explicitly enables camera lock. The actual result still depends on the model.

## What approval covers

**Writing and plan images.** Review the passage or prompt before sending. The client receives the text, task instructions and, for writing, the required reply format. Aureon starts the client in a private temporary working directory and checks the stored account identity before requesting a result. The client may store session or output data according to its own settings. Clipboard handoff copies text locally and opens the service without putting the prompt in the URL. Your system’s clipboard history or sync settings may retain copied text.

**Video, image and sound APIs.** Check the model, account, number of outputs and estimate or plan usage beside the action. **Generate**, **Make**, **Remake**, **Retry** and the combined save-and-generate buttons start the selected work immediately. **Save only** and **Save changes** never order media. A video request can send the shot text and pinned pictures. A reference request uses the description with a single camera direction. The original notes stay in the project. API reference images are limited to 8 MiB each and 24 MiB total. Runway uses an inline image up to 5 MB. Aureon limits Replicate inline images to 256 KB each. Larger inline inputs are converted to temporary JPEG copies and reduced in size if needed. Original project images remain unchanged. Sound requests use a separate review. Estimates are stored in millionths of a US dollar.

**A set of images or videos** reserves its full estimate before the first submission. Aureon can run up to five independent image requests, one video or sound request and one Motion Studio render at a time. Codex creates the character front first when other views need it. Image Playground presents its system picker one image at a time. Each view has separate progress and cancellation. An interruption releases unsent items. Check any submitted job with the provider before requesting a replacement. Stopping the queue cannot undo an earlier charge.

The project writer saves an operation ID and approval digest before the request. A signed storage URL is temporary and kept out of project history. Approved requests persist their model, endpoint, adapter revision, original price basis and receipt. The desktop asks fal to disable stored request I/O and requests a one-day object lifecycle. These headers cannot guarantee deletion or supersede service terms. Any external media link may grant access to someone who receives it.

**Generation history** shows results, interruptions and provider receipts. Check a lost response with the original request ID. If verification fails, correct the ID without purchasing anything. **Record charge** lets you replace estimates with actual charges, including charges for failed or cancelled jobs with receipts. A pending operation never resubmits itself after restart. An uncertain POST can remain billable. Confirm status and any charge with the service. Only a verified result may become a take and its arrival never inserts it into a cut. Switching the editor offline or closing the app cannot cancel an already accepted request. Preserve the account connection until outstanding requests are reconciled.

Older valid receipts can remain visible after a model or price retires. A changed contract blocks replay. If history verification fails, the app preserves the stored record and disables new generation in that project. Existing local cuts remain editable.

For this release the editor offers provider cancellation for fal, Replicate and the private broker. Cancellation can race with processing. Interrupting a Codex request stops the local client, but plan usage may already have occurred.

## Sources for request and response mapping

- [fal queue API](https://fal.ai/docs/documentation/model-apis/inference/queue) and [file inputs](https://fal.ai/docs/documentation/model-apis/fal-cdn). The queue returns a request ID and operation URLs. A cancellation request can race with processing.
- [Kling 3 Standard text](https://fal.ai/models/fal-ai/kling-video/v3/standard/text-to-video/api), [Kling 3 Standard image](https://fal.ai/models/fal-ai/kling-video/v3/standard/image-to-video/api) and [LTX 2.3 Fast](https://fal.ai/models/fal-ai/ltx-2.3/text-to-video/fast/api) have different duration types and limits. Aureon exposes only the options it maps.
- [Kling 4 reference video](https://fal.ai/models/kling/v4/reference-to-video/api) accepts numbered still images. Aureon uses a single prompt, integer duration and SDR output. The listed estimate is for image references without video inputs or HDR.
- fal documents [Kling 3 Pro text](https://fal.ai/models/fal-ai/kling-video/v3/pro/text-to-video/api), [Kling 3 Pro image](https://fal.ai/models/fal-ai/kling-video/v3/pro/image-to-video/api) and [LTX 2.3 Fast image](https://fal.ai/models/fal-ai/ltx-2.3/image-to-video/fast/api) parameters and rates separately.
- fal’s [Wan 2.7 text](https://fal.ai/models/fal-ai/wan/v2.7/text-to-video/api), [image](https://fal.ai/models/fal-ai/wan/v2.7/image-to-video/api) and [reference](https://fal.ai/models/fal-ai/wan/v2.7/reference-to-video/api) schemas differ from [Wan 3.0 text](https://fal.ai/models/alibaba/wan-3.0/text-to-video/api) and [image](https://fal.ai/models/alibaba/wan-3.0/image-to-video/api). Aureon supports a maximum of four stills on the fal Wan reference path.
- [FLUX Schnell](https://fal.ai/models/fal-ai/flux/schnell/api) and [ElevenLabs sound effects v3](https://fal.ai/models/elevenlabs/sound-effects/v3/api) return image lists and an audio file respectively.
- fal’s [Chatterbox HD](https://fal.ai/models/resemble-ai/chatterboxhd/text-to-speech/api) takes `text`, `audio_url`, `high_quality_audio` and `seed`. [ElevenLabs v4](https://fal.ai/models/elevenlabs/tts/eleven-v4/api) takes `text`, `voice`, `seed` and `output_format`. Both return one audio file. Aureon sends one line in each request and keeps the seed the same, so the lines sound like one session.
- [fal data retention](https://fal.ai/docs/documentation/model-apis/media-expiration). Request history and media retention are separate controls.
- [Higgsfield authentication](https://docs.higgsfield.ai/docs/authentication), [request lifecycle](https://docs.higgsfield.ai/docs/concepts/requests), [idempotency](https://docs.higgsfield.ai/docs/concepts/idempotency), [polling](https://docs.higgsfield.ai/docs/concepts/polling), [billing and retention](https://docs.higgsfield.ai/docs/concepts/billing-and-retention). Vendor credentials are server-side. A broker connection is separate from a fal account.
- [PixVerse V6 text](https://docs.higgsfield.ai/docs/models/pixverse-v6/text-to-video), [PixVerse V6 image](https://docs.higgsfield.ai/docs/models/pixverse-v6/image-to-video), [Wan 2.7 text](https://docs.higgsfield.ai/docs/models/wan-2-7/text-to-video) and [Wan 2.7 references](https://docs.higgsfield.ai/docs/models/wan-2-7/reference-to-video) describe the video endpoints, durations and reference limits.
- Verified the upload initiation and payload mapping against the [fal JavaScript client](https://github.com/fal-ai/fal-js/blob/main/libs/client/src/storage.ts) and [Higgsfield Python client](https://github.com/higgsfield-ai/higgsfield-client/blob/main/src/higgsfield_client/http/client.py). The latter requests short-lived upload locations through the authenticated API, then uploads to the returned storage endpoint separately.
- Native credential stores use [Keychain Services](https://developer.apple.com/documentation/security/keychain-services) on macOS and [Windows Credential Manager](https://learn.microsoft.com/en-us/windows/win32/api/wincred/nf-wincred-credwritew) on Windows.
- The on-device writing option uses [Apple Foundation Models](https://developer.apple.com/documentation/foundationmodels/generating-content-and-performing-tasks-with-foundation-models) and [guided generation](https://developer.apple.com/documentation/foundationmodels/generating-swift-data-structures-with-guided-generation). The optional Ollama connection uses the [chat API](https://docs.ollama.com/api/chat) with [structured output](https://docs.ollama.com/capabilities/structured-outputs).
- [Image Playground’s view controller](https://developer.apple.com/documentation/imageplayground/imageplaygroundviewcontroller) lets a person choose an image in the system interface. Aureon sets [allowed styles](https://developer.apple.com/documentation/imageplayground/imageplaygroundviewcontroller/allowedgenerationstyles) to illustration, animation and sketch and excludes the [external provider style](https://developer.apple.com/documentation/imageplayground/imageplaygroundstyle/externalprovider).
- Runway’s [text field definitions](https://github.com/runwayml/sdk-python/blob/main/src/runwayml/types/text_to_video_create_params.py), [image field definitions](https://github.com/runwayml/sdk-python/blob/main/src/runwayml/types/image_to_video_create_params.py), [input requirements](https://docs.dev.runwayml.com/assets/inputs/), [task states](https://docs.dev.runwayml.com/api/) and [pricing](https://docs.dev.runwayml.com/guides/pricing/) cover Gen-4.5, Gen-4 Turbo, Veo 3.1, Veo 3.1 Fast and MiniMax H3 Max. The client sends the Runway version header for API requests.
- Replicate publishes [Seedance 1 Lite inputs](https://replicate.com/bytedance/seedance-1-lite/api/schema), [Lite rates](https://replicate.com/bytedance/seedance-1-lite), [Pro Fast inputs](https://replicate.com/bytedance/seedance-1-pro-fast/api/schema), [Pro Fast rates](https://replicate.com/bytedance/seedance-1-pro-fast), [Pro inputs](https://replicate.com/bytedance/seedance-1-pro/api/schema), [Pro rates](https://replicate.com/bytedance/seedance-1-pro) and the [prediction and file input API](https://replicate.com/docs/reference/http).
- Luma’s [video submission](https://docs.lumalabs.ai/reference/creategeneration), [status](https://docs.lumalabs.ai/reference/getgeneration) and [credits](https://docs.lumalabs.ai/reference/getcredits) endpoints support Dream Machine accounts. The editor treats Ray pricing as unknown.
- Grok’s [video API](https://docs.grok.com/developers/rest-api-reference/inference/videos), [generation settings](https://docs.grok.com/developers/model-capabilities/video/generation), [Imagine Video](https://docs.grok.com/developers/models/grok-imagine-video), [1.5](https://docs.grok.com/developers/models/grok-imagine-video-1.5) and [1.5 Lite](https://docs.grok.com/developers/models/grok-imagine-video-1.5-lite) rate sheets cover the 720p choices.
- WaveSpeed’s [Wan 2.2 guide](https://wavespeed.ai/docs/docs-api/wavespeed-ai/wan-2.2/t2v-720p) and [balance API](https://wavespeed.ai/docs/check-balance) describe the request, polling interval, results and rates for 5 and 8 seconds.

## Notes for maintainers

This local desktop integration uses OpenAI’s managed Codex app-server authentication. It does not copy an existing login or use the token-sharing preview of Sign in with ChatGPT. That preview [does not support hosted image generation](https://developers.openai.com/siwc/token-sharing-open-source/preview-limitations). Before adapting this code to a commercial or hosted service, check [OpenAI’s authentication guidance](https://learn.chatgpt.com/docs/app-server#auth-endpoints) and [Anthropic’s requirements](https://code.claude.com/docs/en/legal-and-compliance). The installed clients are separate products with their own terms.

The Codex and Claude Code clients run in dedicated profiles with separate sign-in state. The editor does not read token files. It avoids passing user material on the command line or inheriting API-key environment variables. Codex runs an ephemeral read-only thread with shell tools, hooks, apps, web search and plugins disabled. Claude runs in restricted safe mode with no ordinary tools or session persistence. The provider clients and their managed policies still control their own operations. The [subscription tests](../tests/SubscriptionTests.cpp) use disposable stand-ins for both executables. The optional `subscription_tests --check-installed` probe runs with fresh, signed-out profiles and expects sign-in to be required.

## Run the broker tests

```sh
cd broker
go test -race -count=1 -cover ./...
go vet ./...
```

The broker uses Go’s standard library. Tests inject a transport, including failures, and never require a service account. The desktop harness uses a memory vault and scripted replies. See [conformance checks](../CONTRIBUTING.md).

## Optional operator deployment

The repository contains [the broker](../broker/main.go), [request validation](../broker/schema.go) and [image upload handling](../broker/uploads.go). No deployment is provisioned by building the desktop app.

1. On an owner-controlled host, review the allowed models, network egress and account permissions. Build with `go build -trimpath -o aureon-broker .` inside the broker directory.
2. Provide `HF_API_KEY_ID`, `HF_API_KEY_SECRET` and a private random `AUREON_BROKER_TOKEN` of at least 32 characters through the host’s secret manager. The client receives only its scoped broker token. Keep all of these values out of source, URLs and logs.
3. The broker listens on 127.0.0.1 port 8799. An operator must supply a private authenticated HTTPS ingress, authorized users, transport security, request-size limits, rate controls, rotation and a log policy that excludes bodies, authorization headers and temporary media URLs. Treat this single-token service as a private operator deployment. Multi-tenant access control remains an operator responsibility.
4. The application needs the submit operation and status and cancellation paths for an existing receipt. The broker forwards only validated requests to the allowed vendor endpoints. Test against injected responses before enabling any live account. Any real API request, billable generation or deployment requires separate owner authorization.

The desktop, tests and demo projects contain no provider credentials. The conformance checks do not establish live account access or a provider’s final price.
