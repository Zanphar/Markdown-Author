# Rebuild the website's local download and screenshot assets.
# Run .\dist.bat first, then from this folder: .\refresh-downloads.ps1
$ErrorActionPreference = "Stop"

$site = $PSScriptRoot
$root = Split-Path -Parent $site
$downloads = Join-Path $site "downloads"
$assets = Join-Path $site "assets"

$cmake = Get-Content (Join-Path $root "CMakeLists.txt") -Raw
$version = "1.0.0"
if ($cmake -match 'project\(MarkdownAuthor VERSION ([0-9]+\.[0-9]+\.[0-9]+)') {
  $version = $Matches[1]
}

$zip = Join-Path $root "dist\windows\Markdown-Author-$version-win64.zip"
$setup = Join-Path $root "dist\windows\Markdown-Author-$version-win64-setup.exe"
if (-not (Test-Path $zip)) {
  throw "Missing $zip. Run dist.bat first."
}

New-Item -ItemType Directory -Force -Path $downloads | Out-Null
New-Item -ItemType Directory -Force -Path $assets | Out-Null

Copy-Item (Join-Path $root "docs\*.png") $assets -Force
Copy-Item (Join-Path $root "res\Markdown-Author.png") (Join-Path $assets "icon.png") -Force
Copy-Item $zip $downloads -Force
if (Test-Path $setup) {
  Copy-Item $setup $downloads -Force
} else {
  Write-Warning "Installer not found; the website will only offer the portable build."
}

$temp = Join-Path ([IO.Path]::GetTempPath()) ("Markdown-Author-source-" + [Guid]::NewGuid().ToString("N"))
$sourceFolder = Join-Path $temp "Markdown-Author-$version-source"
New-Item -ItemType Directory -Force -Path $sourceFolder | Out-Null
foreach ($dir in @("src", "res", "samples", "docs", "installer", "scripts")) {
  Copy-Item (Join-Path $root $dir) (Join-Path $sourceFolder $dir) -Recurse -Force
}
foreach ($file in @("CMakeLists.txt", "README.md", "LICENSE", "CHANGES.md", "dist.bat", ".gitignore")) {
  Copy-Item (Join-Path $root $file) (Join-Path $sourceFolder $file) -Force
}

$sourceZip = Join-Path $downloads "Markdown-Author-$version-source.zip"
if (Test-Path $sourceZip) { Remove-Item $sourceZip -Force }
Compress-Archive -Path $sourceFolder -DestinationPath $sourceZip -CompressionLevel Optimal
Remove-Item $temp -Recurse -Force

$files = Get-ChildItem $downloads -File | Where-Object { $_.Name -ne "CHECKSUMS.txt" } | Sort-Object Name
$lines = foreach ($file in $files) {
  $hash = (Get-FileHash $file.FullName -Algorithm SHA256).Hash.ToLower()
  "$hash  $($file.Name)"
}
[IO.File]::WriteAllText((Join-Path $downloads "CHECKSUMS.txt"), (($lines -join "`n") + "`n"), [Text.Encoding]::ASCII)

$files | Select-Object Name, Length | Format-Table -AutoSize
Write-Host "Checksums written to downloads\CHECKSUMS.txt"
