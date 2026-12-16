$ErrorActionPreference='Stop'
$dest='out/Lilium'
New-Item -ItemType Directory -Force $dest | Out-Null
$runtime=@('Lilium.exe','avcodec-62.dll','avformat-62.dll','avutil-60.dll','swresample-6.dll')
foreach($name in $runtime){
 Copy-Item -LiteralPath "build/$name" -Destination $dest
}
Copy-Item LICENSE,README.md,STATUS.md,ACOUSTICS.md,BENCHMARKS.md,bootstrap.ps1 -Destination $dest
Copy-Item deps/LICENSE.txt "$dest/FFmpeg-LGPL-3.txt"
Copy-Item deps/GPL.txt "$dest/GPL-3.txt"
Copy-Item deps/taglib-2.3.2/COPYING.MPL "$dest/TagLib-MPL-1.1.txt"
Copy-Item deps/taglib-2.3.2/AUTHORS "$dest/TagLib-authors.txt"
Copy-Item deps/taglib-2.3.2/3rdparty/utfcpp/LICENSE "$dest/utfcpp-Boost.txt"
Copy-Item "$(Split-Path (Get-Command clang++).Source)/../LICENSE.TXT" "$dest/LLVM.txt"
deps/bin/ffmpeg.exe -version | Set-Content "$dest/FFmpeg-build.txt"
# Explicit file list keeps local profiles and unrelated files out of the archive.
$items=$runtime+@('LICENSE','README.md','STATUS.md','ACOUSTICS.md','BENCHMARKS.md','bootstrap.ps1','FFmpeg-LGPL-3.txt','GPL-3.txt','TagLib-MPL-1.1.txt','TagLib-authors.txt','utfcpp-Boost.txt','LLVM.txt','FFmpeg-build.txt')
$archive='out/Lilium-win64-preview.zip'
$files=$items|ForEach-Object {"Lilium/$_"}
tar.exe -a -cf $archive -C out @files
if($LASTEXITCODE){throw 'Archive creation failed'}
$check=Join-Path (Resolve-Path build) ('verify-'+[guid]::NewGuid())
Expand-Archive -LiteralPath $archive -DestinationPath $check
foreach($name in $items){
 if((Get-FileHash "$check/Lilium/$name").Hash -ne (Get-FileHash "$dest/$name").Hash){throw "Archive mismatch $name"}
}
foreach($mode in '--preview','--verify-controls','--smoke'){
 $test=Start-Process "$check/Lilium/Lilium.exe" -ArgumentList $mode -WorkingDirectory $check -WindowStyle Hidden -Wait -PassThru
 if($test.ExitCode){throw "Extracted executable failed $mode"}
}
Get-Item $archive | Select-Object FullName,Length
(Get-FileHash $archive).Hash
