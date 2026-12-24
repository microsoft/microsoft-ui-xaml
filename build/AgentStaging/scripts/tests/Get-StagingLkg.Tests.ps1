$here = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path (Split-Path -Parent $here) 'Get-StagingLkg.ps1')

Describe 'Get-StagingLkg' {
    It 'maps staging architectures to build artifacts' {
        Get-ArtifactName 'x64fre' | Should Be 'drop_amd64fre'
        Get-ArtifactName 'arm64fre' | Should Be 'drop_arm64fre'
    }

    It 'rejects architectures that staging does not build' {
        { Get-ArtifactName 'x86chk' } | Should Throw
    }

    It 'prefers the recorded run id' {
        $builds = @(
            [pscustomobject]@{ id = 1; sourceVersion = 'abc'; result = 'succeeded'; finishTime = '2026-12-10T01:00:00Z' },
            [pscustomobject]@{ id = 2; sourceVersion = 'abc'; result = 'succeeded'; finishTime = '2026-12-10T02:00:00Z' })
        (Select-LkgBuild $builds 'abc' '1').id | Should Be 1
    }

    It 'otherwise picks the newest successful run of the LKG commit' {
        $builds = @(
            [pscustomobject]@{ id = 1; sourceVersion = 'abc'; result = 'succeeded'; finishTime = '2026-12-10T01:00:00Z' },
            [pscustomobject]@{ id = 2; sourceVersion = 'abc'; result = 'failed'; finishTime = '2026-12-10T03:00:00Z' },
            [pscustomobject]@{ id = 3; sourceVersion = 'abc'; result = 'succeeded'; finishTime = '2026-12-10T02:00:00Z' },
            [pscustomobject]@{ id = 4; sourceVersion = 'def'; result = 'succeeded'; finishTime = '2026-12-10T04:00:00Z' })
        (Select-LkgBuild $builds 'abc').id | Should Be 3
    }

    It 'reads the agentstaging LKG record' {
        $lkg = ConvertFrom-LkgJson '{"sha":"abc","runId":"42","tag":"staging-lkg/20261210-0100"}'
        $lkg.sha | Should Be 'abc'
        $lkg.runId | Should Be '42'
    }
}
