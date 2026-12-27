# Directing Motion Studio

[Editing guide](STUDIO.md) · [Writer setup and approvals](PROVIDERS.md#start-locally) · [Local checks](STUDIO-CHECKS.md)

## Render your first two takes

Open **Shots → Motion Studio → Drafts**. Both studies are editable. Opening one keeps the project’s current aspect ratio, so set the frame shape in Story before you render. A draft plays locally, and **Render** records a take in Shots.

| Example | Shape | Length | Seed | Beat list |
| --- | --- | --- | --- | --- |
| First Light | 16:9 | 12 s | 7 | [Six beats from mountain lake to orbit](../assets/motion/first-light.json) |
| Night Shift | 9:16 | 8 s | 19 | [Three beats for a vertical title sequence](../assets/motion/night-shift.json) |

![Three portrait moments from Night Shift showing the city, a ribbon wipe and the closing title](assets/night-shift.png)

**Night Shift** starts with three seconds on a wet city street. A two-second ribbon shot travels out and back. The ringed planet fills the final three seconds. At 24 fps the cuts land on frames 72 and 120, and the whole take contains 192 frames.

Try changing the third beat’s title. Then choose **Use frames → One shot per beat → Leave out titles**. You can now give each shot its own model direction while the original typography stays in your editable recipe. The resulting cards have no provider orders. Review their pictures, direction, compatible models and estimates in Shots.

## Build a multitrack cut

**Echo Station** is a 12-second exchange between a city and a remote relay. The signal passes through the aurora and a ringed planet. Two words arrive over a mountain lake.

![Echo Station with two generated video tracks, a graphics track, three sound tracks, named cues and independent animation and volume keys](assets/echo-station.png)

1. Create a project and set its shape to **Cinema (21:9)** in Story. In **Shots → Motion Studio**, start a new design. Name it **Relay 07**, give it a short direction and load the [four-scene recipe](../assets/motion/echo-station.json) using **Recipe → Apply recipe**. Set the duration to 12 seconds and the seed to 37. Render, keep and **Insert as scenes**. This gives V1 four 72-frame clips.
2. Start another design named **Carrier wave**. Load the [ribbon recipe](../assets/motion/echo-station-carrier.json) with a two-second duration and seed 43. Render it and choose **Keep**. In Edit, click **+ Video** to add V2. Click **+ Audio** twice to add A2 and A3.
3. Place the playhead at 2 seconds. In the bin, click **…** on Carrier wave, choose **Choose tracks at playhead**, then V2 and **Add to timeline**. Repeat at 8 seconds. Each ribbon now begins one second before a cut on V1 and ends one second after it.
4. For each ribbon, open **Inspector → Motion**. Set the following keys in clip frames. The center key lands on the cut at 3 or 9 seconds. To change the effect without moving the cut, lower the opacity at frame 24.

| Clip frame | X | Y | Scale | Opacity |
| --- | --- | --- | --- | --- |
| 0 | 50% | 50% | 100% | 0% |
| 17 | 49% | 50% | 108% | 20% |
| 24 | 50% | 50% | 116% | 91% |
| 30 | 51% | 50% | 120% | 43% |
| 47 | 50% | 50% | 130% | 0% |

In **Sound**, use the local **Sound studio** to make Wind, Rain and Impact. Keep the cues. In the bin, use **… → Choose track at playhead** to place each one. The following settings give you a starting mix. Fade lengths are in frames.

| Cue | Track | Starts | Length | Level | Pan | Fade in / out |
| --- | --- | --- | --- | --- | --- | --- |
| Wind | A1 | 0 s | 12 s | 91% | Center | 16 / 24 |
| Rain | A2 | 0 s | 4 s | 36% | 12% left | 9 / 28 |
| Impact | A3 | 3 s | 1 s | 64% | 32% left | 0 / 5 |
| Impact | A3 | 9 s | 1 s | 70% | 32% right | 0 / 5 |

Ride the wind down over Orbit, then bring it back as the second ribbon peaks. Solo A3 and play across the two cuts. Listen for the first impact on the left and the reply on the right. Turn off Solo before export.

In **Graphics**, use the **Decoder** template on G1 for the first and last three seconds. Use “NO CONTACT” and “ECHO STATION   /   03:17 UTC” at the start. For the reply, use “STILL HERE” and “INCOMING   /   RELAY 07”. Place both below the center line. The lettering stays editable when you replace an underlying shot.

To try a video model on just one scene, reopen Relay 07 and prepare the frame you want in **Use frame**. Check the attached image, prompt and cost in Shots. Once you have a take, [replace the selected picture on a copy of the cut](STUDIO.md#continue-with-a-video-model).

## Make a recipe by hand

In **Drafts → Start a new design**, enter a short direction. Choose **Recipe**, paste the JSON below, then choose **Apply recipe**. Set the duration and seed separately.

```json
{
  "beats": [
    {
      "scene": "city",
      "accent": "#ff4872",
      "sky": "#30235e",
      "headline": "02:17",
      "detail": "AFTER HOURS",
      "layout": "lower",
      "curve": "smooth",
      "join": "cut",
      "weight": 3,
      "energy": 130,
      "picture": 0
    }
  ]
}
```

The top level has one key, `beats`, with one to six objects. Each object needs all eleven fields. The reader accepts up to 12,288 bytes of JSON. The editor validates the data before drawing. No script, URL, file path or tool invocation is required.

| Field | Values | Effect |
| --- | --- | --- |
| `scene` | `ridge`, `ocean`, `city`, `aurora`, `orbit`, `ribbon` | Selects the procedural environment |
| `accent`, `sky` | Two `#RRGGBB` strings | Set the accent light and background colors |
| `headline`, `detail` | Strings up to 96 UTF-16 code units each, with no control characters | Use an empty string for a line you want to omit |
| `layout` | `center`, `left`, `lower` | Places type. When a picture is present, text moves below it |
| `curve` | `linear`, `smooth`, `reverse`, `return`, `hold` | Controls the camera’s path through time. Hold uses the middle pose |
| `join` | `cut`, `dissolve`, `wipe`, `dip` | Leads into this beat. The first beat has no incoming join |
| `weight` | Integer from 1 to 8 | Divides the total running time proportionally |
| `energy` | Integer from 0 to 200 | Scales movement. The baseline is 100 |
| `picture` | 0 or a valid one-based index | 0 uses the scene alone. Other numbers refer to the ordered approved pictures in this direction |

## Work with two writers

1. Make a local sketch first. You can also paste either example into **Recipe**. Add any approved images by their `@name.view` references and choose **Pictures** to refresh.
2. Pick a connected writer, enable **Refine**, and give it a bounded task. Try “Keep the words, beat order, pictures and durations. Make the sky progressively darker. Use a single warm accent across all three beats.”
3. Inspect the exact text and selected account before sending. The review includes the direction, aspect ratio, duration, picture count, ordered names and views, plus the previous recipe when refining. No image files accompany this text request.
4. Switch to the other writer and ask for a second pass. Try “Preserve the colors and pacing. Give the middle shot a returning camera and make the last join a dissolve.” Review the request again.
5. Compare using **Swap draft**. Check lettering, beat boundaries, color, framing and the selected pictures. Save a draft before making more variations. You control the final render.

For implementation details, the [scene reader](../creative/MotionRecipe.cpp) produces the schema, the [desktop controller](../apps/desktop/MotionStudio.cpp) handles consent and draft recovery, and the [frame compositor](../creative/MotionPaint.cpp) combines the [scene renderer](../creative/MotionArt.cpp), pictures and type. [The local provider](../creative/LocalProvider.cpp) hands those frames to the encoder. A codec compresses the frames. The scene code creates the imagery.
