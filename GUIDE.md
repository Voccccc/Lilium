# Lilium guide

## Play

Long titles and artist or album credits in Now Playing glide back and forth, resting at each end. Lines that fit stay centered. Turning off Windows animation effects keeps the text stationary.

**Previous** restarts the current song after three seconds of playback. Press again within the first three seconds to go to the previous track. This also works with the left arrow and headset controls. Turn off **Settings → Restart with Previous** to skip back immediately.

Extract the whole archive before launching Lilium.exe. Choose **Add music → Import folder** or press **Shift+O** in the library to scan a folder and its subfolders once. Repeating an import skips duplicates and keeps previously removed tracks hidden. Use **Add music → Watch a folder** or drop a folder into Lilium to follow changes automatically. A one-time import does not cancel an existing watch. Choose **Add a file** for an individual song, playlist or cue sheet.

Double-click a song to start. Double-click an album or artist to open it. Click the count to reverse sorting. Use the header to return. Right-click a row to append it to the queue or change queue order. A new selection outside Queue starts a new queue.

In **Tracks**, **Albums** or **Artists**, choose **Select**, mark the rows and click **Remove**. For one item, right-click it and choose **Remove from library**. The confirmation leaves **Also remove from queue** unchecked by default. Check it to remove every matching queue entry, including duplicates. If a matching track is playing, it finishes before playback advances to the next remaining track. A paused track waits for you to resume. Compatible consecutive tracks share the same audio stream during edits. Allow time for the next file to load before the transition. Audio already sent to Windows cannot be recalled. Music files stay on disk. Watched folders remember removed paths. Use **Undo** to bring back the last batch, add an individual file again, or open **Settings → Music library → Restore removed music** to restore all indexed tracks.

In **Queue**, click the × beside a song to remove that occurrence. Choose **Select** for individual tracks, or **By album** or **By artist** for groups. Switch between them to fine-tune your selection. A dash means only some tracks in a group are selected. Album groups use the album title, just like the library. Search first to limit selections to matching tracks. Changing the search clears your selection.

Check the track count and choose **Remove**. Your files and library stay untouched. Removing the playing track directly from Queue stops playback. Automatic playback skips missing files. **Undo** restores the last removal in its original order until another queue edit, a library refresh or closing Lilium. Press Play to resume a restored track.

The gear menu includes appearance, output devices, signal path, library edits, online artwork, saved searches and Lilium Acoustics. Shared mode uses Windows mixing. Pure takes exclusive control at source level. **Reduce hardware volume first.** Pure ignores the player's volume. Unsupported formats fail. Check the signal path for details.

M3U and M3U8 files append local paths to Queue. Save the queue to M3U8 for a static playlist. Saved searches update with the library. CUE imports accept quoted FILE and TITLE and INDEX 01. Exports list file paths only. Right-click a track for editing. Library edits stay local unless you select file write-back. File mode saves an adjacent backup per song, checks the new tags and compares the audio packets before replacement. Leave a field blank to preserve it. Check free disk space before batch writes. Raw AAC has no write-back support.

The player stores the index, preferences and queue under %LOCALAPPDATA%\Lilium. Online artwork sends a release ID to Cover Art Archive. The separate Find missing releases option sends album and artist names to MusicBrainz when no release ID is present. Only a single matching official release is accepted. The year is checked locally when available. No network is required by default. Online covers are limited to 64 cached images with a 6 MB per-file cap. Use Choose current artwork to override the image for one file.

## Sound

Open **Acoustics → Equalizer → Signature** and select your headphones. Browse by brand or type a model to search across all brands. Choose a listening target or search for another model to approximate its tonal balance. Start with the default 80% intensity and compare **A Original** and **B Corrected**. Both keep the same headroom. Manual EQ and Signature retain their own settings. Only the selected EQ runs once you choose headphones. [How Signature works and where its data comes from](SIGNATURE.md).

In **Manual EQ**, try **Warm**, **Vocals** or **Bright** in Equalizer. **Flat** resets the ten faders. Drag a fader or focus it with Tab and use the arrow keys for 1 dB steps. Listen while dragging and double-click a band to reset it. The switch bypasses the graphic EQ and keeps your settings. Advanced opens a separate parametric band with frequency, gain and width controls.

When Windows sends a sleep notification or your selected output becomes unavailable, Lilium keeps your place. After waking or reconnecting, press Play. If the device still shows **Disconnected**, select it again under **Settings → Audio output**. A different USB port can give the same device a new Windows ID.

Select the circled **i** beside a feature to read how it works, when to try it and what to listen for. You can also use Tab and Enter. Press Escape or select the icon again to close the explanation. Reading it leaves the sound unchanged.

The fine lines in the Acoustics header reflect your settings. Restore adds small ripples, Clarity tightens the contours, Depth fills them out, Space spreads them wider and Balance smooths them. The design shows your choices without measuring audio. Pure returns it to the neutral shape.

For headphones, try **Acoustics → Space** in Shared mode. It gently adjusts stereo detail according to the recording. A mono voice or a very wide recording may sound unchanged. Space starts off. Your preference is saved and Pure bypasses it. [How Space works](SPACE.md)

Turn on **Depth** to reveal the bass slider. Start at 5 and adjust from 0 to 10. The two channels share overload protection. Clarity adds vocal presence, Restore synthesizes high frequencies, Balance gently levels playback and ReplayGain reads track gain tags. These effects default to off. Pure bypasses all of them. Switching Restore or ReplayGain can briefly interrupt playback.

## Updates

Choose Settings → Software updates → Check for updates. The check contacts GitHub only when requested. Beta 2 and later betas look for newer betas and stable releases. Stable builds only offer stable releases. Users of older builds need to download Beta 2 manually once. If an update is available, select Download update. Choose Restart and update when ready to stop playback. Allow write access to the extracted player folder. Previous files are kept under `.lilium-{GUID}/previous` inside that folder. Preferences and library data stay in the Windows user profile.

## Keyboard

| Keys | Action |
|---|---|
| Shift+O | Import a folder once |
| O / F / S / A | Open file, focus search, settings, Acoustics |
| Tab / Shift + Tab | Move keyboard focus |
| Enter / Space | Use the focused control |
| Escape | Leave search or return from a group |
| 1 through 5 | Tracks, albums, artists, queue, playlists |
| Up / Down / Enter | Select and open |
| Space / Left / Right | Pause or resume, previous, next |
| Ctrl + Left / Right | Seek five seconds |
| + / - | Shared volume |
| Q / Delete | Append to queue or remove from the current view |
| Ctrl+click / Shift+click | Toggle a track or select a range |
| Ctrl+A / Ctrl+Z | Select all search results or undo the last removal in this view |
| Space / Esc in selection mode | Toggle a row or leave selection mode |

## Appearance

New profiles start with **Dynamic color** on. The background, playback text and accents fade between album colors. Text brightness adjusts throughout the transition for legibility. Tracks without artwork return to violet. Turn Dynamic color off in Settings to keep that palette. Color transitions and controls follow the Windows animation preference.

Enable **Vector** in Settings to replace the seek bar with a live waveform. Click or drag anywhere along the wave to seek. Select **Vector reactivity** to cycle through Gentle, Balanced and Vivid. Balanced is the default. Changing playback volume leaves the motion unchanged.

About Lilium displays the installed version. Include it when reporting an issue.
