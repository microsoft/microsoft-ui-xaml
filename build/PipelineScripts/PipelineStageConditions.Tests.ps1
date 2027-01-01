# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

Set-StrictMode -Version 2.0
$ErrorActionPreference = 'Stop'

function Get-TemplateTopLevelCondition
{
    param(
        [Parameter(Mandatory)]
        [string]$TemplatePath,

        [Parameter(Mandatory)]
        [ValidateSet('stage', 'job')]
        [string]$Kind
    )

    $lines = Get-Content -LiteralPath $TemplatePath
    $inItem = $false

    for ($i = 0; $i -lt $lines.Count; $i++) {
        $line = $lines[$i]

        if ($line -match "^-\s+$Kind\s*:") {
            $inItem = $true
            continue
        }

        if (-not $inItem) {
            continue
        }

        if ($line -match '^\s{2}(jobs|steps|variables)\s*:') {
            break
        }

        if ($line -match '^\s{2}condition\s*:\s*(.*)$') {
            $value = $Matches[1].Trim()
            if ($value -ne '') {
                return $value
            }

            if (($i + 1) -lt $lines.Count) {
                return $lines[$i + 1].Trim()
            }
        }
    }

    throw "Could not find top-level $Kind condition in '$TemplatePath'."
}

function Expand-JoinTemplateExpression
{
    param(
        [Parameter(Mandatory)]
        [string]$Condition,

        [Parameter(Mandatory)]
        [object]$DependsOn
    )

    $pattern = "\$\{\{\s*join\('((?:''|[^'])*)',\s*parameters\.dependsOn\)\s*\}\}"
    return [regex]::Replace($Condition, $pattern, {
        param($match)
        $separator = $match.Groups[1].Value -replace "''", "'"
        if ($DependsOn -is [System.Array]) {
            return (@($DependsOn | ForEach-Object { [string]$_ }) -join $separator)
        }
        return [string]$DependsOn
    })
}

function ConvertTo-AzureExpressionTokens
{
    param(
        [Parameter(Mandatory)]
        [string]$Expression
    )

    $tokens = New-Object System.Collections.Generic.List[object]
    $i = 0
    $len = $Expression.Length

    while ($i -lt $len) {
        $ch = $Expression[$i]

        if ([char]::IsWhiteSpace($ch)) {
            $i++
            continue
        }

        if ($ch -in @('(', ')', ',', '[', ']')) {
            $tokens.Add([pscustomobject]@{ Type = [string]$ch; Value = [string]$ch })
            $i++
            continue
        }

        if ($ch -eq "'") {
            $i++
            $sb = New-Object System.Text.StringBuilder
            while ($i -lt $len) {
                if ($Expression[$i] -eq "'") {
                    if (($i + 1) -lt $len -and $Expression[$i + 1] -eq "'") {
                        [void]$sb.Append("'")
                        $i += 2
                        continue
                    }
                    $i++
                    break
                }
                [void]$sb.Append($Expression[$i])
                $i++
            }
            $tokens.Add([pscustomobject]@{ Type = 'String'; Value = $sb.ToString() })
            continue
        }

        if ($ch -match '[A-Za-z_]') {
            $start = $i
            while ($i -lt $len -and $Expression[$i] -match '[A-Za-z0-9_.]') {
                $i++
            }
            $tokens.Add([pscustomobject]@{ Type = 'Identifier'; Value = $Expression.Substring($start, $i - $start) })
            continue
        }

        throw "Unexpected character '$ch' at position $i in expression: $Expression"
    }

    return ,$tokens.ToArray()
}

function Get-TransitiveDependencies
{
    param(
        [Parameter(Mandatory)]
        [string]$NodeName,

        [Parameter(Mandatory)]
        [hashtable]$DependencyGraph
    )

    $visited = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
    $queue = New-Object System.Collections.Generic.Queue[string]

    if ($DependencyGraph.ContainsKey($NodeName)) {
        foreach ($dep in @($DependencyGraph[$NodeName])) {
            if ($visited.Add($dep)) {
                $queue.Enqueue($dep)
            }
        }
    }

    while ($queue.Count -gt 0) {
        $current = $queue.Dequeue()
        if ($DependencyGraph.ContainsKey($current)) {
            foreach ($dep in @($DependencyGraph[$current])) {
                if ($visited.Add($dep)) {
                    $queue.Enqueue($dep)
                }
            }
        }
    }

    return ,@($visited)
}

function Invoke-AzureConditionEvaluator
{
    param(
        [Parameter(Mandatory)]
        [string]$Expression,

        [hashtable]$Variables = @{},

        # Direct dependencies for dependencies.<Name>.result lookups.
        [string[]]$DirectDependencies = @(),

        # All upstream dependency results (direct + indirect for stages; intra-stage for jobs).
        [hashtable]$DependencyResults = @{},

        [string[]]$TransitiveDependencies = @(),

        [bool]$PipelineCanceled = $false
    )

    $tokens = ConvertTo-AzureExpressionTokens -Expression $Expression
    $state = [pscustomobject]@{
        Tokens = $tokens
        Index = 0
    }

    $parseExpr = $null
    $parseExpr = {
        if ($state.Index -ge $state.Tokens.Count) {
            throw "Unexpected end of expression: $Expression"
        }

        $tok = $state.Tokens[$state.Index]

        if ($tok.Type -eq 'String') {
            $state.Index++
            return $tok.Value
        }

        if ($tok.Type -ne 'Identifier') {
            throw "Unexpected token '$($tok.Value)' in expression: $Expression"
        }

        $ident = $tok.Value
        $state.Index++

        # Index expression: variables['name']
        if ($state.Index -lt $state.Tokens.Count -and $state.Tokens[$state.Index].Type -eq '[') {
            $state.Index++
            $key = & $parseExpr
            if ($state.Index -ge $state.Tokens.Count -or $state.Tokens[$state.Index].Type -ne ']') {
                throw "Expected ']' in expression: $Expression"
            }
            $state.Index++

            if ($ident -ieq 'variables') {
                if ($Variables.ContainsKey($key)) {
                    return [string]$Variables[$key]
                }
                return ''
            }

            throw "Unsupported indexed object '$ident' in expression: $Expression"
        }

        # Function call: fn(arg1, arg2, ...)
        if ($state.Index -lt $state.Tokens.Count -and $state.Tokens[$state.Index].Type -eq '(') {
            $state.Index++
            $argsList = New-Object System.Collections.Generic.List[object]

            if ($state.Index -lt $state.Tokens.Count -and $state.Tokens[$state.Index].Type -ne ')') {
                while ($true) {
                    $argsList.Add((& $parseExpr))
                    if ($state.Index -lt $state.Tokens.Count -and $state.Tokens[$state.Index].Type -eq ',') {
                        $state.Index++
                        continue
                    }
                    break
                }
            }

            if ($state.Index -ge $state.Tokens.Count -or $state.Tokens[$state.Index].Type -ne ')') {
                throw "Expected ')' after '$ident' in expression: $Expression"
            }
            $state.Index++

            switch ($ident.ToLowerInvariant()) {
                'and' {
                    foreach ($a in $argsList) {
                        if (-not [bool]$a) { return $false }
                    }
                    return $true
                }
                'or' {
                    foreach ($a in $argsList) {
                        if ([bool]$a) { return $true }
                    }
                    return $false
                }
                'not' {
                    return (-not [bool]$argsList[0])
                }
                'eq' {
                    $left = if ($null -eq $argsList[0]) { '' } else { [string]$argsList[0] }
                    $right = if ($null -eq $argsList[1]) { '' } else { [string]$argsList[1] }
                    return ($left -ieq $right)
                }
                'ne' {
                    $left = if ($null -eq $argsList[0]) { '' } else { [string]$argsList[0] }
                    $right = if ($null -eq $argsList[1]) { '' } else { [string]$argsList[1] }
                    return ($left -ine $right)
                }
                'in' {
                    $needle = $argsList[0]
                    if ($null -eq $needle) {
                        return $false
                    }
                    for ($k = 1; $k -lt $argsList.Count; $k++) {
                        if ([string]$needle -ieq [string]$argsList[$k]) {
                            return $true
                        }
                    }
                    return $false
                }
                'succeeded' {
                    if ($PipelineCanceled) {
                        return $false
                    }
                    $targets = if ($argsList.Count -gt 0) { @($argsList) } else { @($TransitiveDependencies) }
                    foreach ($dep in $targets) {
                        $res = if ($DependencyResults.ContainsKey($dep)) { $DependencyResults[$dep] } else { $null }
                        if ($res -notin @('Succeeded', 'SucceededWithIssues')) {
                            return $false
                        }
                    }
                    return $true
                }
                'failed' {
                    $targets = if ($argsList.Count -gt 0) { @($argsList) } else { @($TransitiveDependencies) }
                    foreach ($dep in $targets) {
                        $res = if ($DependencyResults.ContainsKey($dep)) { $DependencyResults[$dep] } else { $null }
                        if ($res -eq 'Failed') {
                            return $true
                        }
                    }
                    return $false
                }
                'canceled' {
                    if ($PipelineCanceled) {
                        return $true
                    }
                    foreach ($dep in @($TransitiveDependencies)) {
                        $res = if ($DependencyResults.ContainsKey($dep)) { $DependencyResults[$dep] } else { $null }
                        if ($res -eq 'Canceled') {
                            return $true
                        }
                    }
                    return $false
                }
                default {
                    throw "Unsupported function '$ident' in expression: $Expression"
                }
            }
        }

        # Dotted property: dependencies.<Stage>.result
        if ($ident -match '^dependencies\.([^.]+)\.result$') {
            $depName = $Matches[1]
            if ($DirectDependencies -notcontains $depName) {
                throw "Condition referenced non-direct dependency '$depName' (direct: $($DirectDependencies -join ', '))."
            }
            if ($DependencyResults.ContainsKey($depName)) {
                return $DependencyResults[$depName]
            }
            return $null
        }

        if ($ident -ieq 'true') { return $true }
        if ($ident -ieq 'false') { return $false }

        throw "Unsupported identifier '$ident' in expression: $Expression"
    }

    $result = & $parseExpr
    if ($state.Index -ne $state.Tokens.Count) {
        throw "Unexpected trailing token '$($state.Tokens[$state.Index].Value)' in expression: $Expression"
    }

    return [bool]$result
}

function Invoke-StageGraphSimulation
{
    param(
        [Parameter(Mandatory)]
        [string[]]$StageOrder,

        [Parameter(Mandatory)]
        [hashtable]$DependencyGraph,

        [Parameter(Mandatory)]
        [hashtable]$StageConditions,

        [hashtable]$Variables = @{},

        # Outcome each stage produces if its condition evaluates to $true (default: 'Succeeded').
        [hashtable]$OutcomeWhenRun = @{},

        # Pre-set outcomes for stages (e.g. simulating an unexpected skip or upstream failure).
        [hashtable]$ForcedOutcomes = @{},

        [bool]$PipelineCanceled = $false
    )

    $results = @{}

    foreach ($stage in $StageOrder) {
        if ($ForcedOutcomes.ContainsKey($stage)) {
            $results[$stage] = $ForcedOutcomes[$stage]
            continue
        }

        $directDeps = if ($DependencyGraph.ContainsKey($stage)) { @($DependencyGraph[$stage]) } else { @() }
        $transitiveDeps = Get-TransitiveDependencies -NodeName $stage -DependencyGraph $DependencyGraph

        $shouldRun = Invoke-AzureConditionEvaluator `
            -Expression $StageConditions[$stage] `
            -Variables $Variables `
            -DirectDependencies $directDeps `
            -TransitiveDependencies $transitiveDeps `
            -DependencyResults $results `
            -PipelineCanceled $PipelineCanceled

        if ($shouldRun) {
            $results[$stage] = if ($OutcomeWhenRun.ContainsKey($stage)) { $OutcomeWhenRun[$stage] } else { 'Succeeded' }
        }
        else {
            $results[$stage] = 'Skipped'
        }
    }

    return $results
}

Describe 'WinUI pipeline stage and job conditions' {
    BeforeEach {
        $script:repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
        $script:templatesDir = Join-Path $script:repoRoot 'build\AzurePipelinesTemplates'

        $script:buildCondition = Get-TemplateTopLevelCondition -TemplatePath (Join-Path $script:templatesDir 'WinUI-BuildWinUI-Stage.yml') -Kind 'stage'
        $script:buildScenarioAppsCondition = Get-TemplateTopLevelCondition -TemplatePath (Join-Path $script:templatesDir 'WinUI-BuildScenarioApps-Stage.yml') -Kind 'stage'
        $script:runTestsCondition = Get-TemplateTopLevelCondition -TemplatePath (Join-Path $script:templatesDir 'WinUI-RunTests-Stage.yml') -Kind 'stage'
        $script:runScenarioTestsCondition = Get-TemplateTopLevelCondition -TemplatePath (Join-Path $script:templatesDir 'WinUI-RunScenarioTests-Stage.yml') -Kind 'stage'
        $script:runStaticTestsCondition = Get-TemplateTopLevelCondition -TemplatePath (Join-Path $script:templatesDir 'WinUI-RunStaticTests-Stage.yml') -Kind 'stage'
        $script:packagingCondition = Get-TemplateTopLevelCondition -TemplatePath (Join-Path $script:templatesDir 'WinUI-Packaging-Stage.yml') -Kind 'stage'
        $script:localizationCondition = Get-TemplateTopLevelCondition -TemplatePath (Join-Path $script:templatesDir 'WinUI-Localization-Stage.yml') -Kind 'stage'
        $script:abandonRawCondition = Get-TemplateTopLevelCondition -TemplatePath (Join-Path $script:templatesDir 'WinUI-AbandonLiftedIxpValidationPullRequest-Stage.yml') -Kind 'stage'

        $script:createPayloadJobCondition = Get-TemplateTopLevelCondition -TemplatePath (Join-Path $script:templatesDir 'WinUI-CreateTestPayload-Job.yml') -Kind 'job'
        $script:scenarioUnitTestsJobCondition = Get-TemplateTopLevelCondition -TemplatePath (Join-Path $script:templatesDir 'WinUI-RunScenarioUnitTests-Job.yml') -Kind 'job'
        $script:staticTestsJobCondition = Get-TemplateTopLevelCondition -TemplatePath (Join-Path $script:templatesDir 'WinUI-RunStaticTests-Job.yml') -Kind 'job'
    }

    Context 'bare not(failed()) removal' {
        It 'leaves no bare condition: not(failed()) in any pipeline template' {
            $matches = @(
                Get-ChildItem -LiteralPath $script:templatesDir -Filter '*.yml' |
                    Select-String -Pattern '^\s*condition:\s*not\(failed\(\)\)\s*$'
            )
            $matches.Count | Should Be 0
        }
    }

    Context 'downstream build-artifact stages (RunTests, RunScenarioTests, RunStaticTests, Packaging, Localization)' {
        BeforeEach {
            $script:downstreamStageNames = @('RunTests', 'RunScenarioTests', 'RunStaticTests', 'Packaging', 'Localization')
            $script:downstreamGraph = @{
                ValidateGitHubPrContext = @()
                Build                   = @('ValidateGitHubPrContext')
                RunTests                = @('Build')
                RunScenarioTests        = @('Build')
                RunStaticTests          = @('Build')
                Packaging               = @('Build')
                Localization            = @('Build')
            }
            $script:downstreamOrder = @('ValidateGitHubPrContext', 'Build', 'RunTests', 'RunScenarioTests', 'RunStaticTests', 'Packaging', 'Localization')
            $script:downstreamConditions = @{
                ValidateGitHubPrContext = 'succeeded()'
                Build                   = $script:buildCondition
                RunTests                = $script:runTestsCondition
                RunScenarioTests        = $script:runScenarioTestsCondition
                RunStaticTests          = $script:runStaticTestsCondition
                Packaging               = $script:packagingCondition
                Localization            = $script:localizationCondition
            }
        }

        It 'runs all downstream stages when Build succeeds or succeeds with issues' {
            foreach ($buildOutcome in @('Succeeded', 'SucceededWithIssues')) {
                $results = Invoke-StageGraphSimulation `
                    -StageOrder $script:downstreamOrder `
                    -DependencyGraph $script:downstreamGraph `
                    -StageConditions $script:downstreamConditions `
                    -Variables @{ useBuildOutputFromBuildId = '' } `
                    -OutcomeWhenRun @{ Build = $buildOutcome }

                $results['Build'] | Should Be $buildOutcome
                foreach ($stage in $script:downstreamStageNames) {
                    $results[$stage] | Should Be 'Succeeded'
                }
            }
        }

        It 'skips all downstream stages when Build fails' {
            $results = Invoke-StageGraphSimulation `
                -StageOrder $script:downstreamOrder `
                -DependencyGraph $script:downstreamGraph `
                -StageConditions $script:downstreamConditions `
                -Variables @{ useBuildOutputFromBuildId = '' } `
                -OutcomeWhenRun @{ Build = 'Failed' }

            foreach ($stage in $script:downstreamStageNames) {
                $results[$stage] | Should Be 'Skipped'
            }
        }

        It 'skips all downstream stages when Build is canceled' {
            $results = Invoke-StageGraphSimulation `
                -StageOrder $script:downstreamOrder `
                -DependencyGraph $script:downstreamGraph `
                -StageConditions $script:downstreamConditions `
                -Variables @{ useBuildOutputFromBuildId = '' } `
                -OutcomeWhenRun @{ Build = 'Canceled' }

            foreach ($stage in $script:downstreamStageNames) {
                $results[$stage] | Should Be 'Skipped'
            }
        }

        It 'skips all downstream stages when Build is unexpectedly skipped (e.g. ValidateGitHubPrContext canceled or failed)' {
            foreach ($upstreamOutcome in @('Canceled', 'Failed')) {
                $results = Invoke-StageGraphSimulation `
                    -StageOrder $script:downstreamOrder `
                    -DependencyGraph $script:downstreamGraph `
                    -StageConditions $script:downstreamConditions `
                    -Variables @{ useBuildOutputFromBuildId = '' } `
                    -OutcomeWhenRun @{ ValidateGitHubPrContext = $upstreamOutcome }

                $results['Build'] | Should Be 'Skipped'
                foreach ($stage in $script:downstreamStageNames) {
                    $results[$stage] | Should Be 'Skipped'
                }
            }

            $unexpectedSkip = Invoke-StageGraphSimulation `
                -StageOrder $script:downstreamOrder `
                -DependencyGraph $script:downstreamGraph `
                -StageConditions $script:downstreamConditions `
                -Variables @{ useBuildOutputFromBuildId = '' } `
                -ForcedOutcomes @{ Build = 'Skipped' }

            foreach ($stage in $script:downstreamStageNames) {
                $unexpectedSkip[$stage] | Should Be 'Skipped'
            }
        }

        It 'runs all downstream stages when Build is intentionally skipped via useBuildOutputFromBuildId' {
            $results = Invoke-StageGraphSimulation `
                -StageOrder $script:downstreamOrder `
                -DependencyGraph $script:downstreamGraph `
                -StageConditions $script:downstreamConditions `
                -Variables @{ useBuildOutputFromBuildId = '168860154' }

            $results['Build'] | Should Be 'Skipped'
            foreach ($stage in $script:downstreamStageNames) {
                $results[$stage] | Should Be 'Succeeded'
            }
        }

        It 'runs RunScenarioTests via skipped BuildScenarioApps during Nightly/Official artifact reuse' {
            $nightlyOrder = @('Build', 'BuildScenarioApps', 'RunScenarioTests')
            $nightlyGraph = @{
                Build             = @()
                BuildScenarioApps = @('Build')
                RunScenarioTests  = @('BuildScenarioApps')
            }
            $nightlyConditions = @{
                Build             = $script:buildCondition
                BuildScenarioApps = $script:buildScenarioAppsCondition
                RunScenarioTests  = $script:runScenarioTestsCondition
            }

            $reuseResults = Invoke-StageGraphSimulation `
                -StageOrder $nightlyOrder `
                -DependencyGraph $nightlyGraph `
                -StageConditions $nightlyConditions `
                -Variables @{ useBuildOutputFromBuildId = '168860154' }

            $reuseResults['Build'] | Should Be 'Skipped'
            $reuseResults['BuildScenarioApps'] | Should Be 'Skipped'
            $reuseResults['RunScenarioTests'] | Should Be 'Succeeded'

            $canceledResults = Invoke-StageGraphSimulation `
                -StageOrder $nightlyOrder `
                -DependencyGraph $nightlyGraph `
                -StageConditions $nightlyConditions `
                -Variables @{ useBuildOutputFromBuildId = '' } `
                -OutcomeWhenRun @{ BuildScenarioApps = 'Canceled' }

            $canceledResults['RunScenarioTests'] | Should Be 'Skipped'
        }

        It 'skips all downstream stages even with useBuildOutputFromBuildId if an upstream gate failed or was canceled' {
            foreach ($gateOutcome in @('Failed', 'Canceled')) {
                $results = Invoke-StageGraphSimulation `
                    -StageOrder $script:downstreamOrder `
                    -DependencyGraph $script:downstreamGraph `
                    -StageConditions $script:downstreamConditions `
                    -Variables @{ useBuildOutputFromBuildId = '168860154' } `
                    -OutcomeWhenRun @{ ValidateGitHubPrContext = $gateOutcome }

                $results['Build'] | Should Be 'Skipped'
                foreach ($stage in $script:downstreamStageNames) {
                    $results[$stage] | Should Be 'Skipped'
                }
            }
        }
    }

    Context 'inner job templates (CreateTestPayload, ScenarioAppUnitTests, RunStaticTests)' {
        It 'runs each inner job when the stage enters and skips when canceled or an upstream job fails/skips' {
            foreach ($jobCondition in @(
                $script:createPayloadJobCondition,
                $script:scenarioUnitTestsJobCondition,
                $script:staticTestsJobCondition
            )) {
                (Invoke-AzureConditionEvaluator -Expression $jobCondition -TransitiveDependencies @() -DependencyResults @{}) | Should Be $true
                (Invoke-AzureConditionEvaluator -Expression $jobCondition -TransitiveDependencies @('UpstreamJob') -DependencyResults @{ UpstreamJob = 'Succeeded' }) | Should Be $true
                (Invoke-AzureConditionEvaluator -Expression $jobCondition -TransitiveDependencies @('UpstreamJob') -DependencyResults @{ UpstreamJob = 'SucceededWithIssues' }) | Should Be $true
                (Invoke-AzureConditionEvaluator -Expression $jobCondition -TransitiveDependencies @() -DependencyResults @{} -PipelineCanceled $true) | Should Be $false
                (Invoke-AzureConditionEvaluator -Expression $jobCondition -TransitiveDependencies @('UpstreamJob') -DependencyResults @{ UpstreamJob = 'Failed' }) | Should Be $false
                (Invoke-AzureConditionEvaluator -Expression $jobCondition -TransitiveDependencies @('UpstreamJob') -DependencyResults @{ UpstreamJob = 'Canceled' }) | Should Be $false
                (Invoke-AzureConditionEvaluator -Expression $jobCondition -TransitiveDependencies @('UpstreamJob') -DependencyResults @{ UpstreamJob = 'Skipped' }) | Should Be $false
            }
        }
    }

    Context 'transitive Build -> validation -> AbandonIxpValidationPR cleanup chain' {
        BeforeEach {
            $script:prOrder = @('Build', 'RunTests', 'RunScenarioTests', 'RunStaticTests', 'AbandonIxpValidationPR')
            $script:prDependsOn = @('RunTests', 'RunScenarioTests', 'RunStaticTests')
            $script:prGraph = @{
                Build                  = @()
                RunTests               = @('Build')
                RunScenarioTests       = @('Build')
                RunStaticTests         = @('Build')
                AbandonIxpValidationPR = $script:prDependsOn
            }
            $script:prConditions = @{
                Build                  = $script:buildCondition
                RunTests               = $script:runTestsCondition
                RunScenarioTests       = $script:runScenarioTestsCondition
                RunStaticTests         = $script:runStaticTestsCondition
                AbandonIxpValidationPR = Expand-JoinTemplateExpression -Condition $script:abandonRawCondition -DependsOn $script:prDependsOn
            }
            $script:ixpVarsNormal = @{
                'System.PullRequest.TargetBranch' = 'refs/heads/liftedixp_validation'
                'useBuildOutputFromBuildId'       = ''
            }
            $script:ixpVarsReuse = @{
                'System.PullRequest.TargetBranch' = 'refs/heads/liftedixp_validation'
                'useBuildOutputFromBuildId'       = '168860154'
            }
        }

        It 'abandons the validation PR on normal build success (including SucceededWithIssues on RunStaticTests)' {
            $results = Invoke-StageGraphSimulation `
                -StageOrder $script:prOrder `
                -DependencyGraph $script:prGraph `
                -StageConditions $script:prConditions `
                -Variables $script:ixpVarsNormal `
                -OutcomeWhenRun @{ RunStaticTests = 'SucceededWithIssues' }

            $results['Build'] | Should Be 'Succeeded'
            $results['AbandonIxpValidationPR'] | Should Be 'Succeeded'
        }

        It 'still abandons the validation PR during intentional useBuildOutputFromBuildId artifact reuse after all validation stages pass' {
            $results = Invoke-StageGraphSimulation `
                -StageOrder $script:prOrder `
                -DependencyGraph $script:prGraph `
                -StageConditions $script:prConditions `
                -Variables $script:ixpVarsReuse `
                -OutcomeWhenRun @{ RunStaticTests = 'SucceededWithIssues' }

            $results['Build'] | Should Be 'Skipped'
            $results['RunTests'] | Should Be 'Succeeded'
            $results['RunScenarioTests'] | Should Be 'Succeeded'
            $results['RunStaticTests'] | Should Be 'SucceededWithIssues'
            $results['AbandonIxpValidationPR'] | Should Be 'Succeeded'
        }

        It 'does NOT abandon the validation PR during artifact reuse when any required validation stage is skipped, manually skipped, failed, or canceled' {
            foreach ($badOutcome in @('Skipped', $null, 'Failed', 'Canceled')) {
                $results = Invoke-StageGraphSimulation `
                    -StageOrder $script:prOrder `
                    -DependencyGraph $script:prGraph `
                    -StageConditions $script:prConditions `
                    -Variables $script:ixpVarsReuse `
                    -ForcedOutcomes @{ RunTests = $badOutcome }

                $results['Build'] | Should Be 'Skipped'
                $results['AbandonIxpValidationPR'] | Should Be 'Skipped'
            }
        }

        It 'does NOT abandon the validation PR when Build fails, is canceled, or is unexpectedly skipped without reuse' {
            foreach ($buildOutcome in @('Failed', 'Canceled', 'Skipped')) {
                $results = Invoke-StageGraphSimulation `
                    -StageOrder $script:prOrder `
                    -DependencyGraph $script:prGraph `
                    -StageConditions $script:prConditions `
                    -Variables $script:ixpVarsNormal `
                    -ForcedOutcomes @{ Build = $buildOutcome }

                $results['RunTests'] | Should Be 'Skipped'
                $results['RunScenarioTests'] | Should Be 'Skipped'
                $results['RunStaticTests'] | Should Be 'Skipped'
                $results['AbandonIxpValidationPR'] | Should Be 'Skipped'
            }
        }

        It 'does NOT abandon non-validation target branches' {
            $results = Invoke-StageGraphSimulation `
                -StageOrder $script:prOrder `
                -DependencyGraph $script:prGraph `
                -StageConditions $script:prConditions `
                -Variables @{
                    'System.PullRequest.TargetBranch' = 'refs/heads/main'
                    'useBuildOutputFromBuildId'       = ''
                }

            $results['AbandonIxpValidationPR'] | Should Be 'Skipped'
        }

        It 'supports both QuickPR single-element dependsOn list and default scalar Packaging dependsOn' {
            $quickOrder = @('Build', 'RunTests', 'AbandonIxpValidationPR')
            $quickGraph = @{
                Build                  = @()
                RunTests               = @('Build')
                AbandonIxpValidationPR = @('RunTests')
            }
            $quickConditions = @{
                Build                  = $script:buildCondition
                RunTests               = $script:runTestsCondition
                AbandonIxpValidationPR = Expand-JoinTemplateExpression -Condition $script:abandonRawCondition -DependsOn @('RunTests')
            }

            $quickReuse = Invoke-StageGraphSimulation `
                -StageOrder $quickOrder `
                -DependencyGraph $quickGraph `
                -StageConditions $quickConditions `
                -Variables $script:ixpVarsReuse

            $quickReuse['Build'] | Should Be 'Skipped'
            $quickReuse['AbandonIxpValidationPR'] | Should Be 'Succeeded'

            $quickSkippedTest = Invoke-StageGraphSimulation `
                -StageOrder $quickOrder `
                -DependencyGraph $quickGraph `
                -StageConditions $quickConditions `
                -Variables $script:ixpVarsReuse `
                -ForcedOutcomes @{ RunTests = 'Skipped' }

            $quickSkippedTest['AbandonIxpValidationPR'] | Should Be 'Skipped'

            $defaultScalarCondition = Expand-JoinTemplateExpression -Condition $script:abandonRawCondition -DependsOn 'Packaging'
            $defaultScalarCondition | Should Match "in\(dependencies\.Packaging\.result, 'Succeeded', 'SucceededWithIssues'\)"
            (Invoke-AzureConditionEvaluator `
                -Expression $defaultScalarCondition `
                -Variables $script:ixpVarsReuse `
                -DirectDependencies @('Packaging') `
                -TransitiveDependencies @('Packaging', 'Build') `
                -DependencyResults @{ Build = 'Skipped'; Packaging = 'Succeeded' }) | Should Be $true
            (Invoke-AzureConditionEvaluator `
                -Expression $defaultScalarCondition `
                -Variables $script:ixpVarsReuse `
                -DirectDependencies @('Packaging') `
                -TransitiveDependencies @('Packaging', 'Build') `
                -DependencyResults @{ Build = 'Skipped'; Packaging = 'Skipped' }) | Should Be $false
        }
    }
}
