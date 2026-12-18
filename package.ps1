# SPDX-License-Identifier: GPL-3.0-only
param([switch]$SideBySide)
$ErrorActionPreference='Stop'
# Fail before staging if the local source bundle no longer matches the pins
# used by the build scripts or if the reviewed codec configuration changed.
$config=Get-Content deps/audio-build/ffbuild/config.mak
foreach($flag in 'CONFIG_SHARED','!CONFIG_STATIC','!CONFIG_GPL','!CONFIG_NONFREE','!CONFIG_VERSION3','!CONFIG_NETWORK'){
 if($config -cnotcontains "$flag=yes"){throw "Unexpected FFmpeg setting for $flag"}
}
$libraryInputs=@('codecs.ps1','bootstrap.ps1','deps/ffmpeg-source.tar.gz','deps/taglib.tar.gz','deps/sql.zip')
foreach($path in $libraryInputs | Select-Object -Skip 2){
 $digest=(Get-FileHash -LiteralPath $path).Hash
 $pin=if($path -eq 'deps/ffmpeg-source.tar.gz'){
  Select-String -LiteralPath codecs.ps1 -SimpleMatch 'Get-FileHash $archive'
 }else{
  Select-String -LiteralPath bootstrap.ps1 -SimpleMatch $path
 }
 if(!($pin.Line -match $digest)){throw "Source archive disagrees with build pin for $path"}
}
$stage=if($SideBySide){'out/preview'}else{'out'}
if($SideBySide -and (Test-Path 'out/preview/Lilium/Lilium.exe')){
 $preview=(Resolve-Path 'out/preview/Lilium/Lilium.exe').Path
 if((Get-Process Lilium -ErrorAction SilentlyContinue).Path -contains $preview){
   $stage="out/preview-$(Get-Date -Format yyyyMMdd-HHmmss)"
 }
}
$dest=Join-Path $stage 'Lilium'
New-Item -ItemType Directory -Force $dest | Out-Null
$runtime=@('Lilium.exe','verify_pcm.exe','avcodec-62.dll','avformat-62.dll','avutil-60.dll','swresample-6.dll')
foreach($name in $runtime){
 Copy-Item -LiteralPath "build/$name" -Destination $dest
}
Copy-Item GUIDE.md,BETA.md,BUILD.md,codecs.ps1,LICENSE,README.md,STATUS.md,ACOUSTICS.md,SPACE.md,SIGNATURE.md,BENCHMARKS.md,bootstrap.ps1 -Destination $dest
Copy-Item deps/audio-build/COPYING.LGPLv2.1 "$dest/FFmpeg-LGPL-2.1.txt"
Copy-Item deps/audio-build/LICENSE.md "$dest/FFmpeg-license.md"
Copy-Item deps/taglib-2.3.2/COPYING.LGPL "$dest/TagLib-LGPL-2.1.txt"
Copy-Item deps/taglib-2.3.2/AUTHORS "$dest/TagLib-authors.txt"
Copy-Item deps/taglib-2.3.2/3rdparty/utfcpp/LICENSE "$dest/utfcpp-Boost.txt"
Copy-Item "$(Split-Path (Get-Command clang++).Source)/../LICENSE.TXT" "$dest/LLVM.txt"
@('FFmpeg ffe6cbcbb34c2e352d18ca16b998e4887354a418', (clang --version | Select-Object -First 1), (Get-Content deps/audio-build/ffbuild/config.mak | Where-Object {$_ -match '^FFMPEG_CONFIGURATION='})) | Set-Content "$dest/FFmpeg-build.txt"
foreach($dll in $runtime | Where-Object {$_ -like '*.dll'}){
 $component=$dll.Split('-')[0]
 if((Get-FileHash "$dest/$dll").Hash -ne (Get-FileHash "deps/audio-build/lib$component/$dll").Hash){throw "Unexpected codec $dll"}
}
# Explicit file list keeps local profiles and unrelated files out of the archive.
$items=$runtime+@('BETA.md','GUIDE.md','BUILD.md','LICENSE','README.md','STATUS.md','ACOUSTICS.md','SPACE.md','SIGNATURE.md','BENCHMARKS.md','bootstrap.ps1','codecs.ps1','FFmpeg-LGPL-2.1.txt','FFmpeg-license.md','TagLib-LGPL-2.1.txt','TagLib-authors.txt','utfcpp-Boost.txt','LLVM.txt','FFmpeg-build.txt')
# Staging extracts only the known files, so compare the complete archive list
# here as well. A new notice must also reach installations upgraded in place.
$manifest=[regex]::Match((Get-Content updates.hpp -Raw),'(?s)files\[\]\s*=\s*\{([^}]+)\}').Groups[1].Value
$updateNames=[regex]::Matches($manifest,'L"([^"]+)"') | ForEach-Object {$_.Groups[1].Value}
if(!$updateNames -or (Compare-Object -CaseSensitive $items $updateNames)){throw 'Installer and portable ZIP manifests differ'}
$archive='out/Lilium-win64-preview.zip'
$productVersion=(Get-Item "$dest/Lilium.exe").VersionInfo.ProductVersion
foreach($name in 'Lilium.exe','verify_pcm.exe'){
 $info=(Get-Item "$dest/$name").VersionInfo
 if(!$productVersion -or $info.ProductName -cne 'Lilium' -or
    $info.ProductVersion -cne $productVersion -or $info.OriginalFilename -cne $name){
  throw "Unexpected version metadata for $name"
 }
}
# Check text and embedded binary strings before creating a distributable.
# Decode bytes one-to-one so UTF-16 paths at odd offsets are covered too.
$bytesAsText=[Text.Encoding]::GetEncoding(28591)
$patterns=foreach($path in @($env:USERPROFILE,'C:\Users\')){
 foreach($form in @($path,$path.Replace('\','/'))){
  foreach($encoding in @([Text.Encoding]::UTF8,[Text.Encoding]::Unicode)){
   $bytesAsText.GetString($encoding.GetBytes($form))
  }
 }
}
foreach($item in $items){
 $content=$bytesAsText.GetString([IO.File]::ReadAllBytes((Resolve-Path "$dest/$item").Path))
 foreach($pattern in $patterns){
  if($content.IndexOf($pattern,[StringComparison]::OrdinalIgnoreCase) -ge 0){
   throw "Possible Windows profile path in $item"
  }
 }
}
$files=$items|ForEach-Object {"Lilium/$_"}
tar.exe -a -cf $archive -C $stage @files
if($LASTEXITCODE){throw 'Archive creation failed'}
$check=Join-Path (Resolve-Path build) ('verify-'+[guid]::NewGuid())
Expand-Archive -LiteralPath $archive -DestinationPath $check
foreach($name in $items){
 if((Get-FileHash "$check/Lilium/$name").Hash -ne (Get-FileHash "$dest/$name").Hash){throw "Archive mismatch $name"}
}
foreach($mode in "--check-version v$productVersion",'--preview','--verify-controls','--smoke'){
 $test=Start-Process "$check/Lilium/Lilium.exe" -ArgumentList $mode -WorkingDirectory $check -WindowStyle Hidden -Wait -PassThru
 if($test.ExitCode){throw "Extracted executable failed $mode"}
}
Push-Location $check
try{
 ./Lilium/verify_pcm.exe
 if($LASTEXITCODE){throw 'Packaged PCM verifier failed'}
}finally{Pop-Location}
# Corresponding source for libraries is kept separate from the portable player.
tar.exe -a -cf out/Lilium-library-sources.zip @libraryInputs
if($LASTEXITCODE){throw 'Library source archive failed'}
$sourceCheck=Join-Path $check 'library-sources'
Expand-Archive -LiteralPath out/Lilium-library-sources.zip -DestinationPath $sourceCheck
foreach($path in $libraryInputs){
 if((Get-FileHash -LiteralPath (Join-Path $sourceCheck $path)).Hash -ne (Get-FileHash -LiteralPath $path).Hash){
  throw "Library source archive mismatch for $path"
 }
}
Push-Location build
try{
 ./update_test.exe --install
 if($LASTEXITCODE){throw "Upgrade test failed with $LASTEXITCODE"}
}finally{Pop-Location}
Get-Item $archive | Select-Object FullName,Length
(Get-FileHash $archive).Hash
