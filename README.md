# Lilium
Native Windows 10/11 x64 music player licensed under the **GNU General Public License version 3 only** ([GPL-3.0-only](LICENSE)). Copyright © 2026 Lilium contributors. Distributed without warranty. In development.

Run ./bootstrap.ps1, cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release, then cmake --build build. Use PowerShell 7, Git for Windows, CMake, Ninja, GNU mingw32-make and LLVM-MinGW on PATH. The bootstrap script builds the four audio DLLs locally with Git Bash. Run it in the repository root. Win32 and GDI+ avoid a GUI runtime. The visual reference is the [Xperia Z3 player](https://www.whathifi.com/sony/xperia-z3/review). No assets are reused.

[TagLib 2.3.2](https://taglib.org/releases/taglib-2.3.2.tar.gz) is built unmodified under the LGPL 2.1 option. Its bundled utfcpp uses the Boost Software License. The bootstrap script pins source and binary hashes. The GPL-3.0-only grant applies to original Lilium files. Third-party components retain their own terms.

SQLite amalgamation is [public domain](https://sqlite.org/copyright.html). Lilium links dynamically to a file-only FFmpeg build. See codecs.ps1 for the pinned source, checksum and build flags. The larger prebuilt FFmpeg tool in deps/bin generates development fixtures only. The companion library source ZIP includes the FFmpeg, TagLib and SQLite archives. Keep the codec DLLs replaceable and include notices, source and build instructions with any distribution. Public release review remains open.

For an offline player build, extract the companion Lilium-library-sources.zip at the root of the Lilium source tree, run `./bootstrap.ps1 -Offline` and use the same CMake commands. The regression and soak scripts additionally need the fixture encoder from the online bootstrap.

## Play

Extract the whole archive before launching Lilium.exe. Use Add music or drop files and folders. Watch a folder under Settings → Music library indexes subfolders and tracks changes. Double-click a song to start. Double-click an album or artist to open it. Click the count to reverse sorting. Use the header to return. Right-click a row to append it to the queue or change queue order. A new selection outside Queue starts a new queue.

The gear menu includes appearance, output devices, signal path, library edits, online artwork, saved searches and Lilium Acoustics. Shared mode uses Windows mixing. Pure takes exclusive control at source level. **Reduce hardware volume first.** Pure ignores the player's volume. Unsupported formats fail. Check the signal path for details.

M3U and M3U8 files append local paths to Queue. Save the queue to M3U8 for a static playlist. Saved searches update with the library. CUE imports accept quoted FILE and TITLE and INDEX 01. Exports list file paths only. Right-click a track for editing. Library edits stay local unless you select file write-back. File mode saves an adjacent backup per song, checks the new tags and compares the audio packets before replacement. Leave a field blank to preserve it. Check free disk space before batch writes. Raw AAC has no write-back support.

The player stores the index, preferences and queue under %LOCALAPPDATA%\Lilium. Online artwork sends a release ID to Cover Art Archive. The separate Find missing releases option sends album and artist names to MusicBrainz when no release ID is present. Only a single matching official release is accepted. The year is checked locally when available. No network is required by default. Online covers are limited to 64 cached images with a 6 MB per-file cap. Use Choose current artwork to override the image for one file.

## Sound

Open **Acoustics** beside Volume. Try **Warm**, **Vocals** or **Bright** in Equalizer. **Flat** resets the ten faders. Drag a fader or focus it with Tab and use the arrow keys for 1 dB steps. Listen while dragging and double-click a band to reset it. The switch bypasses the graphic EQ and keeps your settings. Advanced opens a separate parametric band with frequency, gain and width controls.

Turn on **Depth** to reveal the bass slider. Start at 5 and adjust from 0 to 10. The two channels share overload protection. Clarity adds vocal presence, Restore synthesizes high frequencies, Balance gently levels playback and ReplayGain reads track gain tags. These effects default to off. Pure bypasses all of them. Switching Restore or ReplayGain can briefly interrupt playback.

## Updates

Choose Settings → Software updates → Check for updates. The check contacts GitHub only when requested. If a newer stable version is available, select Download update. Choose Restart and update when ready to stop playback. Allow write access to the extracted player folder. Previous files are kept under `.lilium-{GUID}/previous` inside that folder. Preferences and library data stay in the Windows user profile.

Maintainers should set `updates::current` to a strictly increasing `vMAJOR.MINOR.PATCH` before building a stable release. The [GitHub release](https://github.com/Voccccc/Lilium/releases) must use the identical tag. Attach the tested portable ZIP as `Lilium-win64.zip` with the existing Lilium directory layout and publish the corresponding source archives. The updater trusts this repository, checks GitHub's SHA-256 digest and size (32 MiB maximum), and uses Windows tar.exe. A digest from the same host does not establish publisher identity. Releases that change the runtime file list need a compatible migration.

## Keyboard

| Keys | Action |
|---|---|
| O / F / S / A | Open file, focus search, settings, Acoustics |
| Tab / Shift + Tab | Move keyboard focus |
| Enter / Space | Use the focused control |
| Escape | Leave search or return from a group |
| 1 through 5 | Tracks, albums, artists, queue, playlists |
| Up / Down / Enter | Select and open |
| Space / Left / Right | Pause or resume, previous, next |
| Ctrl + Left / Right | Seek five seconds |
| + / - | Shared volume |
| Q / Delete | Append selection or remove queue entry |

## Verification

Run ./regression.ps1 from a PowerShell 7 prompt after configuring Release. It generates audio in build, runs CTest and uses the default shared audio device at zero player volume. The benchmark writes measurements.txt and library.png there. Run ./soak.ps1 after the suite to generate a minute of test audio and a synthetic disk-backed library in build. For an optional exclusive device check, run ./device_test.exe --exclusive-silence inside build. This may briefly take control of the endpoint. Run ./package.ps1 to stage a private local preview. See STATUS.md and ACOUSTICS.md for evidence and limitations.

Run `./idle.ps1` after the soak test to open the generated index with an isolated profile, paint a hidden native window and check the 50 MB working-set budget.

**Checking Pure**. Run `./verify_pcm.exe` in a writable test folder containing the runtime DLLs. It writes six probe WAV files, replacing files with those names. Add `--exclusive-check` to temporarily take exclusive control of the default output and send low-level nonzero test signals. It compares supported formats at the WASAPI submission boundary and reports unavailable formats separately. For a physical digital loopback, record the probe at the original sample rate and bit depth on a separate digital input, with all processing disabled. Run `./verify_pcm.exe probe-44100-16.wav capture.wav` with the corresponding file names. The complete reference must match at a frame boundary. Keep the capture short because comparison loads both files in memory.

## Architecture

* audio.hpp owns FFmpeg input, sample packing, device enumeration and WASAPI output. A producer feeds a bounded single-producer single-consumer PCM ring. Rendering reads atomics and copies samples. Shared output applies volume and clamps peaks. Pure uses integer interleaving and packing only. endpoint.hpp negotiates formats, handles aligned buffers and fills WASAPI packets. The worker waits for WASAPI events, and requests MMCSS audio scheduling.
* acoustics/dsp.hpp is a header-only C++20 processor with no Windows or FFmpeg dependency. Restore uses libswresample in the host to double rates up to 48 kHz.
* catalog.hpp performs tag reads and indexed folder scans. art.hpp handles embedded and external images. session.hpp owns SQLite session storage, tag overlays and playlist operations.
* main.cpp hosts the Win32 message loop and GDI+ renderer. panels.hpp defines navigation and sound controls. access.hpp exposes MSAA child controls. windows_session.cpp connects to Windows transport controls and device changes. benchmark.hpp exercises native rendering, in-memory SQLite and muted playback without touching a personal library.
