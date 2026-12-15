<#
.SYNOPSIS
    Provides the GitHub token for staging automation, in order of preference:
    1. a WinUI Gatekeeper App installation token (GATEKEEPER_APP_ID + GATEKEEPER_PRIVATE_KEY);
    2. a bot PAT in STAGING_GITHUB_PAT;
    3. the GitHub service connection the pipeline checks out with: with `persistCredentials: true`, the agent stores
       the connection's OAuth token in the repository's git config, the same credential main's
       WinUI-SyncValidationBranch pushes with.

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
    [string] $RepositoryPath = $(if ($env:BUILD_SOURCESDIRECTORY) { $env:BUILD_SOURCESDIRECTORY } else { '.' }),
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

function Get-TokenFromExtraHeader([string] $header) {
    # "AUTHORIZATION: basic <base64(user:token)>" or "AUTHORIZATION: bearer <token>"
    if ($header -match '(?i)authorization:\s*bearer\s+(\S+)') { return $Matches[1] }
    if ($header -notmatch '(?i)authorization:\s*basic\s+(\S+)') { return '' }
    $pair = [Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($Matches[1]))
    $parts = $pair -split ':', 2
    $candidates = @($parts | Where-Object { $_ -match '^(gh[opsu]_|github_pat_)' })
    if ($candidates) { return $candidates[0] }
    # Fall back to the longest part; the other is a placeholder user such as x-access-token or pat.
    ($parts | Sort-Object Length -Descending | Select-Object -First 1)
}

function Get-ServiceConnectionToken([string] $path) {
    $headers = git -C $path config --get-regexp 'http\..*\.extraheader' 2>$null
    foreach ($line in @($headers)) {
        $value = ($line -split ' ', 2)[1]
        $token = Get-TokenFromExtraHeader $value
        if ($token) { return $token }
    }
    ''
}

if (-not (Test-Configured $AppId) -or -not (Test-Configured $PrivateKeyPem)) {
    if (Test-Configured $FallbackToken) {
        Write-Host 'Gatekeeper App not configured; using STAGING_GITHUB_PAT.'
    }
    else {
        $FallbackToken = Get-ServiceConnectionToken $RepositoryPath
        if (-not $FallbackToken) {
            throw ('No GitHub credential: configure the Gatekeeper App, STAGING_GITHUB_PAT, or check out with ' +
                   'persistCredentials: true on a GitHub service connection with write access.')
        }
        Write-Host 'Using the GitHub service connection credential from the checkout.'
    }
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
