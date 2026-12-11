<#
.SYNOPSIS
    Provides the GitHub token for staging automation: a WinUI Gatekeeper App installation token, or, when no App is
    configured, the bot PAT in STAGING_GITHUB_PAT (the same pattern main's pipelines use with GITHUB_PAT).

.DESCRIPTION
    Signs an RS256 JWT with the App private key (PEM), exchanges it for an installation token scoped to
    microsoft/microsoft-ui-xaml, and either prints it or sets the ADO secret variable GATEKEEPER_TOKEN.
    Requires PowerShell 7 (.NET RSA.ImportFromPem).

.EXAMPLE
    ./Get-GatekeeperToken.ps1 -AppId $env:GATEKEEPER_APP_ID -PrivateKeyPem $env:GATEKEEPER_PRIVATE_KEY -SetPipelineVariable
#>
[CmdletBinding()]
param(
    [string] $AppId = '',
    [string] $PrivateKeyPem = '',
    [string] $FallbackToken = $env:STAGING_GITHUB_PAT,
    [string] $Owner = 'microsoft',
    [string] $Repo = 'microsoft-ui-xaml',
    [switch] $SetPipelineVariable
)

$ErrorActionPreference = 'Stop'

function ConvertTo-Base64Url([byte[]] $bytes) {
    [Convert]::ToBase64String($bytes).TrimEnd('=').Replace('+', '-').Replace('/', '_')
}

function New-AppJwt([string] $appId, [string] $pem) {
    $now = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
    $header = ConvertTo-Base64Url ([Text.Encoding]::UTF8.GetBytes('{"alg":"RS256","typ":"JWT"}'))
    $payloadJson = @{ iat = $now - 60; exp = $now + 540; iss = $appId } | ConvertTo-Json -Compress
    $payload = ConvertTo-Base64Url ([Text.Encoding]::UTF8.GetBytes($payloadJson))
    $rsa = [Security.Cryptography.RSA]::Create()
    try {
        $rsa.ImportFromPem($pem)
        $signature = $rsa.SignData([Text.Encoding]::ASCII.GetBytes("$header.$payload"),
            [Security.Cryptography.HashAlgorithmName]::SHA256,
            [Security.Cryptography.RSASignaturePadding]::Pkcs1)
    }
    finally {
        $rsa.Dispose()
    }
    "$header.$payload.$(ConvertTo-Base64Url $signature)"
}

function Test-Configured([string] $value) {
    $value -and $value -notlike '<*' -and $value -notlike '$(*'
}

if (-not (Test-Configured $AppId) -or -not (Test-Configured $PrivateKeyPem)) {
    if (-not (Test-Configured $FallbackToken)) {
        throw 'No GitHub credential: configure the Gatekeeper App (GATEKEEPER_APP_ID, GATEKEEPER_PRIVATE_KEY) or STAGING_GITHUB_PAT.'
    }
    Write-Host 'Gatekeeper App not configured; using STAGING_GITHUB_PAT.'
    if ($SetPipelineVariable) {
        Write-Host "##vso[task.setvariable variable=GATEKEEPER_TOKEN;issecret=true]$FallbackToken"
    }
    else {
        $FallbackToken
    }
    return
}

$jwt = New-AppJwt $AppId $PrivateKeyPem
$headers = @{ Authorization = "Bearer $jwt"; Accept = 'application/vnd.github+json'; 'X-GitHub-Api-Version' = '2022-11-28' }
$installation = Invoke-RestMethod -Uri "https://api.github.com/repos/$Owner/$Repo/installation" -Headers $headers
$token = (Invoke-RestMethod -Method Post -Uri "https://api.github.com/app/installations/$($installation.id)/access_tokens" -Headers $headers).token

if ($SetPipelineVariable) {
    Write-Host "##vso[task.setvariable variable=GATEKEEPER_TOKEN;issecret=true]$token"
}
else {
    $token
}
