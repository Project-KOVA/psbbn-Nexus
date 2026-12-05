# Build signed language overlays against one exact integrated image.
param([Parameter(Mandatory=$true)][string]$PackageFolder,
    [Parameter(Mandatory=$true)][string]$InputsFolder,
    [Parameter(Mandatory=$true)][string]$EngineResources,
    [Parameter(Mandatory=$true)][string]$OutputFolder)
$ErrorActionPreference = 'Stop'
$env:PSModulePath = (Join-Path $PSHOME 'Modules') + ';' + $env:PSModulePath
$PackageFolder = (Resolve-Path -LiteralPath $PackageFolder).Path
$InputsFolder = (Resolve-Path -LiteralPath $InputsFolder).Path
$EngineResources = (Resolve-Path -LiteralPath $EngineResources).Path
$OutputFolder = [IO.Path]::GetFullPath($OutputFolder)
if (Test-Path -LiteralPath $OutputFolder) { throw 'Build language packages in a new output folder.' }
$null = New-Item -ItemType Directory -Path $OutputFolder
$compile = @('ArchiveCapture.cs','NexusDiskGeometry.cs','UpdateCapture.cs','Ext2Update.cs',
    'HddImageWriter.cs','ExfatFormat.cs','BlankHddWriter.cs','NexusUpdateWriter.cs','NexusLanguageVariant.cs')
Add-Type -Path @($compile | ForEach-Object { Join-Path $EngineResources $_ })
$base = Get-Content -Raw -LiteralPath (Join-Path $PackageFolder 'nexus-package.json') -Encoding UTF8 | ConvertFrom-Json
$image = Join-Path $PackageFolder $base.system.name
if ((Get-FileHash -LiteralPath $image -Algorithm SHA256).Hash -ine $base.system.sha256) { throw 'Base image hash differs.' }
$null = New-Item -ItemType HardLink -Path (Join-Path $OutputFolder $base.system.name) -Target $image
Copy-Item -LiteralPath (Join-Path $PackageFolder $base.fresh.name) -Destination (Join-Path $OutputFolder $base.fresh.name)
$inputs = Get-Content -Raw -LiteralPath (Join-Path $InputsFolder 'language-inputs.json') -Encoding UTF8 | ConvertFrom-Json
$choices = @()
$source = [IO.File]::OpenRead($image)
try {
    foreach ($language in $inputs) {
        if (!$language.files.Count) { continue }
        $variant = Join-Path $OutputFolder ('languages/' + $language.code)
        $null = New-Item -ItemType Directory -Path $variant
        $payload = @($language.files | ForEach-Object {
            [NexusUpdate.LanguageFile]@{Path=$_.path;SourceSha256=$_.sourceSha256;Sha256=$_.sha256;File=(Join-Path $InputsFolder $_.name)}
        })
        $plan = [NexusUpdate.LanguageVariant]::Build($source,$payload)
        $null = [NexusUpdate.Engine]::SaveJournal($plan,$variant)
        $hashes = [NexusUpdate.LanguageVariant]::ImageHashes($source,$plan)
        $doc = $base | ConvertTo-Json -Depth 20 | ConvertFrom-Json
        $doc.release = 'Nexus language preview ' + $base.required.profile + ' ' + $language.code
        $doc.system.sha256 = $hashes[0]
        $doc.system.bodySha256 = $hashes[1]
        $doc.operations = [pscustomobject]@{fresh=@('hybrid-fresh-v1');update=@('ext2-files-v1','apa-runtimes-v1')}
        $components = @{}
        foreach ($item in $doc.required.components) { $components[$item.path] = $item }
        foreach ($item in $language.files) {
            $components[$item.path] = [pscustomobject]@{path=$item.path;action='install';sha256=$item.sha256;permissions=$item.permissions}
        }
        $doc.required.components = @($components.Values | Sort-Object path)
        $manifest = Join-Path $variant 'nexus-package.json'
        [IO.File]::WriteAllText($manifest,($doc | ConvertTo-Json -Depth 20 -Compress),[Text.UTF8Encoding]::new($false))
        & (Join-Path $PSScriptRoot 'Sign-NexusManifest.ps1') -Manifest $manifest
        if ($LASTEXITCODE) { throw 'Language manifest signing failed.' }
        [IO.File]::WriteAllText((Join-Path $variant 'provenance.json'),($language | Select-Object code,label,version,url,sha256,fallbacks,protected_labels | ConvertTo-Json -Depth 8),[Text.UTF8Encoding]::new($false))
        $choices += [pscustomobject]@{code=$language.code;label=$language.label}
        Write-Host ($language.code + ' overlay ' + $plan.ChangedBytes + ' bytes, image ' + $hashes[0])
    }
} finally { $source.Dispose() }
$indexPath = Join-Path $OutputFolder 'languages/index.json'
[IO.File]::WriteAllText($indexPath,(@{languages=$choices} | ConvertTo-Json -Depth 4),[Text.UTF8Encoding]::new($false))
# The outer image identity remains the unmodified integrated baseline.
$base.operations = [pscustomobject]@{fresh=@('hybrid-fresh-v1');update=@('ext2-files-v1','apa-runtimes-v1')}
$rootManifest = Join-Path $OutputFolder 'nexus-package.json'
[IO.File]::WriteAllText($rootManifest,($base | ConvertTo-Json -Depth 20),[Text.UTF8Encoding]::new($false))
& (Join-Path $PSScriptRoot 'Sign-NexusManifest.ps1') -Manifest $rootManifest
