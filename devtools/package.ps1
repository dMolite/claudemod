# Packs the built mod into a zip that only has to be extracted into the
# Half-Life folder. Build Release first.
#   powershell -ExecutionPolicy Bypass -File devtools\package.ps1 -Version 0.1
param(
	[string]$Version = 'dev',
	[string]$OutDir = 'package'
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
if (-not [IO.Path]::IsPathRooted($OutDir)) { $OutDir = Join-Path $root $OutDir }
$stage = Join-Path $OutDir 'stage'
$mod = Join-Path $stage 'claudemod'
$zip = Join-Path $OutDir "claudemod-$Version-windows.zip"

# Source in the repository (wildcards allowed) -> folder in the mod
$files = @(
	@('projects/vs2019/Release/hldll/hl.dll',       'dlls'),
	@('projects/vs2019/Release/hl_cdll/client.dll', 'cl_dlls'),
	@('cl_dll/gl_shaders/*.frag',                   'gl_shaders'),
	@('cl_dll/gl_shaders/*.vert',                   'gl_shaders'),
	@('cl_dll/sprites/*.spr',                       'sprites'),
	@('cl_dll/gfx/shell/*.lst',                     'gfx/shell'),
	@('cl_dll/weather.txt',                         ''),
	@('game/claudemod/*',                           '')
)

if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
if (Test-Path $zip) { Remove-Item $zip -Force }

foreach ($entry in $files) {
	$found = @(Get-ChildItem -Path (Join-Path $root $entry[0]) -File -ErrorAction SilentlyContinue)
	if ($found.Count -eq 0) { throw "Nothing found for $($entry[0]), was Release built?" }
	$target = $mod
	if ($entry[1]) { $target = Join-Path $mod $entry[1] }
	New-Item -ItemType Directory -Force $target | Out-Null
	$found | Copy-Item -Destination $target
}

if (-not (Test-Path (Join-Path $mod 'liblist.gam'))) { throw 'liblist.gam is missing' }

# Licenses of the SDK and of GLEW, which is built into client.dll
$licenses = Join-Path $mod 'licenses'
New-Item -ItemType Directory -Force $licenses | Out-Null
Copy-Item (Join-Path $root 'LICENSE') (Join-Path $licenses 'half-life-sdk.txt')
Copy-Item (Join-Path $root 'external/GLEW/LICENSE.txt') (Join-Path $licenses 'glew.txt')

# The version shown by the game follows the release
if ($Version -match '^\d') {
	$liblist = Join-Path $mod 'liblist.gam'
	$text = [IO.File]::ReadAllText($liblist) -replace '(?m)^version "[^"]*"', "version `"$Version`""
	[IO.File]::WriteAllText($liblist, $text)
}

# Entry names with '/', CreateFromDirectory of old PowerShell versions writes '\'
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$archive = [IO.Compression.ZipFile]::Open($zip, 'Create')
try {
	$prefix = (Resolve-Path $stage).ProviderPath.Length + 1
	foreach ($file in Get-ChildItem $stage -Recurse -File) {
		$name = $file.FullName.Substring($prefix).Replace('\', '/')
		[IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $file.FullName, $name) | Out-Null
	}
}
finally { $archive.Dispose() }
Remove-Item $stage -Recurse -Force
Write-Host "Created $zip"
