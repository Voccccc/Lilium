# Lilium

A lightweight, native music player for Windows 10 and 11 (x64). Browse your local collection, play albums and tune the sound without an account or an internet connection.

[**Download Lilium 1.0 Beta 2 for Windows x64**](https://github.com/Voccccc/Lilium/releases/download/v1.0.0-beta.2/Lilium-win64.zip) · [Release notes](https://github.com/Voccccc/Lilium/releases/tag/v1.0.0-beta.2) · [Checksums](https://github.com/Voccccc/Lilium/releases/download/v1.0.0-beta.2/SHA256SUMS.txt) · [Build from source](BUILD.md)

Beta 2 is an **unsigned prerelease**. If you use an alpha or either Beta 1 build, download Beta 2 manually once. Close Lilium, back up `%LOCALAPPDATA%\Lilium` and extract the ZIP into a new folder. Your library, queue and settings carry over.

## Start listening

1. Extract the entire Windows ZIP and open **Lilium.exe**.
2. Choose **Add music → Import folder** or press **Shift+O** to scan a folder and its subfolders once. To follow future changes, choose **Watch a folder**.
3. Double-click a track. Open **Acoustics → Equalizer** to find your headphones in Signature or adjust the ten bands in Manual EQ.

Lilium plays FLAC, WAV, ALAC, AIFF, MP3, AAC, Vorbis and Opus. It reads embedded covers and nearby artwork. Online artwork lookup is optional.

**Future updates** are available through **Settings → Software updates → Check for updates**. Beta 2 looks for newer betas and stable releases on request. Stable builds only offer stable releases. You choose when to download and restart.

## Choose your sound

**Shared** is the default. Use it for everyday listening, volume control and effects. In Acoustics → Equalizer, choose [Signature](SIGNATURE.md) to match a headphone profile or Manual EQ to shape the sound yourself. Try Space for stereo separation and Depth for adjustable bass.

**Pure** uses exclusive WASAPI playback for compatible integer PCM. It rejects formats that require conversion. **Lower your hardware volume first.** Pure bypasses the player’s volume, ReplayGain and effects. Check **Settings → Signal path** to see what reaches Windows.

## Learn more

- [Player guide](GUIDE.md) covers playlists, keyboard shortcuts, artwork and updates.
- [Development status](STATUS.md) explains test results and known limitations.
- [Acoustics](ACOUSTICS.md) documents the independent DSP design and measurements.

## Code signing policy

Current test builds are unsigned. Download the portable ZIP and checksums from the project's GitHub release page. Compare the ZIP's SHA-256 before extracting it. The in-app updater checks the archive against GitHub's release metadata. Both rely on the security of the release account.

## Privacy

Local playback needs no account. The player stores library data, artwork cache, queue and preferences in your Windows profile. Optional artwork lookup sends a release ID to the Cover Art Archive. If you also enable missing release searches, Lilium sends album and artist names to MusicBrainz. Update checks and downloads contact GitHub when requested. These services and their delivery partners receive normal connection information such as your IP address. See the [MusicBrainz privacy policy](https://metabrainz.org/privacy), [Internet Archive privacy policy](https://archive.org/about/terms.php) and [GitHub privacy statement](https://docs.github.com/en/site-policy/privacy-policies/github-general-privacy-statement).

## Credits

Signature includes [AutoEq estimates and SBAF measurements](SIGNATURE.md). Lilium uses FFmpeg and TagLib under the LGPL 2.1 terms. See the library notices in the portable ZIP and the companion library source archive for each release.

Copyright © 2026 Lilium contributors. Licensed under [GPL-3.0-only](LICENSE). [Third-party libraries](BUILD.md) retain their own terms.
