# Lilium
Native Windows 10/11 x64 music player under the MIT license. In development.

Run ./bootstrap.ps1, cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release, then cmake --build build. Use LLVM-MinGW on PATH. Win32 and GDI+ avoid a GUI runtime. The visual reference is the [Xperia Z3 player](https://www.whathifi.com/sony/xperia-z3/review). No assets are reused.

SQLite amalgamation is [public domain](https://sqlite.org/copyright.html). FFmpeg 8.1 is dynamically linked from the [BtbN LGPL build](https://github.com/BtbN/FFmpeg-Builds). Keep it replaceable. Before distributing DLLs, archive matching sources, configuration, dependencies, notices and build scripts and review [FFmpeg obligations](https://ffmpeg.org/legal.html), LLVM runtime notices and codec patents. No binary redistribution clearance is implied.

## Play

Extract the whole archive before launching Lilium.exe. Use Add music or drop files and folders. Watch music folder in Settings indexes subfolders and tracks changes. Double-click a song to start. Double-click an album or artist to open it. Click the count to reverse sorting. Use the header to return. Right-click a row to append it to the queue or change queue order. A new selection outside Queue starts a new queue.

The gear menu includes appearance, output devices, signal path, library edits, online artwork, saved searches and Lilium Acoustics. Shared mode uses Windows mixing. Pure takes exclusive control at source level. **Reduce hardware volume first.** Pure ignores the player's volume. Unsupported formats fail. Check the signal path for details.

M3U and M3U8 files append local paths to Queue. Save the queue to M3U8 for a static playlist. Saved searches update with the library. CUE imports accept quoted FILE and TITLE and INDEX 01. Exports list file paths only. Edits are stored locally. Rebuild the queue after editing metadata to refresh its snapshot.

The player stores the index, preferences and queue under %LOCALAPPDATA%\Lilium. Optional artwork sends a release ID to MusicBrainz and Cover Art Archive. Release IDs come from file tags. No network is required by default. Online covers are limited to 64 cached images with a 6 MB per-file cap. Use Choose current artwork to override the image for one file.

## Keyboard

| Keys | Action |
|---|---|
| O / F / S | Open file, focus search, settings |
| Escape | Leave search or return from a group |
| 1 through 4 | Tracks, albums, artists, queue |
| Up / Down / Enter | Select and open |
| Space / Left / Right | Pause or resume, previous, next |
| Ctrl + Left / Right | Seek five seconds |
| + / - | Shared volume |
| Q / Delete | Append selection or remove queue entry |

## Verification

Run ./regression.ps1 from a PowerShell 7 prompt after configuring Release. It generates audio in build, runs CTest and uses the default shared audio device at zero player volume. The benchmark writes measurements.txt and library.png there. Run ./package.ps1 to stage a private local preview. See STATUS.md and ACOUSTICS.md for evidence and limitations.

## Architecture

* audio.hpp owns FFmpeg input, sample packing, device enumeration and WASAPI output. A producer feeds a bounded single-producer single-consumer PCM ring. Rendering reads atomics and copies samples. Shared output applies volume and clamps peaks. Pure uses integer interleaving and packing only. The WASAPI worker polls padding while playing.
* acoustics/dsp.hpp is a header-only C++20 processor with no Windows or FFmpeg dependency. Restore uses libswresample in the host to double rates up to 48 kHz.
* catalog.hpp performs tag reads and indexed folder scans. art.hpp handles embedded and external images. session.hpp owns SQLite session storage, tag overlays and playlist operations.
* main.cpp hosts the Win32 message loop and GDI+ renderer. benchmark.hpp exercises native rendering, in-memory SQLite and muted playback without touching a personal library.
