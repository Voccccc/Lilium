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
 foreach($fmt in "wav","mp3","flac","aiff","m4a","ogg","opus"){./tag_test.exe "test.$fmt";if($LASTEXITCODE){throw "Metadata test failed for $fmt"};Write-Output "Tag check $fmt passed"}
 foreach($attempt in 1,2){
  $smoke=Start-Process ./Lilium.exe -ArgumentList '--smoke' -WindowStyle Hidden -WorkingDirectory (Get-Location) -PassThru -Wait
  if($smoke.ExitCode){throw "Startup test failed with $($smoke.ExitCode)"}
  Write-Output "Window launch $attempt passed"
 }
 ./device_test.exe
 if($LASTEXITCODE){throw 'Muted WASAPI test failed'}
 $p=Start-Process ./Lilium.exe -ArgumentList '--bench' -WindowStyle Hidden -WorkingDirectory (Get-Location) -PassThru -Wait
 Get-Content measurements.txt
 if($p.ExitCode){throw "Integration test returned $($p.ExitCode)"}
} finally { Pop-Location }


