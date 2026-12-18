# Lilium 1.0 Beta 2 development status

Windows x64 release configuration, local testing build. Distribution and hardware sign-off remain open. The numbered commits describe implemented work. See [benchmarks](BENCHMARKS.md) for individual measurements and [Acoustics](ACOUSTICS.md) for provenance and validation limits.

## Unsigned beta candidate

[Signature](SIGNATURE.md) shares the Equalizer with Manual EQ. Its offline catalogue separates AutoEq estimates from SBAF measurements. Physical validation on individual headphones and listener preference testing remain open.

Previous restarts a track after three seconds by default. Now Playing scrolls overflowing metadata and respects reduced motion. The Acoustics header responds to settings, with inline explanations available beside the controls.

Graphic EQ presets animate with the shared frame clock. [Space](SPACE.md) is an optional headphone control in Shared mode. Objective tests and matched listening materials are available. One listener reported a subtle soundstage improvement with the second tuning, especially on narrower headphones. The earlier blind scores were discarded due to confusion over X. Controlled preference and long-term comfort remain open.

Hidden-window checks on Windows 10 IoT Enterprise LTSC build 19044 exercised simulated 100%, 125%, 150% and 200% scaling, native search font and bounds, Tab navigation, accessible slider values and toggle states. Hardware and clean-machine checks are listed in BETA-TESTS.md in the source tree.

Populated Alpha 5 and Alpha 6 profiles passed upgrade and reopen. SQLite storage exhaustion passed rollback and retry. Physical filesystem exhaustion during journaling remains untested. The maintainer verified extraction, import, playback and reopening of a preview on Windows 11 without developer tools. A separate clean Windows 10 test, physical mixed-DPI checks and assistive technology testing remain open. Beta 1 is unsigned and distributed manually.

## Scarlett Solo 4th Gen testing

Pure playback passed the Solo's internal digital loopback comparison at 44.1 kHz with 16-bit and 24-bit stereo, including a gapless file transition. This covers the digital return path. Separate cable tests identified the expected left and right signals at both bit depths on the physical line outputs. These are continuity checks only. Pure now starts each new stream with two silent device buffers and allows queued samples to finish before the stream closes. Compatible tracks sharing the stream incur no extra wait between them.

Shared and Pure queue edits passed on the Solo at both 44.1 and 48 kHz with a reported 256-sample driver buffer. Pure accepted 16-bit and 24-bit stereo at the selected device rate. The startup failure recurred on the development laptop during Beta 1 qualification. The maintainer reports normal operation on the desktop PC. A standalone WASAPI client using the reported 44.1 kHz Windows mix also failed with 0x8007054F. The root cause remains unresolved. Muted Shared playback passed on Realtek and FiiO. See [measurements](BENCHMARKS.md) for the distinction between submitted samples and physical output.

Muted Shared playback passed a simulated suspend and wake, failed output selection and retry. The player retains the position until Play is pressed. Physical USB reconnection and sleep recovery passed in Shared and Pure on the tested Windows 10 host. See BETA-TESTS.md for scope and limitations.

Windows reported a different playback endpoint ID between runs. A saved selection tied to the inactive ID can show Disconnected. Select the current Scarlett in Settings → Audio output, or use Default output if Windows already routes music to the Scarlett.

## Bluetooth testing

The WH-1000XM5 Stereo profile passed active and paused reconnection, sleep while playing and paused, default output switching and headset transport controls in Shared mode. Windows 11 Bluetooth recovery coverage remains open.

## Alpha 6

Session saves now replace settings and queue together. If saving fails on close, retry, keep the app open or close with the previous saved session.

Exercise device changes, sleep and resume on Windows 10 and 11. Check animation timing and text at multiple display scales. Record physical output separately from software frame comparisons.

## Alpha 4

Library removal offers an optional queue edit. The decoder replaces unsubmitted audio at a track boundary while the endpoint stays open for compatible formats. Playback text follows album colors with contrast checks during transitions.

## Alpha 3

Dynamic color defaults on for new profiles. Restore and seeking retain the current artwork. Vector replaces the seek bar and offers three sensitivity levels. Small labels use pixel-aligned ClearType rendering. See measurement 35 for frame rate and memory results.

## Audio

* The playback worker requests MMCSS Audio scheduling and uses WASAPI events. Shared mode feeds stereo float and queries the system mix. Pure checks mono or stereo integer streams at their original rate and word length, tries standard and extensible descriptors, handles aligned buffers and rejects conversion. It bypasses volume, resampling, ReplayGain and all optional effects. Do not assume an endpoint is bit-perfect based on software configuration.
* Generated 16-bit and packed 24-bit WAV samples passed byte comparisons. Packet tests cover ring wrap and final zero padding at 16, 24 and 32 bits with player volume set to zero. WAV, FLAC, AIFF and ALAC seek checks compare samples at 500 ms. MP3, raw AAC, Vorbis and Opus checks verify finite output and approximate length. AAC containerless duration can be approximate.
* On the local default endpoint, two consecutive nonzero, one-LSB probe tracks passed byte comparison immediately before WASAPI ReleaseBuffer. Stereo 16-bit and packed 24-bit matched at 44.1 and 48 kHz with every effect selected, maximum graphic EQ and Depth, and player volume at zero. Each pair contained 220,774 or 240,274 frames. There was zero padding only after the second track. The endpoint rejected 32-bit. Offline checks include all six widths/rates, a one-bit corruption test, latency and full-range 24-bit FLAC, ALAC and AIFF comparisons. No digital capture input was available. End-to-end hardware verification remains open.
* Muted shared playback submitted 176,400 frames across WAV, AIFF, FLAC and ALAC in one stream. Three CUE-style markers crossed one second of audio without reopening the stream. These tests do not establish gaplessness for every encoder or hardware path. Different rates, incompatible Pure layouts, shuffle, repeat-one, noncontiguous segments and changes in ReplayGain tag availability can reopen playback. CUE uses millisecond positions and a subset of directives.
* Windows media session registration succeeded. Lilium publishes track title, artist and playback state, and handles play, pause, previous and next events. Shared default output follows Windows changes. Pure stops on a default-device change. Explicit device failures may require manual reselection. Hardware hot-plug, Bluetooth and physical media buttons need manual verification.

## Interface and library

* Native Win32 and GDI+ views include settings, library, Acoustics, equalizer, playlists, compact player and signal path. The play triangle is centered by its centroid. A rendered pixel test checks play and pause at four DPI scales. Offscreen images exclude window chrome and the native search field. Keyboard navigation and MSAA names cover visible actions. Narrator, high contrast, multi-monitor DPI changes and long interactive sessions still need testing.
* File updates are opt-in. TagLib tests edited isolated WAV, AIFF, FLAC, ALAC, MP3, Vorbis and Opus fixtures, read the changes back, compared encoded packets and verified that a backup survived. The tests do not cover every vendor tag, container or storage failure. Backups use disk space and are retained. Raw AAC editing is library-only.
* Online lookup is optional. Release-ID covers use Cover Art Archive. A separate control allows album and artist search via MusicBrainz. Ambiguous candidates are rejected. Local JSON tests passed. Three live MusicBrainz searches returned a busy response, so network retrieval remains unverified. Local and embedded art do not depend on those services.
* Watchers rescan a root on changes and skip unchanged timestamps. Playlist loads and full index refreshes can still occupy the UI thread. Albums with the same title are grouped together. M3U text is interpreted as UTF-8. M3U8 export writes paths without CUE offsets.

## Benchmark procedure

LLVM-MinGW Clang 22.1.8 and Ninja, Release, Xeon E3-1505M v5 at 2.80 GHz with eight logical processors. CPU is process time divided by elapsed time and processor count. The short test renders at 1040 × 700 offscreen, loads four fixtures, restores an SQLite queue and plays six generated WAV seconds at zero player volume. The longer test uses a minute of 44.1 kHz stereo FLAC, then loads 100,004 synthetic SQLite rows from disk. Memory is sampled process working set. Short benchmark timing starts at wWinMain and excludes process creation, DLL loading and desktop composition. These are local observations, not cold-start, sustained-use or cross-machine guarantees.

The local Release run with the file-only codecs measured 38,160 KiB (39.08 MB) at idle with 100,004 synthetic tracks. The idle test starts a fresh process against a copy of the generated database and an empty queue, connects Windows media controls, paints the hidden 1307 × 878 native client area and samples the working set after 2.5 seconds. No working-set trimming is performed. Run idle.ps1 after soak.ps1 to check the decimal 50 MB limit. A visible desktop, larger artwork, a restored queue and different metadata can change the result.

The separate 60-second FLAC run measured 0.094% CPU and a sampled playback peak of 22,116 KiB with four tracks. There were no starvation observations. Loading and sorting the large index after playback took 309 ms and filtering took 72 ms. The process creation timer in idle.ps1 includes DLL loading through hidden painting, with the file cache uncontrolled. A cold boot and visible composition remain unmeasured.

## Distribution checklist

The portable QA script passed on the development machine under PowerShell 5.1 and 7 with a system-only PATH and isolated profile. A wrong hash and a required signature on an unsigned ZIP were rejected. The three library source archives matched the bootstrap hashes. The local FFmpeg configuration has GPL, nonfree and version 3 options disabled. Its four DLLs are shipped separately. TagLib is linked statically and its source is in the companion archive. The portable Windows ZIP is unsigned. Product version metadata identifies Lilium in Windows file properties. The packaging script checks for embedded Windows profile paths before archiving. Neither the metadata nor the GitHub digest authenticates a publisher. FFmpeg is built locally from the pinned upstream source with external library autodetection and networking disabled. The library archive contains that source, TagLib, SQLite and build scripts. The ZIP contains replaceable codec DLLs and license notices. Before a stable release, review the source and notice bundle, resolve codec and bandwidth-extension patent questions, sign the release, test on a clean Windows machine and verify the physical signal path. The GPL-3.0-only source is public on [GitHub](https://github.com/Voccccc/Lilium). Beta 2 is an unsigned test build. No Sony equivalence is claimed.

## Updates

Beta 2 checks GitHub on demand. Alpha builds using this code accept alpha, beta and stable versions. Betas accept beta and stable versions. Stable builds accept only stable versions. Older published builds need one manual download. Tests cover channel filtering, numeric ordering, malformed metadata, bad hashes, installation and rollback. A signed update and interactive restart still need validation.

Clarity, Depth, Balance, Signature and manual EQ crossfade across 20 ms. Restore and ReplayGain can reopen playback. See ACOUSTICS.md for test limits.
