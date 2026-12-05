# Verify one finished package against its supported installed images using the distributed helpers.
param([Parameter(Mandatory)][string]$PackageFolder, [Parameter(Mandatory)][string[]]$InstalledImages,
      [string]$ManagerDirectory='build/nexus-manager',
      [string]$GameFixture='build/menu-repair-v01/hitachi/appearance.img')
$ErrorActionPreference='Stop'
$root=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$manager=(Resolve-Path $ManagerDirectory).Path
$folder=(Resolve-Path $PackageFolder).Path
$resources=Join-Path $manager 'win-unpacked/resources/nexus-installer'
function Check-Manager {
    & python (Join-Path $PSScriptRoot 'nexus_manager_fingerprint.py') $manager
    if ($LASTEXITCODE) { throw 'Frozen Manager check failed.' }
}
Check-Manager
$files='HddImageWriter.cs','NexusDiskGeometry.cs','ExfatFormat.cs','BlankHddWriter.cs','ArchiveCapture.cs','UpdateCapture.cs','Ext2Update.cs','NexusUpdateWriter.cs'
Add-Type -Path @($files | ForEach-Object {Join-Path $resources $_})
Add-Type -Path (Join-Path $PSScriptRoot 'NexusUpdateModel.cs')
. (Join-Path $resources 'Nexus-PackageRequirements.ps1')
$path=Join-Path $folder 'nexus-package.json'
$doc=Get-Content -Raw -LiteralPath $path | ConvertFrom-Json
$manifestHash=(Get-FileHash -LiteralPath $path).Hash
$req=Get-NexusPackageRequirements $doc $path $manifestHash update
$source=[IO.File]::OpenRead((Join-Path $folder $doc.system.name))
$games=[IO.File]::OpenRead((Resolve-Path $GameFixture).Path)
try {
    $results=@(foreach ($image in $InstalledImages) {
        $baseline=[IO.File]::OpenRead((Resolve-Path $image).Path)
        try {
            $model=[NexusUpdateModel]::new($baseline,$games,[NexusInstall.DiskGeometry]::GameOffset)
            $null=[NexusArchiveCapture.Reader]::SurveyInstalled($model,$model.Length)
            $plan=[NexusUpdate.Engine]::Build($source,$model,$doc.system.sha256,$req)
            $journal=Join-Path $folder ('gate-'+[guid]::NewGuid().ToString('N'))
            if (@($plan.Changes | Where-Object {$_.Offset -ge [NexusInstall.DiskGeometry]::GameOffset}).Count) {throw 'Update touches game storage.'}
            [NexusUpdate.Engine]::Apply($model,$plan,$journal)
            [NexusUpdate.Engine]::VerifyReleaseRuntimes($source,$model)
            $repeat=[NexusUpdate.Engine]::Build($source,$model,$doc.system.sha256,$req)
            if ($repeat.Changes.Count) {throw 'Repeat update is not empty.'}
            [NexusUpdate.Engine]::Rollback($model,(Join-Path $journal 'changed-blocks.nxj'))
            $view=[NexusUpdate.Overlay]::new($model)
            foreach ($row in $plan.Changes) {
                if ([Convert]::ToBase64String($view.Read($row.Offset,4096)) -cne [Convert]::ToBase64String($row.Before)) {throw 'Rollback mismatch.'}
            }
            [ordered]@{baseline=[IO.Path]::GetFileName($image); changed_bytes=$plan.ChangedBytes; repeat_blocks=0; rollback_verified=$true; native_runtimes_match_release=$true}
        } finally {$baseline.Dispose()}
    })
} finally {$games.Dispose();$source.Dispose()}
Check-Manager
[ordered]@{image_sha256=$doc.system.sha256;manifest_sha256=$manifestHash;baselines=$results;physical_access=$false} |
    ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $folder 'release-gate.json')
