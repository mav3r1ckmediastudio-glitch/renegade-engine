#Requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$SourceRoot,
    [Parameter(Mandatory)][string]$PackageRoot
)

$ErrorActionPreference = 'Stop'
$SourceRoot = (Get-Item -LiteralPath $SourceRoot).FullName
$PackageRoot = [IO.Path]::GetFullPath($PackageRoot)
$projects = @(
    @{ Name = 'Blockfall 3D'; Source = 'Renegade-Blockfall3D'; Descriptor = 'BLOCKFALL3D.renegade' },
    @{ Name = 'Coin Pusher'; Source = 'Renegade-CoinPusher-Physics'; Descriptor = 'COINPUSHER3D.renegade' },
    @{ Name = 'Neon Uprising Pinball'; Source = 'Renegade-Cyberpunk-Pinball'; Descriptor = 'CYBERPUNK_PINBALL.renegade' }
)
$examples = Join-Path $PackageRoot 'Examples'
$arcade = Join-Path $examples 'Arcade'
$staging = Join-Path $examples ([guid]::NewGuid().ToString())
New-Item -Path $staging -ItemType Directory -Force | Out-Null
try {
    foreach ($project in $projects) {
        $source = Join-Path $SourceRoot $project.Source
        $destination = Join-Path $staging $project.Name
        New-Item -Path $destination -ItemType Directory | Out-Null
        $descriptor = Join-Path $source $project.Descriptor
        Copy-Item -LiteralPath $descriptor -Destination $destination
        foreach ($metadata in @('AssetRegistry.renegade-assets', 'AssetMetadata.renegade-assetmeta', 'ResourceAssetMetadata.renegade-resourcemeta')) {
            $path = Join-Path $source $metadata
            if (Test-Path -LiteralPath $path -PathType Leaf) {
                Copy-Item -LiteralPath $path -Destination $destination
            }
        }
        foreach ($folder in @('Content','SourceAssets')) {
            $tree = Join-Path $source $folder
            if (!(Test-Path -LiteralPath $tree -PathType Container)) { continue }
            foreach ($file in Get-ChildItem -LiteralPath $tree -File -Recurse) {
                if ($file.Name -match '\.bak(\.|$)|\.entities\.txt$|^Gate4SelfContained\.wiscene$') { continue }
                $relative = $file.FullName.Substring($source.Length + 1)
                $target = Join-Path $destination $relative
                New-Item -Path (Split-Path -Parent $target) -ItemType Directory -Force | Out-Null
                Copy-Item -LiteralPath $file.FullName -Destination $target
            }
        }
        $fields = ConvertFrom-StringData ((Get-Content -LiteralPath $descriptor | Where-Object { $_ -match '^\w+\s*=' }) -join "`n")
        foreach ($key in @('startup_scene','startup_flow') + @($fields.Keys | Where-Object { $_ -match '^always_include_\d+_path$' })) {
            if (!(Test-Path -LiteralPath (Join-Path $destination $fields[$key]) -PathType Leaf)) {
                throw "$($project.Name) is missing $key ($($fields[$key]))"
            }
        }
        $flow = Get-Content -Raw -LiteralPath (Join-Path $destination $fields.startup_flow)
        if ($flow -notmatch ("(?m)^project_id\s*=\s*" + [regex]::Escape($fields.project_id) + "\s*$") -or
            $flow -notmatch ("(?m)^id\s*=\s*" + [regex]::Escape($fields.startup_flow_id) + "\s*$")) {
            throw "$($project.Name) descriptor does not match its Story Flow."
        }
    }
    # Keep the previous complete set until the replacement has been validated.
    $previous = Join-Path $examples ([guid]::NewGuid().ToString())
    if (Test-Path -LiteralPath $arcade) { [IO.Directory]::Move($arcade,$previous) }
    try { [IO.Directory]::Move($staging,$arcade) }
    catch {
        if (Test-Path -LiteralPath $previous) { [IO.Directory]::Move($previous,$arcade) }
        throw
    }
    if (Test-Path -LiteralPath $previous) { Remove-Item -LiteralPath $previous -Recurse -Force }
} finally {
    if (Test-Path -LiteralPath $staging) { Remove-Item -LiteralPath $staging -Recurse -Force }
}
