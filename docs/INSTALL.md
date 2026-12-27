# Install Aureon.video on a Mac

[Documentation index](README.md) · [Download the DMG](https://github.com/MatthewLopez1990/Aureon.video/releases/download/v0.1.1/Aureon.video-0.1.1-macOS-universal.dmg) · [Release page](https://github.com/MatthewLopez1990/Aureon.video/releases/tag/v0.1.1)

## Before you download

**This is a beta.** Expect bugs and changes between versions. Keep separate copies of your footage and projects before you open them in Aureon.

The universal Mac download targets macOS 13 and later on Apple silicon and Intel. The app is about 240 MB once copied. Keep extra space available for your originals, previews and exported movies. The installer is for Mac computers only.

The app and disk image are signed with Developer ID and carry Apple notarization tickets. Keep your Mac’s security settings enabled. On first launch, macOS may ask you to confirm that you want to open an app from the internet. Check that the app and source are the ones you expect before choosing **Open**. [Apple’s guide to downloaded apps](https://support.apple.com/en-us/102445) explains how this differs from a security warning.

The built-in samples, editing tools and export work without a model, subscription or internet connection. The optional Apple features have [additional requirements](PROVIDERS.md#start-locally).

## Copy the app

1. On the [v0.1.1 release](https://github.com/MatthewLopez1990/Aureon.video/releases/tag/v0.1.1), open **Assets** and choose **Aureon.video-0.1.1-macOS-universal.dmg**. You do not need a GitHub account.
2. Open the DMG from Downloads. If the window does not appear, choose **Aureon.video** in the Finder sidebar under **Locations**.
3. Drag **Aureon.video** on the left to **Applications** on the right. If you already have Aureon, quit it and choose **Replace** when Finder asks. With a keyboard, select the app, press **⌘C**, open Applications with **⇧⌘A** and press **⌘V**.
4. Wait for copying to finish. Eject the disk using its eject symbol in Finder, then open **Applications → Aureon.video**.

**Keep the app.** Once the copy finishes, you can delete the file ending in `.dmg` from Downloads. If an alert names **Aureon.video** and offers **Move to Trash**, it may remove the app itself. Read the alert before choosing.

![The installer shows the app moving into Applications, then a check mark](assets/install.gif)

If macOS permits the app to launch directly from the disk, it opens the animated walkthrough. **Pause animation** freezes it. **Show disk in Finder** takes you back to the real icons, where you can copy the app.

## What to open first

On the Projects screen choose **Try a sample** for a guided trim. To explore a finished timeline, choose **Explore a 12-second film**. Follow the [first film guide](GETTING-STARTED.md) to make your first MP4.

To connect a video service or writer, choose **Set up video & AI**. The editor can use the Codex client in a recent ChatGPT Mac app or a separate Codex CLI, and can use a separately installed Claude Code client. The [connections guide](PROVIDERS.md#connect-a-hosted-service) also explains how to work with a browser alone.

## Verify a download

This optional check compares the bytes you downloaded with the checksums in the same release. It cannot identify the developer or replace Apple notarization.

1. Put [SHA256SUMS.txt](https://github.com/MatthewLopez1990/Aureon.video/releases/download/v0.1.1/SHA256SUMS.txt) and the DMG in Downloads. Keep their original filenames.
2. Open Terminal and run the following commands.

```sh
cd ~/Downloads
grep '  Aureon.video-0.1.1-macOS-universal.dmg$' SHA256SUMS.txt | shasum -a 256 -c -
```

Look for **OK** next to the filename. If it fails or no filename appears, stop and download the matching files from the release again. Report repeated failures [privately](../SECURITY.md).

## Dictation access

On a supported Mac, selecting the microphone asks for audio input and speech recognition. You can decline and continue typing. See [Dictate text on Mac](GETTING-STARTED.md#dictate-text-on-mac) for language support and system settings.

## Updates and removal

Aureon updates itself on Mac. Shortly after opening and every six hours, it asks GitHub for the latest release. A newer version is downloaded in the background and compared with its published checksum. The app inside must carry this developer's signature and Apple's approval. It then waits until you quit, and the two versions trade places in one step. If any check fails, the installed app stays as it is.

- A dot on the help button and a short notice tell you a version is ready. Keep working, or choose **Aureon.video → Check for Updates → Restart now**. Your project opens again.
- To stop this, clear **Get new versions automatically** in the same window. You can still check yourself.
- Checking and downloading need an internet connection and nothing else. There is no account to sign in to, and no information about you or your projects is sent.
- The app updates itself only when it runs from a folder you can change, such as Applications on an administrator account. It never replaces a copy that is open in another window.

The previous version stays in `~/Library/Application Support/Aureon.video/Aureon.video/Update` until the next launch. Updating does not touch project folders. Keep a backup of important projects, as you would before any update.

**Remove** the app by quitting it and moving **Aureon.video** from Applications to the Trash. Eject any mounted installer. Your project folders and exports live separately. If you also want to remove stored credentials or unused previews, use **Help → Connections** and **Help → Preview storage** before removing the app.

## The app stopped opening after I removed the installer

1. In Finder, press **⇧⌘A** to open Applications and look for **Aureon.video**. Open it from there once, even if you usually use the Dock.
2. If it opens, replace any broken Dock shortcut. Drag the copy from Applications to the Dock. You can leave the installer ejected.
3. If it is missing, or **Get Info** says the item is an alias, [install a fresh copy](#copy-the-app). Replacing the app leaves your separate project folders intact.
4. If you chose **Move to Trash** in an alert, macOS may have removed the application itself. [Install a fresh copy](#copy-the-app). If you see a developer verification warning, choose **Done** when offered and check [Apple’s guidance](https://support.apple.com/en-us/102445).
5. If the warning mentions damage or malware, stop and leave the app closed. Check [download integrity](#verify-a-download) and [report the issue privately](../SECURITY.md). Keep Gatekeeper enabled.

If the app opens and quits without a warning, include your macOS version, processor and what you saw in a [bug report](../CONTRIBUTING.md#report-a-problem). Keep private projects and account details out of the report.

## Troubleshooting

| What you see | What to do |
| --- | --- |
| The download is a ZIP full of code | Return to **Assets** and select the file ending in `.dmg`. |
| A Mac security warning | Confirm the version and [verify the download](#verify-a-download). Follow [Apple’s guidance](https://support.apple.com/en-us/102445) and leave security protections enabled. |
| The guide appears on every launch | Eject the disk and open the copy inside Applications. Remove any Dock shortcut pointing to the disk image. |
| Finder displays a list | The files work in any Finder view. Press **⌘1** for icon view or copy the app using the keyboard steps above. |
| The copy cannot finish | Check available space and folder permissions. On a managed Mac, ask your administrator about approved installation locations. |
| An older Mac lacks Apple’s AI features | Use **Quick plan**, import a take, or try the sample art and sound cues. |

[Back to the index](README.md)
