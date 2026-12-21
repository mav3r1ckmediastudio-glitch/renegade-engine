#Requires -Version 5.1

[CmdletBinding()]
param(
    [ValidateSet("Debug", "Release")]
    [string[]]$Configuration = @("Debug", "Release"),

    [switch]$Clean,

    [switch]$DiscardBuildObjectsAfterTests,

    [string]$ArtifactRoot,

    [string]$AlphaArcadeSourceRoot,

    [string]$AlphaCanopyArchive,

    [string]$AlphaDocksArchive,
    [string]$AlphaDocksBlender = "blender",
    [string]$AlphaDocksProject,

    [string]$AlphaKestrelRoot,

    [string]$AlphaMoonlitProject,
    [string]$AlphaVehicleTemplates,
    [string]$AlphaMoonlitModels,
    [string]$AlphaMoonlitBlender = "blender",

    [string[]]$AlphaUiSources,

    [switch]$DiscardBuildObjectsBeforeTests
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

. (Join-Path $PSScriptRoot "Windows-Build.Common.ps1")

function Remove-LinkedBuildObjects {
    param([string]$BuildRoot, [string]$CurrentConfiguration)

    $objects = @(Get-ChildItem -LiteralPath $buildRoot -Recurse -File -Filter '*.obj' |
        Where-Object { $_.FullName -like "*.dir\$currentConfiguration\*" })
    [long]$reclaimedBytes = 0
    foreach ($object in $objects) {
        $reclaimedBytes += $object.Length
        Remove-Item -LiteralPath $object.FullName -ErrorAction Stop
    }
    Write-Host "Removed $($objects.Count) compiler objects and reclaimed $reclaimedBytes bytes for $currentConfiguration."
}

$repositoryRoot = Get-RenegadeRepositoryRoot
$wickedCommit = Assert-RenegadeWickedBaseline -RepositoryRoot $repositoryRoot
Set-RenegadePinnedDirectXMath -RepositoryRoot $repositoryRoot
$cmakeCommand = Get-Command cmake -ErrorAction SilentlyContinue
if (-not $cmakeCommand) {
    throw "CMake 3.20 or newer is required to build Renegade Studio."
}
$ctestCommand = Get-Command ctest -ErrorAction SilentlyContinue
if (-not $ctestCommand) {
    throw "CTest is required to validate the Renegade bridge."
}

$buildRoot = Join-Path $repositoryRoot "BUILD\renegade"
if ($Clean -and (Test-Path $buildRoot -PathType Container)) {
    Remove-Item -Path $buildRoot -Recurse -Force
}
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null

if ([string]::IsNullOrWhiteSpace($ArtifactRoot)) {
    $timestamp = Get-Date -Format "yyyyMMdd-HHmmss"
    $ArtifactRoot = Join-Path $repositoryRoot "artifacts\studio\studio-$timestamp"
}
$ArtifactRoot = [System.IO.Path]::GetFullPath($ArtifactRoot)
New-Item -ItemType Directory -Path $ArtifactRoot -Force | Out-Null

$renegadeCommit = (& git -C $repositoryRoot rev-parse HEAD | Select-Object -First 1).Trim()
$startedUtc = (Get-Date).ToUniversalTime()
$resultPath = Join-Path $ArtifactRoot "build-result.json"
$result = [ordered]@{
    schemaVersion = 1
    status = "IN_PROGRESS"
    startedUtc = $startedUtc.ToString("o")
    completedUtc = $null
    renegadeCommit = $renegadeCommit
    wickedCommit = $wickedCommit
    configurations = @($Configuration)
    platform = "x64"
    targets = @(
        "RenegadeStudio",
        "RenegadeRuntime",
        "RenegadeBridgeTests",
        "RenegadePlayerPrefabTests",
        "RenegadeDiagnosticServiceTests",
        "RenegadeNightSkyTests",
        "RenegadeMoonTests",
        "RenegadeShootingStarsTests",
        "RenegadeCloudFormationTests",
        "RenegadeDependencyProcessFixture",
        "RenegadeAssetRegistryProcessFixture"
    )
    embeddedShaders = $true
    outputs = @()
    error = $null
}

$stopwatch = [System.Diagnostics.Stopwatch]::StartNew()

try {
    Invoke-RenegadeLoggedCommand `
        -FilePath $cmakeCommand.Source `
        -ArgumentList @(
            "-S", $repositoryRoot,
            "-B", $buildRoot,
            "-A", "x64",
            "-DRENEGADE_EMBED_SHADERS=ON"
            # Clean hosted builds never relink incrementally. Keep full symbols and
            # discard unused code instead of producing an ILK for every test EXE.
            if ($env:GITHUB_ACTIONS -eq 'true' -and $Clean -and $Configuration -contains 'Debug') {
                '-DCMAKE_EXE_LINKER_FLAGS_DEBUG=/DEBUG:FULL /INCREMENTAL:NO /OPT:REF'
                '-DCMAKE_SHARED_LINKER_FLAGS_DEBUG=/DEBUG:FULL /INCREMENTAL:NO /OPT:REF'
            }
        ) `
        -WorkingDirectory $repositoryRoot `
        -LogPath (Join-Path $ArtifactRoot "logs\01-configure.log")

    foreach ($currentConfiguration in $Configuration) {
        $alphaBuildTargets = @("RenegadeStudioCI")
        if ($AlphaCanopyArchive -or $AlphaKestrelRoot -or $AlphaMoonlitProject -or $AlphaVehicleTemplates) { $alphaBuildTargets += "RenegadeAlphaExampleAuthor" }
        Invoke-RenegadeLoggedCommand `
            -FilePath $cmakeCommand.Source `
            -ArgumentList @(
                "--build", $buildRoot,
                "--config", $currentConfiguration,
                # One aggregate MSBuild graph avoids rebuilding/checking the same
                # Wicked and Renegade dependencies for separate root targets.
                "--target"
                $alphaBuildTargets
                "--parallel"
            ) `
            -WorkingDirectory $repositoryRoot `
            -LogPath (Join-Path $ArtifactRoot "logs\$currentConfiguration\02-build.log")

        # The hosted terrain tests write and reopen large scene archives.
        # By this point every target has linked and CTest needs no compiler objects.
        if ($DiscardBuildObjectsBeforeTests) {
            Remove-LinkedBuildObjects -BuildRoot $buildRoot -CurrentConfiguration $currentConfiguration
        }

        Invoke-RenegadeLoggedCommand `
            -FilePath $ctestCommand.Source `
            -ArgumentList @(
                "--test-dir", $buildRoot,
                "-C", $currentConfiguration,
                # A hung CTest case must fail with a diagnostic instead of
                # consuming the remaining GitHub job runtime.
                "--timeout", "180",
                "--output-on-failure"
            ) `
            -WorkingDirectory $repositoryRoot `
            -LogPath (Join-Path $ArtifactRoot "logs\$currentConfiguration\03-tests.log")

        if ($DiscardBuildObjectsAfterTests -and !$DiscardBuildObjectsBeforeTests) {
            Remove-LinkedBuildObjects -BuildRoot $buildRoot -CurrentConfiguration $currentConfiguration
        }

        $studioDirectory = Join-Path $buildRoot "Studio\$currentConfiguration"
        $studioExecutable = Join-Path $studioDirectory "RenegadeStudio.exe"
        $dxCompiler = Join-Path $studioDirectory "dxcompiler.dll"
        $fixtureScene = Join-Path $studioDirectory "Content\cube.wiscene"
        $runtimeDirectory = Join-Path $buildRoot "Runtime\$currentConfiguration"
        $runtimeExecutable = Join-Path $runtimeDirectory "RenegadeRuntime.exe"
        $runtimeDxCompiler = Join-Path $runtimeDirectory "dxcompiler.dll"
        $runtimeFixtureScene = Join-Path $runtimeDirectory "Content\cube.wiscene"
        $dependencyProofExecutable = Join-Path `
            $buildRoot `
            "Tests\$currentConfiguration\RenegadeDependencyProcessFixture.exe"
        $assetRegistryProofExecutable = Join-Path `
            $buildRoot `
            "Tests\$currentConfiguration\RenegadeAssetRegistryProcessFixture.exe"

        $packageRoot = Join-Path $ArtifactRoot "packages\RenegadeStudio-$currentConfiguration"
        New-Item -ItemType Directory -Path $packageRoot -Force | Out-Null
        Copy-Item -Path $studioExecutable -Destination $packageRoot -Force
        Copy-Item -Path $dxCompiler -Destination $packageRoot -Force
        Copy-Item `
            -Path (Join-Path $studioDirectory "Content") `
            -Destination (Join-Path $packageRoot "Content") `
            -Recurse `
            -Force
        Copy-Item `
            -Path (Join-Path $repositoryRoot "Studio\package\*") `
            -Destination $packageRoot `
            -Force

        $particleRoot = Join-Path $packageRoot "Content\Particles"
        $particleCheck = Join-Path $repositoryRoot "cmake\VerifyParticleStarters.cmake"
        & $cmakeCommand.Source "-DRENEGADE_PARTICLE_ROOT=$particleRoot" -P $particleCheck
        if ($LASTEXITCODE -ne 0) {
            throw "Studio package failed the particle starter check."
        }

        $expectedStartupMedia = @(
            "renegade_logo_reveal_v2.mp4",
            "renegade_identity_handshake_v1.mp4",
            "renegade_identity_handshake_final.bmp"
        )
        foreach ($startupMedia in $expectedStartupMedia) {
            $builtStartupMedia = Join-Path `
                $studioDirectory `
                "Content\startup\$startupMedia"
            $packagedStartupMedia = Join-Path `
                $packageRoot `
                "Content\startup\$startupMedia"
            if (-not (Test-Path $builtStartupMedia -PathType Leaf)) {
                throw "Compiled Studio Content is missing startup media $startupMedia."
            }
            if (-not (Test-Path $packagedStartupMedia -PathType Leaf)) {
                throw "Packaged Studio Content is missing startup media $startupMedia."
            }
            if ((Get-Item $packagedStartupMedia).Length -ne
                (Get-Item $builtStartupMedia).Length) {
                throw "Packaged startup media size differs from compiled Content: $startupMedia."
            }
        }

        $expectedMarkerIcons = @(
            "audio_source.png",
            "audio_zone.png",
            "camera.png",
            "checkpoint.png",
            "decal_projector.png",
            "light_directional.png",
            "light_point.png",
            "light_rectangle.png",
            "light_spot.png",
            "npc_spawn.png",
            "particle_emitter.png",
            "physics_volume.png",
            "pickup_spawn.png",
            "player_start.png",
            "script_entity.png",
            "trigger_zone.png",
            "waypoint.png",
            "zone_presets.png"
        )
        $builtMarkerIconRoot = Join-Path $studioDirectory "Content\editor\markericons"
        $packagedMarkerIconRoot = Join-Path $packageRoot "Content\editor\markericons"
        foreach ($markerIcon in $expectedMarkerIcons) {
            if (-not (Test-Path (Join-Path $builtMarkerIconRoot $markerIcon) -PathType Leaf)) {
                throw "Compiled Studio Content is missing marker icon $markerIcon."
            }
            if (-not (Test-Path (Join-Path $packagedMarkerIconRoot $markerIcon) -PathType Leaf)) {
                throw "Packaged Studio Content is missing marker icon $markerIcon."
            }
        }
        $packagedMarkerIcons = @(Get-ChildItem $packagedMarkerIconRoot -File -Filter "*.png")
        if ($packagedMarkerIcons.Count -ne $expectedMarkerIcons.Count) {
            throw "Packaged Studio must contain exactly $($expectedMarkerIcons.Count) stock marker icons."
        }

        $stockActionRoot = Join-Path `
            $packageRoot `
            "Content\ScriptLibrary\RenegadeStockActions"
        $stockActionManifest = Join-Path `
            $stockActionRoot `
            "renegade-script-package.json"
        if (-not (Test-Path $stockActionManifest -PathType Leaf)) {
            throw "S7 stock Action manifest was not packaged beside RenegadeStudio.exe."
        }
        $stockActionFiles = @(
            Get-ChildItem -Path $stockActionRoot -File -Filter "*.lua"
        )
        if ($stockActionFiles.Count -ne 6) {
            throw "S7 packaged Studio must contain exactly six stock Lua Actions."
        }

        foreach ($zone in @("Trigger", "Win", "Message", "Objective", "Checkpoint", "Transition", "Teleport", "Health", "Kill", "Encounter", "Dialogue", "Ambience", "Environment", "Location")) {
            $zonePackage = Join-Path $packageRoot "Content\ScriptLibrary\RenegadeZones\$zone"
            foreach ($file in @("renegade-script-package.json", "${zone}Zone.lua")) {
                if (-not (Test-Path (Join-Path $zonePackage $file) -PathType Leaf)) {
                    throw "Packaged Studio is missing the $zone zone script package file $file."
                }
            }
        }

        # The owner audit must travel with the exact executable it validates.
        # A green source-tree document is not usable evidence when the Release
        # artifact is downloaded and tested outside the repository.
        $ownerDocsRoot = Join-Path $packageRoot "Docs"
        $storyFlowOwnerAudit = Join-Path `
            $repositoryRoot `
            "docs\STORY_FLOW_GATE5_OWNER_TEST.md"
        if (-not (Test-Path $storyFlowOwnerAudit -PathType Leaf)) {
            throw "Story Flow Gate 5 owner-audit instructions are missing."
        }
        New-Item -ItemType Directory -Path $ownerDocsRoot -Force | Out-Null
        $stockActionsOwnerAudit = Join-Path `
            $repositoryRoot `
            "docs\SCRIPTING_S7_STOCK_ACTIONS_OWNER_TEST.md"
        if (-not (Test-Path $stockActionsOwnerAudit -PathType Leaf)) {
            throw "S7 stock Actions owner-test instructions are missing."
        }
        Copy-Item `
            -Path $stockActionsOwnerAudit `
            -Destination $ownerDocsRoot `
            -Force
        $packagedStoryFlowOwnerAudit = Join-Path `
            $ownerDocsRoot `
            "STORY_FLOW_GATE5_OWNER_TEST.md"
        Copy-Item `
            -Path $storyFlowOwnerAudit `
            -Destination $packagedStoryFlowOwnerAudit `
            -Force
        if (-not (Test-Path $packagedStoryFlowOwnerAudit -PathType Leaf)) {
            throw "Story Flow Gate 5 owner-audit instructions were not packaged."
        }

        $storyFlowGate6OwnerAudit = Join-Path `
            $repositoryRoot `
            "docs\STORY_FLOW_GATE6_OWNER_TEST.md"
        if (-not (Test-Path $storyFlowGate6OwnerAudit -PathType Leaf)) {
            throw "Story Flow Gate 6 owner-audit instructions are missing."
        }
        $packagedStoryFlowGate6OwnerAudit = Join-Path `
            $ownerDocsRoot `
            "STORY_FLOW_GATE6_OWNER_TEST.md"
        Copy-Item `
            -Path $storyFlowGate6OwnerAudit `
            -Destination $packagedStoryFlowGate6OwnerAudit `
            -Force
        if (-not (Test-Path $packagedStoryFlowGate6OwnerAudit -PathType Leaf)) {
            throw "Story Flow Gate 6 owner-audit instructions were not packaged."
        }

        # Gate 5 owner builds consume the exact governed inputs emitted beside
        # the compiled Studio, including pinned Wicked licence/notice files.
        # Copy that resolved set over the source package placeholders so the
        # assembled Studio remains self-contained outside the repository.
        $studioBuildInputs = Join-Path $studioDirectory "BuildInputs"
        if (-not (Test-Path $studioBuildInputs -PathType Container)) {
            throw "LP06 Gate 5 Studio build inputs were not emitted by CMake."
        }
        $packageBuildInputs = Join-Path $packageRoot "BuildInputs"
        New-Item -ItemType Directory -Path $packageBuildInputs -Force | Out-Null
        Copy-Item `
            -Path (Join-Path $studioBuildInputs "*") `
            -Destination $packageBuildInputs `
            -Recurse `
            -Force

        # LP05 Gate 8: exercise dependency extraction from the assembled
        # package twice as separate processes. Graph outputs live outside the
        # fixture, and every fixture file is hashed before and after so a
        # nominally successful extractor cannot conceal a source mutation.
        $proofToolRoot = Join-Path $packageRoot "Tools"
        $proofProjectRoot = Join-Path $packageRoot "Proof\LP05"
        New-Item -ItemType Directory -Path $proofToolRoot -Force | Out-Null
        New-Item -ItemType Directory -Path $proofProjectRoot -Force | Out-Null
        $packagedProofExecutable = Join-Path `
            $proofToolRoot `
            "RenegadeDependencyProcessFixture.exe"
        Copy-Item `
            -Path $dependencyProofExecutable `
            -Destination $packagedProofExecutable `
            -Force
        Copy-Item -Path $dxCompiler -Destination $proofToolRoot -Force
        Copy-Item `
            -Path (Join-Path $repositoryRoot "Tests\fixtures\lp05\process-project\*") `
            -Destination $proofProjectRoot `
            -Recurse `
            -Force

        $getProofFileRecords = {
            param([string]$Root)
            $prefixLength = $Root.TrimEnd(
                [System.IO.Path]::DirectorySeparatorChar
            ).Length + 1
            @(
                Get-ChildItem -Path $Root -File -Recurse |
                    Sort-Object FullName |
                    ForEach-Object {
                        [ordered]@{
                            path = $_.FullName.Substring($prefixLength).Replace(
                                [System.IO.Path]::DirectorySeparatorChar,
                                [char]'/'
                            )
                            bytes = $_.Length
                            sha256 = (Get-FileHash -Path $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
                        }
                    }
            )
        }
        $proofFilesBefore = & $getProofFileRecords -Root $proofProjectRoot
        $proofRoot = Join-Path $ArtifactRoot "proof\$currentConfiguration"
        New-Item -ItemType Directory -Path $proofRoot -Force | Out-Null
        $proofGraphFirst = Join-Path $proofRoot "dependency-graph-1.json"
        $proofGraphSecond = Join-Path $proofRoot "dependency-graph-2.json"

        & $packagedProofExecutable $proofProjectRoot $proofGraphFirst
        if ($LASTEXITCODE -ne 0) {
            throw "LP05 Gate 8 packaged dependency proof run 1 failed with exit code $LASTEXITCODE."
        }
        & $packagedProofExecutable $proofProjectRoot $proofGraphSecond
        if ($LASTEXITCODE -ne 0) {
            throw "LP05 Gate 8 packaged dependency proof run 2 failed with exit code $LASTEXITCODE."
        }

        $firstGraphRecord = Get-RenegadeFileRecord -Path $proofGraphFirst
        $secondGraphRecord = Get-RenegadeFileRecord -Path $proofGraphSecond
        if ($firstGraphRecord.sha256 -ne $secondGraphRecord.sha256 -or
            $firstGraphRecord.bytes -ne $secondGraphRecord.bytes) {
            throw "LP05 Gate 8 separate-process dependency graphs were not byte-identical."
        }
        $proofFilesAfter = & $getProofFileRecords -Root $proofProjectRoot
        $beforeJson = $proofFilesBefore | ConvertTo-Json -Depth 4 -Compress
        $afterJson = $proofFilesAfter | ConvertTo-Json -Depth 4 -Compress
        if ($beforeJson -ne $afterJson) {
            throw "LP05 Gate 8 dependency extraction modified the packaged project fixture."
        }
        Write-Host (
            "LP05_GATE8_GRAPH_SHA256={0} BYTES={1}" -f
                $firstGraphRecord.sha256,
                $firstGraphRecord.bytes
        )
        $dependencyProofRecord = [ordered]@{
            status = "PASS"
            processRuns = 2
            executable = Get-RenegadeFileRecord -Path $packagedProofExecutable
            graph = $firstGraphRecord
            projectFileCount = $proofFilesBefore.Count
            projectFiles = $proofFilesBefore
        }

        # LC01 Gate 5: prove durable asset identity and provenance from the
        # assembled package across independent process invocations and Project
        # Open. The packaged fixture remains immutable; all controlled source
        # edits and moves occur in a disposable artifact working copy.
        $lc01ToolRoot = Join-Path $packageRoot "Tools"
        $lc01FixtureRoot = Join-Path $packageRoot "Proof\LC01"
        New-Item -ItemType Directory -Path $lc01ToolRoot -Force | Out-Null
        Copy-Item -Path (Join-Path $repositoryRoot "Tools\Read-RenegadeDiagnostics.py") -Destination $lc01ToolRoot -Force
        New-Item -ItemType Directory -Path $lc01FixtureRoot -Force | Out-Null
        $packagedAssetRegistryProof = Join-Path `
            $lc01ToolRoot `
            "RenegadeAssetRegistryProcessFixture.exe"
        Copy-Item `
            -Path $assetRegistryProofExecutable `
            -Destination $packagedAssetRegistryProof `
            -Force
        Copy-Item `
            -Path (Join-Path $repositoryRoot "Tests\fixtures\lc01\process-project\*") `
            -Destination $lc01FixtureRoot `
            -Recurse `
            -Force

        $lc01FixtureFilesBefore = & $getProofFileRecords -Root $lc01FixtureRoot
        $lc01ProofRoot = Join-Path $ArtifactRoot "proof\$currentConfiguration\lc01"
        $lc01WorkingRoot = Join-Path $lc01ProofRoot "working-project"
        New-Item -ItemType Directory -Path $lc01WorkingRoot -Force | Out-Null
        Copy-Item -Path (Join-Path $lc01FixtureRoot "*") `
            -Destination $lc01WorkingRoot -Recurse -Force

        $lc01InitEvidence = Join-Path $lc01ProofRoot "registry-init.json"
        $lc01UpdateEvidence = Join-Path $lc01ProofRoot "registry-update.json"
        $lc01MoveEvidence = Join-Path $lc01ProofRoot "registry-move-reopen.json"
        $lc01VerifyEvidence = Join-Path $lc01ProofRoot "registry-verify-reopen.json"
        $lc01LogRoot = Join-Path $ArtifactRoot "logs\$currentConfiguration\lc01"

        Invoke-RenegadeLoggedCommand `
            -FilePath $packagedAssetRegistryProof `
            -ArgumentList @("init", $lc01WorkingRoot, $lc01InitEvidence) `
            -WorkingDirectory $packageRoot `
            -LogPath (Join-Path $lc01LogRoot "01-init.log")

        $sourcePath = Join-Path $lc01WorkingRoot "Content\Source\source.asset"
        [System.IO.File]::WriteAllText(
            $sourcePath,
            "lc01 source revision two`n",
            [System.Text.UTF8Encoding]::new($false)
        )
        Invoke-RenegadeLoggedCommand `
            -FilePath $packagedAssetRegistryProof `
            -ArgumentList @("update", $lc01WorkingRoot, $lc01UpdateEvidence) `
            -WorkingDirectory $packageRoot `
            -LogPath (Join-Path $lc01LogRoot "02-update.log")

        $movedDirectory = Join-Path $lc01WorkingRoot "Content\Source\Moved"
        New-Item -ItemType Directory -Path $movedDirectory -Force | Out-Null
        Move-Item -Path $sourcePath `
            -Destination (Join-Path $movedDirectory "source.asset") -Force
        Invoke-RenegadeLoggedCommand `
            -FilePath $packagedAssetRegistryProof `
            -ArgumentList @("move-reopen", $lc01WorkingRoot, $lc01MoveEvidence) `
            -WorkingDirectory $packageRoot `
            -LogPath (Join-Path $lc01LogRoot "03-move-reopen.log")
        Invoke-RenegadeLoggedCommand `
            -FilePath $packagedAssetRegistryProof `
            -ArgumentList @("verify-reopen", $lc01WorkingRoot, $lc01VerifyEvidence) `
            -WorkingDirectory $packageRoot `
            -LogPath (Join-Path $lc01LogRoot "04-verify-reopen.log")

        $lc01MoveRecord = Get-RenegadeFileRecord -Path $lc01MoveEvidence
        $lc01VerifyRecord = Get-RenegadeFileRecord -Path $lc01VerifyEvidence
        if ($lc01MoveRecord.sha256 -ne $lc01VerifyRecord.sha256 -or
            $lc01MoveRecord.bytes -ne $lc01VerifyRecord.bytes) {
            throw "LC01 Gate 5 reopen registry evidence was not byte-identical."
        }
        $lc01FixtureFilesAfter = & $getProofFileRecords -Root $lc01FixtureRoot
        if (($lc01FixtureFilesBefore | ConvertTo-Json -Depth 4 -Compress) -ne
            ($lc01FixtureFilesAfter | ConvertTo-Json -Depth 4 -Compress)) {
            throw "LC01 Gate 5 modified the immutable packaged fixture."
        }
        Write-Host (
            "LC01_GATE5_REGISTRY_SHA256={0} BYTES={1}" -f
                $lc01VerifyRecord.sha256,
                $lc01VerifyRecord.bytes
        )
        $assetRegistryProofRecord = [ordered]@{
            status = "PASS"
            processRuns = 4
            executable = Get-RenegadeFileRecord -Path $packagedAssetRegistryProof
            finalRegistry = $lc01VerifyRecord
            packagedFixtureFileCount = $lc01FixtureFilesBefore.Count
            packagedFixtureFiles = $lc01FixtureFilesBefore
        }

        # Test Level launches the real Runtime as a child process. Keep the
        # Runtime payload isolated under the Studio package so Studio can find
        # it without changing Runtime's own working-directory/content contract.
        $studioRuntimeRoot = Join-Path $packageRoot "Runtime"
        New-Item -ItemType Directory -Path $studioRuntimeRoot -Force | Out-Null
        Copy-Item -Path $runtimeExecutable -Destination $studioRuntimeRoot -Force
        Copy-Item -Path $runtimeDxCompiler -Destination $studioRuntimeRoot -Force
        Copy-Item `
            -Path (Join-Path $runtimeDirectory "Content") `
            -Destination (Join-Path $studioRuntimeRoot "Content") `
            -Recurse `
            -Force

        if ($AlphaCanopyArchive) {
            python (Join-Path $PSScriptRoot 'Stage-AlphaCanopy.py') --archive $AlphaCanopyArchive --package $packageRoot
            if ($LASTEXITCODE -ne 0) { throw 'Could not stage Canopy Village.' }
        }
        if ($AlphaArcadeSourceRoot) {
            & (Join-Path $PSScriptRoot 'Stage-AlphaArcadeExamples.ps1') `
                -SourceRoot $AlphaArcadeSourceRoot -PackageRoot $packageRoot
        }
        if ($AlphaVehicleTemplates) {
            $vehicleSource = (Resolve-Path -LiteralPath $AlphaVehicleTemplates).Path
            $vehicleDestination = [IO.Path]::GetFullPath((Join-Path $packageRoot "Content/Vehicles"))
            Push-Location $studioDirectory
            try {
                & .\RenegadeAlphaExampleAuthor.exe vehicles $vehicleSource $vehicleDestination
                if ($LASTEXITCODE -ne 0) { throw 'Could not stage the vehicle prefabs.' }
            } finally { Pop-Location }
        }
        if ($AlphaMoonlitModels) {
            python (Join-Path $PSScriptRoot 'Stage-AlphaMoonlitModels.py') --source $AlphaMoonlitModels --package $packageRoot --blender $AlphaMoonlitBlender
            if ($LASTEXITCODE -ne 0) { throw 'Could not stage Moonlit Ruins models.' }
        }
        if ($AlphaDocksProject -and -not $AlphaDocksArchive) { throw 'The harbour project requires -AlphaDocksArchive.' }
        if ($AlphaDocksArchive) {
            $docksArgs = @("--archive", $AlphaDocksArchive, "--package", $packageRoot, "--blender", $AlphaDocksBlender)
            if ($AlphaDocksProject) { $docksArgs += @("--harbour-project", $AlphaDocksProject) }
            python (Join-Path $PSScriptRoot 'Stage-AlphaDocks.py') @docksArgs
            if ($LASTEXITCODE -ne 0) { throw 'Could not stage Medieval Docks.' }
        }
        if ($AlphaKestrelRoot) {
            python (Join-Path $PSScriptRoot 'Stage-AlphaKestrel.py') --source $AlphaKestrelRoot --package $packageRoot
            if ($LASTEXITCODE -ne 0) { throw 'Could not stage Kestrel Station.' }
        }
        if ($AlphaCanopyArchive -or $AlphaKestrelRoot -or $AlphaMoonlitProject) {
            $authorArgs = @("--package", $packageRoot, "--author", (Join-Path $studioDirectory "RenegadeAlphaExampleAuthor.exe"))
            if ($AlphaCanopyArchive) { $authorArgs += "--canopy" }
            if ($AlphaKestrelRoot) { $authorArgs += "--kestrel" }
            if ($AlphaMoonlitProject) { $authorArgs += @("--moonlit", $AlphaMoonlitProject) }
            python (Join-Path $PSScriptRoot 'Stage-AlphaExampleLevels.py') @authorArgs
            if ($LASTEXITCODE -ne 0) { throw 'Playable example level staging failed.' }
        }
        if ($AlphaUiSources) {
            python (Join-Path $PSScriptRoot 'Stage-AlphaUiPacks.py') --sources $AlphaUiSources --package $packageRoot
            if ($LASTEXITCODE -ne 0) { throw 'Could not stage the internal alpha UI packs.' }
        }
        $packageArchive = Join-Path $ArtifactRoot "RenegadeStudio-$currentConfiguration.zip"
        if (Test-Path $packageArchive -PathType Leaf) {
            Remove-Item -Path $packageArchive -Force
        }
        Compress-Archive -Path (Join-Path $packageRoot "*") -DestinationPath $packageArchive

        $runtimePackageRoot = Join-Path $ArtifactRoot "packages\RenegadeRuntime-$currentConfiguration"
        New-Item -ItemType Directory -Path $runtimePackageRoot -Force | Out-Null
        Copy-Item -Path $runtimeExecutable -Destination $runtimePackageRoot -Force
        Copy-Item -Path $runtimeDxCompiler -Destination $runtimePackageRoot -Force
        Copy-Item `
            -Path (Join-Path $runtimeDirectory "Content") `
            -Destination (Join-Path $runtimePackageRoot "Content") `
            -Recurse `
            -Force
        Copy-Item `
            -Path (Join-Path $repositoryRoot "Runtime\package\*") `
            -Destination $runtimePackageRoot `
            -Force

        $runtimePackageArchive = Join-Path $ArtifactRoot "RenegadeRuntime-$currentConfiguration.zip"
        if (Test-Path $runtimePackageArchive -PathType Leaf) {
            Remove-Item -Path $runtimePackageArchive -Force
        }
        Compress-Archive `
            -Path (Join-Path $runtimePackageRoot "*") `
            -DestinationPath $runtimePackageArchive

        $result.outputs += [ordered]@{
            configuration = $currentConfiguration
            studio = Get-RenegadeFileRecord -Path $studioExecutable
            dxcompiler = Get-RenegadeFileRecord -Path $dxCompiler
            fixtureScene = Get-RenegadeFileRecord -Path $fixtureScene
            studioPackage = Get-RenegadeFileRecord -Path $packageArchive
            runtime = Get-RenegadeFileRecord -Path $runtimeExecutable
            runtimeDxcompiler = Get-RenegadeFileRecord -Path $runtimeDxCompiler
            runtimeFixtureScene = Get-RenegadeFileRecord -Path $runtimeFixtureScene
            runtimePackage = Get-RenegadeFileRecord -Path $runtimePackageArchive
            bridgeTests = "PASS"
            dependencyProof = $dependencyProofRecord
            assetRegistryProof = $assetRegistryProofRecord
        }
    }

    $stopwatch.Stop()
    $result.status = "PASS"
    $result.completedUtc = (Get-Date).ToUniversalTime().ToString("o")
    $result.durationSeconds = [Math]::Round($stopwatch.Elapsed.TotalSeconds, 3)
    $result | ConvertTo-Json -Depth 8 | Set-Content -Path $resultPath -Encoding UTF8

    Write-Host ""
    Write-Host "Renegade Studio increment completed successfully."
    Write-Host "Evidence: $resultPath"
}
catch {
    $stopwatch.Stop()
    $result.status = "FAIL"
    $result.completedUtc = (Get-Date).ToUniversalTime().ToString("o")
    $result.durationSeconds = [Math]::Round($stopwatch.Elapsed.TotalSeconds, 3)
    $result.error = $_.Exception.Message
    $result | ConvertTo-Json -Depth 8 | Set-Content -Path $resultPath -Encoding UTF8
    throw
}
