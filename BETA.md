# Lilium 1.0 Beta 2

[**Download for Windows 10 and 11 x64**](https://github.com/Voccccc/Lilium/releases/download/v1.0.0-beta.2/Lilium-win64.zip) · [SHA-256 checksums](https://github.com/Voccccc/Lilium/releases/download/v1.0.0-beta.2/SHA256SUMS.txt)

**Coming from an alpha or Beta 1?** Download this unsigned prerelease manually once. Earlier versions only check for stable releases. This applies to both Beta 1 downloads, including the refresh with folder importing.

## What changed

- **Updates for beta listeners.** Open **Settings → Software updates → Check for updates**. Beta 2 checks GitHub for newer betas and stable releases. Stable builds only offer stable versions. You choose when to download, then select **Restart and update** when you’re ready to stop playback.
- **Folder importing** is included from the Beta 1 refresh. Choose **Add music → Import folder** or press **Shift+O** to scan a folder and its subfolders once. Repeated imports skip duplicates and respect library removals. Choose **Watch a folder** to follow future changes.
- Each new build gets its own version and checksums. The release assets include the [player source](https://github.com/Voccccc/Lilium/releases/download/v1.0.0-beta.2/Lilium-source.zip) and [library sources](https://github.com/Voccccc/Lilium/releases/download/v1.0.0-beta.2/Lilium-library-sources.zip).

## Start listening

1. Compare the ZIP's SHA-256 with the published checksum. This checks the download for changes. It does not verify a publisher.
2. Close other copies of Lilium. If you’ve used Lilium before, back up `%LOCALAPPDATA%\Lilium` first. Your saved library, queue and settings carry over.
3. Extract **Lilium-win64.zip** into a new folder and open **Lilium.exe**. Windows may warn about an unknown publisher. Only run a copy you trust.
4. Drop in an album and start with Shared playback. **Lower your hardware volume before enabling Pure.** Pure bypasses player volume and all Acoustics processing.

## What to try

- **Signature** lives under Acoustics → Equalizer. Browse 106 brands or search for your exact model. Choose a target or another compatible headphone, then compare A and B. Manual EQ keeps its settings separately. Read [the measurement notes](https://github.com/Voccccc/Lilium/blob/v1.0.0-beta.2/SIGNATURE.md) for limitations.
- **Space** gently changes stereo separation for headphones. Try familiar music. Use the circled i beside a control to learn what it changes.
- **Previous** restarts a song after three seconds. Press again near the start to go back a track. Change this in Settings.
- Long titles and credits scroll in Now Playing. Try the compact player, high display scaling and Windows reduced motion.
- Change outputs, disconnect and reconnect headphones, resume after sleep and reopen a saved queue. A specific unavailable output waits for you. Default output follows Windows.

## Before reporting a problem

Headphone matching approximates tonal balance and cannot recreate a different fit or spatial presentation. Gapless playback needs compatible streams and enough time to prepare the next track. Back up music before enabling tag write-back.

[Report an issue](https://github.com/Voccccc/Lilium/issues) with the version from About, Windows build, file format, device, Shared or Pure mode, and steps to reproduce. Remove personal paths, serial numbers and account details from reports.
