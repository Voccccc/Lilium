# SPDX-License-Identifier: GPL-3.0-only
param([ValidatePattern('^\{0\.0\.0\.[0-9a-f]+\}\.\{[0-9a-f-]+\}$')][string]$PlaybackID)
$ErrorActionPreference='Stop'
cmake --build build
if($LASTEXITCODE){throw 'Build failed'}
ctest --test-dir build --output-on-failure
if($LASTEXITCODE){throw 'Unit test failed'}
Push-Location build
try {
 $formats=@{flac='flac';aiff='pcm_s16be';m4a='alac';mp3='libmp3lame';aac='aac';ogg='libvorbis';opus='libopus'}
 foreach($ext in $formats.Keys){
   ../deps/bin/ffmpeg.exe -nostdin -loglevel error -y -i test.wav -c:a $formats[$ext] "test.$ext"
   if($LASTEXITCODE){throw "Fixture failed for $ext"}
   ./samples.exe "test.$ext"
   if($LASTEXITCODE){throw "Decode comparison failed for $ext with code $LASTEXITCODE"}
   Write-Output "Passed $ext"
 }
 # Full-range 24-bit data stays offline. Only the low-level probes go to Pure.
 foreach($format in @('flac','alac','pcm_s24be')){
   $file=@{flac='packed.flac';alac='packed.m4a';pcm_s24be='packed.aiff'}[$format]
   ../deps/bin/ffmpeg.exe -nostdin -loglevel error -y -i packed.wav -c:a $format $file
   if($LASTEXITCODE){throw "24-bit encode failed for $format"}
   ./verify_pcm.exe packed.wav $file
   if($LASTEXITCODE){throw "24-bit decode mismatch for $format"}
 }
 foreach($fmt in "wav","mp3","flac","aiff","m4a","ogg","opus"){./tag_test.exe "test.$fmt";if($LASTEXITCODE){throw "Metadata test failed for $fmt"};Write-Output "Tag check $fmt passed"}
 foreach($attempt in 1,2){
  $smoke=Start-Process ./Lilium.exe -ArgumentList '--smoke' -WindowStyle Hidden -WorkingDirectory (Get-Location) -PassThru -Wait
  if($smoke.ExitCode){throw "Startup test failed with $($smoke.ExitCode)"}
  Write-Output "Window launch $attempt passed"
 }
 if($PlaybackID){ ./device_test.exe --device $PlaybackID }
 else { ./device_test.exe }
 if($LASTEXITCODE){throw 'Muted WASAPI test failed'}
 $bench=if($PlaybackID){"--bench-device $PlaybackID"}else{'--bench'}
 $p=Start-Process ./Lilium.exe -ArgumentList $bench -WindowStyle Hidden -WorkingDirectory (Get-Location) -PassThru -Wait
 Get-Content measurements.txt
 if($p.ExitCode){throw "Integration test returned $($p.ExitCode)"}
} finally { Pop-Location }


