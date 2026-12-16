$ErrorActionPreference='Stop'
$dest='out/Lilium'
New-Item -ItemType Directory -Force $dest | Out-Null
foreach($name in 'Lilium.exe','avcodec-62.dll','avformat-62.dll','avutil-60.dll','swresample-6.dll'){
 Copy-Item -LiteralPath "build/$name" -Destination $dest
}
Copy-Item LICENSE,README.md,STATUS.md,ACOUSTICS.md,bootstrap.ps1 -Destination $dest
Copy-Item deps/LICENSE.txt "$dest/FFmpeg-LGPL-3.txt"
Copy-Item deps/GPL.txt "$dest/GPL-3.txt"
Copy-Item "$(Split-Path (Get-Command clang++).Source)/../LICENSE.TXT" "$dest/LLVM.txt"
deps/bin/ffmpeg.exe -version | Set-Content "$dest/FFmpeg-build.txt"
$test=Start-Process "$dest/Lilium.exe" -ArgumentList '--preview' -WorkingDirectory (Resolve-Path build) -WindowStyle Hidden -Wait -PassThru
if($test.ExitCode){throw "Package preview failed"}
Compress-Archive -Path $dest -DestinationPath out/Lilium-win64-preview.zip -Force
Get-Item out/Lilium-win64-preview.zip | Select-Object FullName,Length
Get-FileHash out/Lilium-win64-preview.zip
