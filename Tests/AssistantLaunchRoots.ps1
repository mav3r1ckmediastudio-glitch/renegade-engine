param([Parameter(Mandatory=$true)][string]$Repo)
$ErrorActionPreference='Stop'
. (Join-Path $Repo 'Tools\assistant_presence\PortOwnership.ps1')
$fixture=Join-Path ([IO.Path]::GetTempPath()) ('Renegade assistant roots '+[guid]::NewGuid())
try {
 $checkout=Join-Path $fixture 'project'
 $external=Join-Path $fixture 'approved runtime'
 $bundled=Join-Path $checkout 'AssistantRuntime'
 $build=Join-Path $checkout 'BUILD'
 New-Item -ItemType Directory -Path $build,$external -Force | Out-Null
 $external | Set-Content -LiteralPath (Join-Path $build 'assistant-runtime-path.txt')
 if ((Get-RenegadeAssistantRuntime $checkout) -ne $bundled) {throw 'Extracted packages must use their own runtime.'}
 New-Item -ItemType File -Path (Join-Path $checkout '.git') | Out-Null
 if ((Get-RenegadeAssistantRuntime $checkout) -ne $external) {throw 'Worktree did not use its configured runtime.'}
 New-Item -ItemType Directory -Path $bundled | Out-Null
 if ((Get-RenegadeAssistantRuntime $checkout) -ne $bundled) {throw 'An installed runtime must take precedence.'}
} finally {
 if(Test-Path -LiteralPath $fixture){Remove-Item -LiteralPath $fixture -Recurse -Force}
}
