# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

# Tests for CoverageEtwSession.ps1, the ETW session the coverage slice runner keeps open so the
# product's tracing-guarded code runs. Each case is its own Context so its mocks don't leak.

Describe 'Coverage ETW session' {
    . (Join-Path $PSScriptRoot 'CoverageEtwSession.ps1')

    $etl = Join-Path $TestDrive 'session.etl'
    $xamlGuid = '{531A35AB-63CE-4BCF-AA98-F88C7A89E455}'
    $muxcDebugGuid = '{AFE0AE07-66A7-55BB-12FF-01116BC08C1A}'

    Context 'start succeeds' {
        Mock Write-Host { }
        Mock Invoke-CoverageLogman { [pscustomobject]@{ ExitCode = 0; Output = '' } }

        It 'starts with the first provider at level 0xff and every keyword, then adds the other providers' {
            Start-CoverageEtwSession -SessionName 'Cov' -EtlPath $etl | Should Be $true

            Assert-MockCalled Invoke-CoverageLogman -Times 1 -Exactly -ParameterFilter {
                ($Arguments -join ' ') -eq "start Cov -p $xamlGuid 0xffffffffffffffff 0xff -o $etl -f bincirc -max 64 -ets"
            }
            Assert-MockCalled Invoke-CoverageLogman -Times 4 -Exactly -ParameterFilter {
                $Arguments[0] -eq 'update' -and ($Arguments[-3..-1] -join ' ') -eq '0xffffffffffffffff 0xff -ets'
            }
            Assert-MockCalled Invoke-CoverageLogman -Times 1 -Exactly -ParameterFilter {
                ($Arguments -join ' ') -eq "update Cov -p $muxcDebugGuid 0xffffffffffffffff 0xff -ets"
            }
        }
    }

    Context 'start fails' {
        Mock Write-Host { }
        Mock Invoke-CoverageLogman { [pscustomobject]@{ ExitCode = 5; Output = 'Access is denied.' } } -ParameterFilter { $Arguments[0] -eq 'start' }
        Mock Invoke-CoverageLogman { [pscustomobject]@{ ExitCode = 0; Output = '' } }

        It 'returns false with a warning and adds no providers' {
            Start-CoverageEtwSession -SessionName 'Cov' -EtlPath $etl | Should Be $false

            Assert-MockCalled Invoke-CoverageLogman -Times 0 -Exactly -ParameterFilter { $Arguments[0] -eq 'update' }
            Assert-MockCalled Write-Host -Times 1 -Exactly -ParameterFilter { "$Object" -like '##vso*warning*Access is denied.' }
        }
    }

    Context 'one provider cannot be added' {
        Mock Write-Host { }
        Mock Invoke-CoverageLogman { [pscustomobject]@{ ExitCode = 1; Output = 'bad provider' } } -ParameterFilter { $Arguments -contains $muxcDebugGuid }
        Mock Invoke-CoverageLogman { [pscustomobject]@{ ExitCode = 0; Output = '' } }

        It 'keeps the session running and warns about that provider' {
            Start-CoverageEtwSession -SessionName 'Cov' -EtlPath $etl | Should Be $true

            Assert-MockCalled Write-Host -Times 1 -Exactly -ParameterFilter { "$Object" -like "##vso*warning*$muxcDebugGuid*bad provider" }
        }
    }

    Context 'stop' {
        Mock Write-Host { }
        Mock Invoke-CoverageLogman { [pscustomobject]@{ ExitCode = 0; Output = '' } }

        It 'stops the session and deletes the trace file' {
            Set-Content -LiteralPath $etl -Value 'trace'

            Stop-CoverageEtwSession -SessionName 'Cov' -EtlPath $etl

            Assert-MockCalled Invoke-CoverageLogman -Times 1 -Exactly -ParameterFilter { ($Arguments -join ' ') -eq 'stop Cov -ets' }
            Test-Path -LiteralPath $etl | Should Be $false
        }
    }

    Context 'real logman session' {
        $isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
            [Security.Principal.WindowsBuiltInRole]::Administrator)

        It 'enables every provider and removes the session and trace file again (needs elevation)' -Skip:(-not $isAdmin) {
            $name = "WinUICoverageEtwTest-$PID"
            $realEtl = Join-Path $TestDrive 'real.etl'
            try
            {
                Start-CoverageEtwSession -SessionName $name -EtlPath $realEtl | Should Be $true
                $query = (& logman.exe query $name -ets) -join "`n"
                foreach ($provider in $script:CoverageEtwProviders)
                {
                    $query | Should Match ([regex]::Escape($provider.Guid))
                }
                $query | Should Match 'Level:\s+255'
            }
            finally
            {
                Stop-CoverageEtwSession -SessionName $name -EtlPath $realEtl
            }
            & logman.exe query $name -ets | Out-Null
            $LASTEXITCODE | Should Not Be 0
            Test-Path -LiteralPath $realEtl | Should Be $false
        }
    }
}
