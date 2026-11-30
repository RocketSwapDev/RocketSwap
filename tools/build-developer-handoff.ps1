param(
    [Parameter(Mandatory=$true)][string]$Output,
    [switch]$AsDirectory
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Split-Path -Parent $PSScriptRoot))
$destination = [IO.Path]::GetFullPath($Output)
if (Test-Path -LiteralPath $destination) { throw 'Choose a new output path; existing handoffs are not overwritten.' }
$entries = [Collections.Generic.SortedDictionary[string,string]]::new([StringComparer]::OrdinalIgnoreCase)
$excludedDirectories = @('bin','obj','node_modules','__pycache__','.git','.venv','.wrangler','work','dist','pyi-work','.vs','.vscode')
function Add-HandoffFolder([string]$Folder) {
    foreach ($item in Get-ChildItem -LiteralPath $Folder -Force) {
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Linked paths are not allowed: $($item.FullName)" }
        $relative = $item.FullName.Substring($root.Length + 1).Replace('\','/')
        if ($item.PSIsContainer) {
            # Assets contain frozen runtime dependencies, including BackendCompiled.
            # They are required inputs, even when their names resemble build output.
            if (!$relative.StartsWith('assets/') -and $item.Name -in $excludedDirectories) { continue }
            if ($item.Name -in @('.git','__pycache__')) { continue }
            Add-HandoffFolder $item.FullName
        } else {
            if ($relative -eq 'assets/repair/helpers.zip') { continue }
            if ($item.Name -match '^(\.env($|\.)|\.dev\.vars($|\.)|.*\.(pdb|obj|pyc|ilk|iobj|ipdb|tmp|pfx|p12|pem|key|log|dpapi|save|pcap|pcapng|har)$)') { continue }
            if ($item.Name -in @('imgui.ini','CMakeUserPresets.json','nuitka-crash-report.xml')) { continue }
            $entries.Add($relative, $item.FullName)
        }
    }
}
foreach ($folder in @('src','assets','tools','third_party','.config','installer','NEW INSTALLER','validation')) {
    Add-HandoffFolder (Join-Path $root $folder)
}
foreach ($name in @('CMakeLists.txt','CMakePresets.json','.gitignore','.gitattributes','README.md','HANDOFF_README.md','DEV_HANDOFF.md','RELEASE.md','BUILD_INSTALLER.md','battlecars-upstream.json','CURRENT_CHANGES.md','CHANGELOG.md','CHANGELOG-VALIDATION.md')) {
    $source = Join-Path $root $name
    if (!(Test-Path -LiteralPath $source -PathType Leaf)) { throw "Missing handoff document: $name" }
    $entries.Add($name, $source)
}
foreach ($required in @('tools/update-bootstrap/updater.exe','assets/catalog/paintability.json','src/ui/pages/CarColorsPage.cpp')) {
    if (!$entries.ContainsKey($required)) { throw "Missing required handoff file: $required" }
}
function Get-StreamHash($Stream) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try { return ([BitConverter]::ToString($sha.ComputeHash($Stream))).Replace('-','').ToLowerInvariant() }
    finally { $sha.Dispose() }
}
$hashes = [Collections.Generic.List[string]]::new()
if ($AsDirectory) {
    New-Item -ItemType Directory -Path $destination | Out-Null
    foreach ($pair in $entries.GetEnumerator()) {
        $target = Join-Path $destination $pair.Key
        [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target)) | Out-Null
        Copy-Item -LiteralPath $pair.Value -Destination $target
        $expected = (Get-FileHash -LiteralPath $pair.Value -Algorithm SHA256).Hash.ToLowerInvariant()
        if ((Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected) {
            throw "Copied file verification failed: $($pair.Key)"
        }
        $hashes.Add("$expected  $($pair.Key)")
    }
    [IO.File]::WriteAllLines((Join-Path $destination 'HANDOFF_MANIFEST.sha256'), $hashes, [Text.UTF8Encoding]::new($false))
} else {
    Add-Type -AssemblyName System.IO.Compression
    $stream = [IO.File]::Open($destination, [IO.FileMode]::CreateNew)
    $archive = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($pair in $entries.GetEnumerator()) {
            $entry = $archive.CreateEntry($pair.Key, [IO.Compression.CompressionLevel]::Fastest)
            $input = [IO.File]::OpenRead($pair.Value)
            $outputStream = $entry.Open()
            try {
                $expected = Get-StreamHash $input
                $input.Position = 0
                $input.CopyTo($outputStream)
                $hashes.Add("$expected  $($pair.Key)")
            } finally { $input.Dispose(); $outputStream.Dispose() }
        }
        $manifest = $archive.CreateEntry('HANDOFF_MANIFEST.sha256')
        $writer = [IO.StreamWriter]::new($manifest.Open(), [Text.UTF8Encoding]::new($false))
        try { foreach ($line in $hashes) { $writer.WriteLine($line) } } finally { $writer.Dispose() }
    } finally { $archive.Dispose(); $stream.Dispose() }
    $stream = [IO.File]::OpenRead($destination)
    $archive = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Read)
    try {
        if ($archive.Entries.Count -ne $entries.Count + 1) { throw 'Archive entry count mismatch.' }
        foreach ($line in $hashes) {
            $expected = $line.Substring(0,64); $name = $line.Substring(66)
            $input = $archive.GetEntry($name).Open()
            try { if ((Get-StreamHash $input) -ne $expected) { throw "Archive verification failed: $name" } }
            finally { $input.Dispose() }
        }
    } finally { $archive.Dispose(); $stream.Dispose() }
}
Write-Host "Verified developer handoff: $destination ($($entries.Count) files, SHA-256 checked)."
