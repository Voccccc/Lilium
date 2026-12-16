# Lilium

A lightweight, native music player for Windows 10 and 11 (x64). Browse your local collection, play albums and tune the sound without an account or an internet connection.

[**Download Alpha 2 for Windows x64**](https://github.com/Voccccc/Lilium/releases/download/v0.2.0-alpha.2/Lilium-win64.zip) · [Testing notes](ALPHA.md) · [Releases](https://github.com/Voccccc/Lilium/releases) · [Build from source](BUILD.md)

## Start listening

1. Extract the entire Windows ZIP and open **Lilium.exe**.
2. Drop in files or a folder. Choose **Settings → Music library → Watch a folder** to follow changes automatically.
3. Double-click a track. Open **Acoustics** beside Volume to try a preset or adjust the ten-band equalizer.

Lilium plays FLAC, WAV, ALAC, AIFF, MP3, AAC, Vorbis and Opus. It reads embedded covers and nearby artwork. Online artwork lookup is optional.

## Choose your sound

**Shared** is the default. Use it for everyday listening, volume control and effects. Turn on Depth to adjust bass, or choose Advanced in Equalizer for a parametric band.

**Pure** uses exclusive WASAPI playback for compatible integer PCM. It rejects formats that require conversion. **Lower your hardware volume first.** Pure bypasses the player’s volume, ReplayGain and effects. Check **Settings → Signal path** to see what reaches Windows.

## Learn more

- [Player guide](GUIDE.md) covers playlists, keyboard shortcuts, artwork and updates.
- [Development status](STATUS.md) explains test results and known limitations.
- [Acoustics](ACOUSTICS.md) documents the independent DSP design and measurements.

Copyright © 2026 Lilium contributors. Licensed under [GPL-3.0-only](LICENSE). [Third-party libraries](BUILD.md) retain their own terms.
