# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.
#
# Build-FunctionCoverage.ps1 - Function-level coverage from the raw merged Cobertura
# (`dotnet-coverage merge -f cobertura`, before Repair-CodeCoverage.ps1's file-level dedup).
#
# RULES (see CoverageTools.cs, FunctionCoverage.Build):
#   * Only source files tracked in git (same file filter as Repair-CodeCoverage.ps1).
#   * Lambdas are dropped (function name contains "<lambda"), as the ES IsProduct filter does.
#   * The merge engine repeats a method once per contributing input; copies of the same
#     (DLL, file, function) are merged when their lines overlap, keeping the max hits per line.
#     Copies with disjoint lines are overloads (signatures are empty) and stay separate.
#   * Template instantiations are merged into one function per definition (same file, same name
#     without template arguments, overlapping lines). A line is covered if any instantiation hit
#     it; the report keeps "x / y instantiations hit" and the instantiation list as a drill-down.
#   * A function is covered when at least one of its lines was hit.
#
# OUTPUT (under -OutputDir)
#   function-coverage.csv             One row per function (merged templates).
#   function-instantiations.csv       Every instantiation of every template function.
#   function-coverage-summary.json    One row per DLL.
#   <ReportName>.html                 Self-contained page: per-DLL summary, folder / file /
#                                     function tree with instantiation drill-down and filters.
# With -UploadDir, also <UploadDir>\<Module>.cobertura.xml per DLL: the filtered, corrected file
# lines from -CorrectedDir (Repair-CodeCoverage.ps1's output) plus <methods> for that DLL's
# functions, with repo-relative '/' paths, no <sources> element and the lowercase DLL file name as
# the package name - the file uploaded to the Windows Code Coverage service.
#
# EXPERIMENTAL QUALITY.

[CmdletBinding()]
param(
    # Raw merged Cobertura (with <methods>), e.g. Merge-CodeCoverage.ps1's merged.raw.cobertura.xml.
    [Parameter(Mandatory = $true)]
    [string]$InputCobertura,

    # Where the reports go (usually the same folder as Repair-CodeCoverage.ps1's -OutputDir).
    [Parameter(Mandatory = $true)]
    [string]$OutputDir,

    # Same as Repair-CodeCoverage.ps1 -TrackedFilesList.
    [string]$TrackedFilesList = '',

    # Repair-CodeCoverage.ps1's -OutputDir (holds <Module>\corrected.cobertura.xml); required with -UploadDir.
    [string]$CorrectedDir = '',

    # When set, writes the per-DLL Cobertura files to upload here.
    [string]$UploadDir = '',

    # Title and file name (without .html) of the HTML report.
    [string]$ReportName = "Function coverage ($(Get-Date -Format 'yyyy-MM-dd'))",

    [string]$SourcesRootPattern = '^[A-Za-z]:[\\/]+(__w|a|_work)[\\/]+\d+[\\/]+s[\\/]+'
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'CoverageTools.ps1')

if (-not (Test-Path $InputCobertura)) { throw "Input Cobertura file not found: $InputCobertura" }
if ($UploadDir -and -not $CorrectedDir) { throw "-UploadDir needs -CorrectedDir (Repair-CodeCoverage.ps1's output folder)." }
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null

$trackedFiles = $null
if ($TrackedFilesList) {
    $trackedFiles = [System.IO.File]::ReadAllLines($TrackedFilesList, [System.Text.Encoding]::UTF8)
}
$fileFilter = [WinUICoverage.CoverageFileFilter]::new($trackedFiles, $SourcesRootPattern)

Write-Host "Building function coverage from $InputCobertura ..."
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$result = [WinUICoverage.FunctionCoverage]::Build($InputCobertura, $fileFilter, $true)
Write-Host ("Built {0:N0} functions in {1:N1}s." -f $result.Functions.Count, $sw.Elapsed.TotalSeconds)

[WinUICoverage.FunctionCoverage]::WriteFunctionCsv($result, (Join-Path $OutputDir 'function-coverage.csv'))
[WinUICoverage.FunctionCoverage]::WriteInstantiationCsv($result, (Join-Path $OutputDir 'function-instantiations.csv'))
$summaryJson = [WinUICoverage.FunctionCoverage]::SummaryJson($result)
[System.IO.File]::WriteAllText((Join-Path $OutputDir 'function-coverage-summary.json'), $summaryJson, (New-Object System.Text.UTF8Encoding($false)))

$template = @'
<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>__TITLE__</title>
<style>
body{font-family:Segoe UI,Arial,sans-serif;margin:16px;color:#222}
h1{font-size:20px;margin:0 0 4px} .sub{color:#666;font-size:12px;margin-bottom:12px;max-width:1200px}
table.sum{border-collapse:collapse;margin-bottom:12px} table.sum td,table.sum th{border:1px solid #ddd;padding:4px 10px;font-size:13px;text-align:right}
table.sum th{background:#f3f3f3} table.sum td:first-child{text-align:left}
.bar{display:inline-block;width:90px;height:9px;background:#e57373;vertical-align:middle;margin-right:6px}
.bar i{display:block;height:100%;background:#66bb6a}
.ctl{margin:8px 0;font-size:13px} .ctl input[type=text]{width:360px;padding:3px}
.row{display:flex;align-items:center;font-size:13px;padding:1px 0;white-space:nowrap}
.row:hover{background:#f5f9ff} .tw{width:14px;cursor:pointer;color:#555;user-select:none;flex:none}
.nm{flex:1;overflow:hidden;text-overflow:ellipsis} .num{width:150px;text-align:right;font-variant-numeric:tabular-nums;flex:none}
.pct{width:150px;flex:none} .fn{font-family:Consolas,monospace;font-size:12px} .unc{color:#c62828} .cov{color:#2e7d32}
.inst{font-family:Consolas,monospace;font-size:11px;color:#555} .hdr{font-weight:600;border-bottom:1px solid #ccc;margin-top:6px}
.tag{font-size:11px;color:#6a1b9a;margin-left:6px}
</style></head><body>
<h1>__TITLE__</h1>
<div class="sub">Only source files tracked in git (build output, NuGet packages and files outside the repo are excluded). Lambdas are dropped. Template instantiations are merged into one function per definition (same file, same name without template arguments, overlapping lines); a line counts as covered if any instantiation hit it - expand a template function to see its instantiations. Duplicate method entries from the merge are combined; overloads stay separate. A function is covered if any of its lines was hit.</div>
<table class="sum" id="sum"></table>
<div class="ctl">DLL: <select id="mod"></select>
 &nbsp;Filter: <input type="text" id="q" placeholder="path or function name (case-insensitive)">
 &nbsp;<label><input type="checkbox" id="unc"> uncovered functions only</label>
 &nbsp;<label><input type="checkbox" id="part"> partially covered templates only</label>
 &nbsp;<button id="exp">Expand folders</button> <button id="col">Collapse</button></div>
<div class="row hdr"><span class="tw"></span><span class="nm">Folder / file / function</span><span class="num">Covered / functions</span><span class="pct">Function coverage</span><span class="num">Lines (in functions)</span></div>
<div id="tree"></div>
<script>
const SUMMARY=__SUMMARY__; const DATA=__DATA__;
const $=id=>document.getElementById(id);
function pct(c,t){return t?(100*c/t):0}
function bar(c,t){const p=pct(c,t);return `<span class="bar"><i style="width:${p.toFixed(1)}%"></i></span>${p.toFixed(2)}%`}
$('sum').innerHTML='<tr><th>DLL</th><th>Functions</th><th>Covered</th><th>Function coverage</th><th>Template functions</th><th>Partially covered templates</th><th>Instantiations hit</th><th>Files</th><th>Lambdas dropped</th><th>Method entries in excluded files</th></tr>'+
 SUMMARY.map(s=>`<tr><td>${s.Module}</td><td>${s.Functions.toLocaleString()}</td><td>${s.CoveredFunctions.toLocaleString()}</td><td>${bar(s.CoveredFunctions,s.Functions)}</td><td>${s.TemplateFunctions.toLocaleString()}</td><td>${s.PartiallyCoveredTemplates.toLocaleString()}</td><td>${s.InstantiationsHit.toLocaleString()} / ${s.Instantiations.toLocaleString()}</td><td>${s.FilesWithFunctions.toLocaleString()}</td><td>${s.ExcludedLambdaFunctions.toLocaleString()}</td><td>${s.ExcludedMethodEntriesByFileRule.toLocaleString()}</td></tr>`).join('');
Object.keys(DATA).forEach(m=>{const o=document.createElement('option');o.textContent=m;$('mod').appendChild(o)});
let open=new Set();
const instHit=f=>f[5].reduce((a,x)=>a+x[1],0);
function build(){
  const q=$('q').value.toLowerCase(), unc=$('unc').checked, part=$('part').checked, root={k:{},f:[],c:0,t:0,lc:0,lt:0};
  for(const [path,fns] of (DATA[$('mod').value]||[])){
    const pm=path.toLowerCase().includes(q);
    let list=fns.filter(f=>(pm||f[0].toLowerCase().includes(q))&&(!unc||f[3]==0)&&(!part||(f[5].length>1&&instHit(f)>0&&instHit(f)<f[5].length)));
    if(!list.length) continue;
    const parts=path.split('/'); let n=root; const chain=[root];
    for(let i=0;i<parts.length-1;i++){n=n.k[parts[i]]||(n.k[parts[i]]={k:{},f:[],c:0,t:0,lc:0,lt:0,p:parts.slice(0,i+1).join('/')});chain.push(n)}
    let c=0,lc=0,lt=0; list.forEach(f=>{if(f[3]>0)c++;lc+=f[3];lt+=f[4]});
    n.f.push({path,name:parts[parts.length-1],fns:list,c,t:list.length,lc,lt});
    chain.forEach(x=>{x.c+=c;x.t+=list.length;x.lc+=lc;x.lt+=lt});
  }
  return root;
}
function render(){
  const root=build(), out=[];
  const walk=(n,d)=>{
    Object.keys(n.k).sort((a,b)=>a.localeCompare(b)).forEach(k=>{const x=n.k[k],o=open.has('d:'+x.p);
      out.push(row(d,o?'\u25BE':'\u25B8','d:'+x.p,`<b>${esc(k)}/</b>`,x.c,x.t,x.lc,x.lt)); if(o) walk(x,d+1)});
    n.f.sort((a,b)=>a.name.localeCompare(b.name)).forEach(f=>{const o=open.has('f:'+f.path);
      out.push(row(d,o?'\u25BE':'\u25B8','f:'+f.path,esc(f.name),f.c,f.t,f.lc,f.lt));
      if(o) f.fns.forEach((fn,i)=>{const id='i:'+f.path+':'+i, io=open.has(id), ni=fn[5].length, nh=instHit(fn);
        const tag=ni?`<span class="tag">template: ${nh}/${ni} instantiations hit</span>`:'';
        out.push(`<div class="row" style="padding-left:${(d+1)*16}px"><span class="tw" data-id="${ni?id:''}">${ni?(io?'\u25BE':'\u25B8'):''}</span><span class="nm fn ${fn[3]>0?'cov':'unc'}" title="${esc(fn[0])}">${fn[3]>0?'\u2714':'\u2718'} ${esc(fn[0])} <span style="color:#888">(lines ${fn[1]}-${fn[2]})</span>${tag}</span><span class="num"></span><span class="pct"></span><span class="num">${fn[3]} / ${fn[4]}</span></div>`);
        if(io) fn[5].forEach(x=>out.push(`<div class="row" style="padding-left:${(d+2)*16+14}px"><span class="nm inst ${x[1]?'cov':'unc'}" title="${esc(x[0])}">${x[1]?'\u2714':'\u2718'} ${esc(x[0])}</span></div>`));
      })});
  };
  out.push(row(0,'','',`<b>All files</b>`,root.c,root.t,root.lc,root.lt)); walk(root,0);
  $('tree').innerHTML=out.join('');
}
function row(d,tw,id,label,c,t,lc,lt){return `<div class="row" style="padding-left:${d*16}px"><span class="tw" data-id="${esc(id)}">${tw}</span><span class="nm">${label}</span><span class="num">${c.toLocaleString()} / ${t.toLocaleString()}</span><span class="pct">${bar(c,t)}</span><span class="num">${lc.toLocaleString()} / ${lt.toLocaleString()}</span></div>`}
function esc(s){return String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
$('tree').addEventListener('click',e=>{const id=e.target.dataset&&e.target.dataset.id;if(!id)return;open.has(id)?open.delete(id):open.add(id);render()});
let tmr; $('q').addEventListener('input',()=>{clearTimeout(tmr);tmr=setTimeout(render,250)});
['mod','unc','part'].forEach(i=>$(i).addEventListener('change',()=>{open.clear();render()}));
$('exp').onclick=()=>{const r=build();const w=n=>Object.values(n.k).forEach(x=>{open.add('d:'+x.p);w(x)});w(r);render()};
$('col').onclick=()=>{open.clear();render()};
render();
</script></body></html>
'@

$title = [System.Net.WebUtility]::HtmlEncode($ReportName)
$html = $template.Replace('__TITLE__', $title).Replace('__SUMMARY__', $summaryJson).Replace('__DATA__', [WinUICoverage.FunctionCoverage]::ReportDataJson($result))
$htmlPath = Join-Path $OutputDir (($ReportName -replace '[\\/:*?"<>|]', '_') + '.html')
[System.IO.File]::WriteAllText($htmlPath, $html, (New-Object System.Text.UTF8Encoding($false)))
Write-Host ("Wrote function coverage report ({0:N1} MB): {1}" -f ((Get-Item $htmlPath).Length / 1MB), $htmlPath)

Write-Host "`n=== Function coverage (only files tracked in git; lambdas dropped; template instantiations merged) ==="
foreach ($s in ($summaryJson | ConvertFrom-Json)) {
    Write-Host ("  {0,-32} {1,6:N2}%  ({2:N0} / {3:N0} functions; {4:N0} template functions, {5:N0} partially covered; {6:N0} lambdas dropped)" -f `
        $s.Module, $s.FunctionCoverage, $s.CoveredFunctions, $s.Functions, $s.TemplateFunctions, $s.PartiallyCoveredTemplates, $s.ExcludedLambdaFunctions)
}

if ($UploadDir) {
    New-Item -ItemType Directory -Force -Path $UploadDir | Out-Null
    foreach ($module in $result.Modules.Keys) {
        $corrected = Join-Path $CorrectedDir (Join-Path ($module -replace '[\\/:*?"<>|]', '_') 'corrected.cobertura.xml')
        if (-not (Test-Path $corrected)) {
            Write-Host "##vso[task.logissue type=warning]No corrected Cobertura for '$module' ($corrected); nothing to upload for it."
            continue
        }
        $out = Join-Path $UploadDir "$module.cobertura.xml"
        [WinUICoverage.FunctionCoverage]::WriteUploadCobertura($corrected, $module, $result, $fileFilter, $out)
        Write-Host ("Upload file ({0:N1} MB): {1}" -f ((Get-Item $out).Length / 1MB), $out)
    }
}
