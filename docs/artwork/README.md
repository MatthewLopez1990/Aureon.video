# Sample film artwork

[Documentation index](../README.md) · [All prompts](PROMPTS.md) · [WebP assets](../../assets/films/)

The sample films use twenty still images created for this project with ChatGPT’s built-in image model. The app composites them locally. No model, service account or new image request is needed to open an example. The examples demonstrate an edit made from stills, layered motion, camera moves, environmental effects and sound.

## Motion Studio

The six [scene previews](../../assets/motion/) come from Aureon’s [procedural renderer](../../creative/MotionArt.cpp). Each uses the matching colors from the [First Light example](../../assets/motion/first-light.json), seed 7, progress 0.45 and energy 0.8. A 480 × 270 render is filtered to 240 × 135 and saved as WebP at quality 90. The editor draws the moving scenes from the recipe. These thumbnails only appear in the picker.

## Before the Rain

| Establish the deck | Follow the shipwright | Land the strike |
| :---: | :---: | :---: |
| ![Wide view of the unfinished ship](../../assets/films/rain-wide.webp) | ![The shipwright in the storm](../../assets/films/rain-follow.webp) | ![Iron nail on wet timber](../../assets/films/rain-impact.webp) |

Three separate [costume references](../assets/reference-views.png) preserve front, profile and back views. The final shot layers the [mallet](../../assets/films/rain-mallet.webp) over the nail at the ten-second marker. [Rain and reference code](../../creative/Artwork.cpp) controls the camera, spray, swing and wood fragments.

## First Snow

| Cross the clearing | Catch snow from the branch | Leave a trail |
| :---: | :---: | :---: |
| ![Fox in the trees](../../assets/films/snow-wide.webp) | ![Close view of the red fox](../../assets/films/snow-close.webp) | ![Paw prints leading into the forest](../../assets/films/snow-tracks.webp) |

The [winter renderer](../../creative/Winter.cpp) adds drifting powder and a brief flurry. The sample references include a separate front, profile and back view of the fox and a snow-covered branch.

## Golden Hour

![A balloon above the alpine lake on the Projects screen](../assets/projects.png)

[The practice clip](../../tests/fixtures/Landscape.cpp) combines an alpine lake and a separate transparent balloon. Its small frame numbers, color chips and timing marks let the [independent movie reader](../../tests/fixtures/VerifyMovie.swift) verify every frame after export.

## Changing a sample

Keep the filename in [the resource list](../../CMakeLists.txt) in sync with its consumers. Preserve transparency on the foreground balloon and mallet. Include your artwork’s provenance, framing and intended use with the change. Rebuild the sample movies, check the first and last frame, and run the [board tests](../../tests/BoardTests.cpp). Regenerate the screenshots from the actual editor so the documentation matches the release.
