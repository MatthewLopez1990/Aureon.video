# Contribute to Aureon.video

A useful contribution can be as small as a clearer button name, a confusing step you can reproduce, or a short test that stops a damaged project from being overwritten. You can help without connecting an AI account. Please read the [community guidelines](CODE_OF_CONDUCT.md) before taking part.

[Report a problem](#report-a-problem) · [Suggest an improvement](#suggest-an-improvement) · [Set up a checkout](#set-up-a-checkout) · [Run checks](#run-checks) · [Submit a change](#submit-a-change)

## Report a problem

1. [Search existing issues](https://github.com/MatthewLopez1990/Aureon.video/issues) first. Add new evidence to an existing report if it describes the same behavior.
2. Try the problem in a disposable copy or one of the [example films](README.md#example-films). Keep the original and its backup safe.
3. [Open a bug report](https://github.com/MatthewLopez1990/Aureon.video/issues/new?template=bug.yml) with the version from **Help → About Aureon.video**, the operating system and processor, steps from a fresh launch, what you expected and what actually happened.

For a playback or export issue, include the container, codec, frame rate, clip length and the time at which the problem appears. If a screenshot helps, use sample footage and hide personal paths, account labels and prompts. Never attach keys or private projects. Follow [the private reporting guide](SECURITY.md) for security concerns.

**Example of a useful report**

> On 0.1.0 for Mac, I opened Try a sample, trimmed to eight seconds and saved an MP4. I expected Show in folder to select that MP4. Finder opened the folder with no selection. It happened twice with a new project.

That example illustrates the level of detail. It does not describe a confirmed defect.

## Suggest an improvement

[Describe the editing task](https://github.com/MatthewLopez1990/Aureon.video/issues/new?template=idea.yml), who needs it and where they get stuck. For a larger change, discuss the smallest useful version before committing to a design. A sketch, a keyboard sequence or an updated guide can help reviewers understand it quickly.

**Good first contributions** include testing the [first film guide](docs/GETTING-STARTED.md) on a smaller screen, improving a confusing error, adding an accessibility label or writing a boundary case for [the portable editor](core/edit/).

## Set up a checkout

[Fork the repository](https://github.com/MatthewLopez1990/Aureon.video/fork) and use your fork’s URL in the first command. If you have write access, clone this repository directly.

```sh
git clone https://github.com/MatthewLopez1990/Aureon.video.git
cd Aureon.video
git switch -c fix/describe-your-change
```

### Run a small test first

With CMake 3.25 or newer and a C++20 compiler you can build just the edit model. This path needs no Qt, FFmpeg, model or credentials.

```sh
cmake -S . -B build-core -DAUREON_CORE_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-core --config Release
ctest --test-dir build-core -C Release --output-on-failure
```

### Work on the desktop editor

Use the [build guide](docs/BUILD.md) for Mac prerequisites, Windows cross-compilation and Debian package names. On a prepared Mac, run these commands from the checkout.

```sh
scripts/build-mac.sh --setup
scripts/build-mac.sh --check
scripts/build-mac.sh
open build/Aureon.video.app
```

The initial setup downloads build dependencies. The ordinary test suite runs with networking denied. Use generated fixtures and temporary directories for tests. Keep your real Movies folder and provider accounts out of test runs.

## Find the right files

| Change | Start here | Check |
| --- | --- | --- |
| Timeline and edit rules | [core/edit](core/edit/) | [Edit](tests/EditTests.cpp) and [precision](tests/PrecisionTests.cpp) |
| Save, reopen or migrate a project | [storage](storage/) | [Revision history](tests/RevisionTests.cpp) and [portable copies](tests/PortableTests.cpp) |
| Playback or export | [media](media/) | [Media fixtures](tests/MediaTests.cpp) and [independent Mac reader](tests/fixtures/VerifyMovie.swift) |
| Project picker and editing panels | [Qt Quick components](apps/desktop/ui/) | [Guided flow](tests/GuidedWindow.cpp) and [keyboard flow](tests/BeginnerWindow.cpp) |
| References, shots and takes | [creative](creative/) | [Production book](tests/BookTests.cpp) and [workspace](tests/CreativeWindow.cpp) |
| Hosted services | [providers](providers/) and [optional broker](broker/) | [Adapters](tests/AdapterTests.cpp) and [job durability](tests/JobsTests.cpp) |
| Documentation and sample art | [Docs index](docs/README.md) and [artwork prompts](docs/artwork/PROMPTS.md) | Local links, readable screenshots and [sample checks](tests/BoardTests.cpp) |

Read [the architecture overview](docs/LOCAL-EDITOR.md) before changing how these parts work together.

## Run checks

Add a test that reproduces the problem. Keep the fix focused, run that test again, then run the relevant checks below. Mention anything you could not run and why.

**Desktop changes on Mac**

```sh
scripts/build-mac.sh
scripts/test-mac.sh
```

The test script runs Qt Quick lint and CTest. See the [instrumented build](docs/BUILD.md#instrumented-build) for storage, timing, validation or platform changes. Format C++ with the repository’s [.clang-format](.clang-format). Keep existing QML conventions.

**Broker changes** require Go 1.23 or newer. Tests use a fake transport.

```sh
cd broker
gofmt -w *.go
go test -race -cover ./...
go vet ./...
```

**Documentation changes** can be checked from the root with Python 3.10 or newer.

```sh
tests/release/check-docs.sh
git diff --check
```

### Protect the editing workflow

- Keep the edit model independent of Qt, SQLite, networking and model providers. Persist a complete change against its expected revision before displaying a successful edit.
- For a format change, test an older project, migration backup, rollback and reopen. A failed save should protect the last good revision.
- For UI work, check a compact window and a full desktop. Try keyboard navigation, visible focus, tool search, cancel, undo and the manual route through the same task. Use [the hands-on checklist](docs/ACCEPTANCE.md).
- For adapters, document the official schema, field choices, input limits and prices in [the provider guide](docs/PROVIDERS.md). Test bad inputs, rejected URLs, pricing changes, uncertain submission, cancellation, restart, duplicate callbacks and late results. Every upload and potential charge needs explicit review. Never retry an uncertain paid submission automatically.
- For a new asset or dependency, explain where it came from and how it may be redistributed. Include the relevant notices and source information. Keep generated movies, installers, caches and credentials out of Git.

## Submit a change

1. Read your diff and stage only the relevant files. Make a focused commit with a short description of the behavior.
2. Push your branch to your fork or to a branch you can write to. Open a pull request against **main**.
3. Explain the problem, the change, how to verify it and any risk to existing projects. Include a small before-and-after example for visual work.
4. Respond to review with the affected tests and revised behavior. Keep unrelated cleanup separate.

Treat contributors with respect. Give specific feedback about the work and help someone else reproduce what you see. By contributing, you agree that your original contribution can be distributed under the [MIT License](LICENSE). Keep [third-party rights](THIRD_PARTY_NOTICES.md) intact.
