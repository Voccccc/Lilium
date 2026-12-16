# Lilium 0.2 development status

Windows x64 release configuration, local testing build. Distribution and hardware sign-off remain open. The numbered commits describe implemented work. See [benchmarks](BENCHMARKS.md) for individual measurements and [Acoustics](ACOUSTICS.md) for provenance and validation limits.

## Audio

* The playback worker requests MMCSS Audio scheduling and uses WASAPI events. Shared mode feeds stereo float and queries the system mix. Pure checks mono or stereo integer streams at their original rate and word length, tries standard and extensible descriptors, handles aligned buffers and rejects conversion. It bypasses volume, resampling, ReplayGain and all optional effects. Do not assume an endpoint is bit-perfect based on software configuration.
* Generated 16-bit and packed 24-bit WAV samples passed byte comparisons. Packet tests cover ring wrap and final zero padding at 16, 24 and 32 bits with player volume set to zero. WAV, FLAC, AIFF and ALAC seek checks compare samples at 500 ms. MP3, raw AAC, Vorbis and Opus checks verify finite output and approximate length. AAC containerless duration can be approximate.
* The default endpoint accepted two 500 ms, stereo 16-bit exclusive silence fixtures. Event buffers were 960 frames at 48 kHz and 896 frames at 44.1 kHz. Neither run reported starvation. This checks negotiation and draining. A physical digital capture with nonzero samples is required to verify the device path.
* Muted shared playback submitted 176,400 frames across WAV, AIFF, FLAC and ALAC in one stream. Three CUE-style markers crossed one second of audio without reopening the stream. These tests do not establish gaplessness for every encoder or hardware path. Different rates, incompatible Pure layouts, shuffle, repeat-one, noncontiguous segments and changes in ReplayGain tag availability can reopen playback. CUE uses millisecond positions and a subset of directives.
* Windows media session registration succeeded. Lilium publishes track title, artist and playback state, and handles play, pause, previous and next events. Shared default output follows Windows changes. Pure stops on a default-device change. Explicit device failures may require manual reselection. Hardware hot-plug, Bluetooth and physical media buttons need manual verification.

## Interface and library

* Native Win32 and GDI+ views include settings, library, Acoustics, equalizer, playlists, compact player and signal path. The play triangle is centered by its centroid. A rendered pixel test checks play and pause at four DPI scales. Offscreen images exclude window chrome and the native search field. Keyboard navigation and MSAA names cover visible actions. Narrator, high contrast, multi-monitor DPI changes and long interactive sessions still need testing.
* File updates are opt-in. TagLib tests edited isolated WAV, AIFF, FLAC, ALAC, MP3, Vorbis and Opus fixtures, read the changes back, compared encoded packets and verified that a backup survived. The tests do not cover every vendor tag, container or storage failure. Backups use disk space and are retained. Raw AAC editing is library-only.
* Online lookup is optional. Release-ID covers use Cover Art Archive. A separate control allows album and artist search via MusicBrainz. Ambiguous candidates are rejected. Local JSON tests passed. Both live MusicBrainz searches returned a busy response, so network retrieval remains unverified. Local and embedded art do not depend on those services.
* Watchers rescan a root on changes and skip unchanged timestamps. Playlist loads and full index refreshes can still occupy the UI thread. Albums with the same title are grouped together. M3U text is interpreted as UTF-8. M3U8 export writes paths without CUE offsets.

## Benchmark procedure

LLVM-MinGW Clang 22.1.8 and Ninja, Release, Xeon E3-1505M v5 at 2.80 GHz with eight logical processors. CPU is process time divided by elapsed time and processor count. The short test renders at 1040 × 700 offscreen, loads four fixtures, restores an SQLite queue and plays six generated WAV seconds at zero player volume. The longer test uses a minute of 44.1 kHz stereo FLAC, then loads 100,004 synthetic SQLite rows from disk. Memory is sampled process working set. Timing starts at wWinMain and excludes process creation, DLL loading and desktop composition. These are local observations, not cold-start, sustained-use or cross-machine guarantees.

## Distribution checklist

The local ZIP is unsigned. Keep the replaceable FFmpeg DLLs, LLVM, TagLib and utfcpp notices with it. Before public distribution, complete the matching FFmpeg source and third-party notice bundle, review codec and bandwidth-extension patents, test installation on a clean Windows system and verify the physical signal path. The general-purpose codec build dominates package size. There is no public upload, signed installer or claim of Sony equivalence.

The latest 60-second test measured 0.20% CPU, 19,216 KiB before playback and a sampled peak of 29,124 KiB during playback. It reported no starvation. After loading the synthetic library the same process used 60,388 KiB. Load and sort took 235.85 ms and search took 55.49 ms. The 50 MB idle target is still open for large collections. The original short-run timer had 15.6 ms granularity. Library timing uses a steady high-resolution clock starting at milestone 15.

Clarity, Depth, Balance and the single parametric band crossfade across 20 ms. Restore and ReplayGain can reopen playback. Effect equivalence to Sony products has not been established.
