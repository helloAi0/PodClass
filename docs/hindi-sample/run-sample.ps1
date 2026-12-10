# Makes the fixed 5-lesson Hindi sample (Windows). Usage:
#   .\run-sample.ps1 -Cli ..\..\backend\build\Release\podclass-cli.exe -EnvFile ..\..\backend\.env
param([Parameter(Mandatory)][string]$Cli, [Parameter(Mandatory)][string]$EnvFile, [string]$Out = "sample-out")
New-Item -ItemType Directory -Force $Out | Out-Null
foreach ($f in Get-ChildItem "$PSScriptRoot\notes\*.txt") {
  $n = $f.BaseName
  & $Cli --env-file $EnvFile lesson $f.FullName --language hi --level school --json --audio "$Out\$n" | Out-File -Encoding utf8 "$Out\$n.json"
  Write-Host "made $n"
}
