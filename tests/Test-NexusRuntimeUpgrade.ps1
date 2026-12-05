# Exercise the shipped updater against release images using a file-backed drive model.
param([Parameter(Mandatory)][string]$FixtureDirectory,
      [Parameter(Mandatory)][string]$ManagerDirectory,
      [string]$GameFixture='build/menu-repair-v01/hitachi/appearance.img')
$ErrorActionPreference = 'Stop'
$fixture = (Resolve-Path -LiteralPath $FixtureDirectory).Path
$manager = (Resolve-Path -LiteralPath $ManagerDirectory).Path
$resources = Join-Path $manager 'win-unpacked/resources/nexus-installer'
$files = 'HddImageWriter.cs','NexusDiskGeometry.cs','ExfatFormat.cs','BlankHddWriter.cs','ArchiveCapture.cs','UpdateCapture.cs','Ext2Update.cs','NexusUpdateWriter.cs'
Add-Type -Path @($files | ForEach-Object { Join-Path $resources $_ })
Add-Type -Path (Join-Path $PSScriptRoot 'NexusUpdateModel.cs')
. (Join-Path $resources 'Nexus-PackageRequirements.ps1')

function Import-Changes($disk, [string]$path) {
    $reader = [IO.BinaryReader]::new([IO.File]::OpenRead($path))
    try {
        while ($reader.BaseStream.Position -lt $reader.BaseStream.Length) {
            $at = [long]$reader.ReadUInt32() * 4096
            $block = $reader.ReadBytes(4096)
            if ($at -ge [NexusUpdate.Engine]::SystemBytes -or $block.Length -ne 4096) { throw 'Invalid fixture block.' }
            $disk.Blocks[$at] = $block
        }
    } finally { $reader.Dispose() }
}

function Get-SignedPackage($dir) {
    $path = Join-Path $dir 'nexus-package.json'
    $doc = Get-Content -Raw -LiteralPath $path -Encoding UTF8 | ConvertFrom-Json
    $pin = (Get-FileHash -LiteralPath $path).Hash
    $req = Get-NexusPackageRequirements $doc $path $pin update
    [pscustomobject]@{ Document=$doc; Requirements=$req }
}

function Assert-Preserved($disk, $plan) {
    $gameAt = [NexusInstall.DiskGeometry]::GameOffset
    if (@($disk.Blocks.Keys | Where-Object { $_ -ge $gameAt }).Count) { throw 'The exFAT volume was written.' }
    foreach ($row in $plan.Changes | Where-Object { $_.Offset -eq 0 -or $_.Offset -eq $plan.RuntimeOffset }) {
        # A newly installed APA partition can change the chain links and header checksum.
        for ($i=16; $i -lt 4096; $i++) {
            if ($row.Before[$i] -ne $row.After[$i]) { throw 'An existing header or boot block was changed.' }
        }
    }
}

function Assert-Restored($disk, $plan) {
    $view = [NexusUpdate.Overlay]::new($disk)
    foreach ($row in $plan.Changes) {
        if ([Convert]::ToBase64String($view.Read($row.Offset,4096)) -cne [Convert]::ToBase64String($row.Before)) {
            throw 'Rollback differs from the installed release.'
        }
    }
}

$gameAt = [NexusInstall.DiskGeometry]::GameOffset
$games = [IO.File]::OpenRead((Resolve-Path -LiteralPath $GameFixture).Path)
try {
    $results = @(foreach ($key in 'third-party','sony') {
        $dir = Join-Path $fixture $key
        $inputSpec = Get-Content -Raw -LiteralPath (Join-Path $dir 'inputs.json') | ConvertFrom-Json
        $release = Get-SignedPackage (Join-Path $dir 'rc8')
        $successor = Get-SignedPackage (Join-Path $dir 'successor-qa')
        $base = [IO.File]::OpenRead($inputSpec.base)
        $old = [IO.File]::OpenRead($inputSpec.rc7)
        $source = [IO.File]::OpenRead((Join-Path (Join-Path $dir 'rc8') $release.Document.system.name))
        try {
            $journal = Join-Path $dir ('checks-' + [guid]::NewGuid().ToString('N'))
            $onRc7 = [NexusUpdateModel]::new($old,$games,$gameAt)
            $null = [NexusArchiveCapture.Reader]::SurveyInstalled($onRc7,$onRc7.Length)
            $plan = [NexusUpdate.Engine]::Build($source,$onRc7,$release.Document.system.sha256,$release.Requirements)
            if ($onRc7.Writes -or !$plan.PsxCoreOffset -or !$plan.ChangedBytes) { throw 'RC7 runtime installation was not planned.' }
            [NexusUpdate.Engine]::Apply($onRc7,$plan,(Join-Path $journal 'rc7-update'))
            [NexusUpdate.Engine]::VerifyReleaseRuntimes($source,$onRc7)
            Assert-Preserved $onRc7 $plan
            $repeat = [NexusUpdate.Engine]::Build($source,$onRc7,$release.Document.system.sha256,$release.Requirements)
            if ($repeat.Changes.Count) { throw 'RC7 upgrade planned changes on repeat.' }
            [NexusUpdate.Engine]::Rollback($onRc7,(Join-Path $journal 'rc7-update/changed-blocks.nxj'))
            Assert-Restored $onRc7 $plan
            Write-Host "$key RC7 upgrade and rollback passed."

            $next = [NexusUpdateModel]::new($base,[NexusUpdate.Engine]::SystemBytes)
            Import-Changes $next $inputSpec.rc8_blocks
            Import-Changes $next (Join-Path $dir 'successor-qa/changed-block.bin')
            $onRc8 = [NexusUpdateModel]::new($source,$games,$gameAt)
            $null = [NexusArchiveCapture.Reader]::SurveyInstalled($onRc8,$onRc8.Length)
            $change = [NexusUpdate.Engine]::Build($next,$onRc8,$successor.Document.system.sha256,$successor.Requirements)
            if ($change.Changes.Count -ne 1 -or $change.Changes[0].Offset -lt $change.PsxCoreOffset -or
                $change.Changes[0].Offset -ge ($change.PsxCoreOffset + [NexusUpdate.Engine]::RuntimeBytes)) { throw 'Unexpected RC8 runtime write scope.' }

            $onRc8.FailWrite = 1
            try {
                [NexusUpdate.Engine]::Apply($onRc8,$change,(Join-Path $journal 'rc8-interrupted'))
                throw 'Injected runtime interruption succeeded.'
            } catch { if ($_.Exception.Message -notlike '*Injected partial write failure*') { throw } }
            Assert-Restored $onRc8 $change
            [NexusUpdate.Engine]::Apply($onRc8,$change,(Join-Path $journal 'rc8-update'))
            [NexusUpdate.Engine]::VerifyReleaseRuntimes($next,$onRc8)
            Assert-Preserved $onRc8 $change
            $repeat = [NexusUpdate.Engine]::Build($next,$onRc8,$successor.Document.system.sha256,$successor.Requirements)
            if ($repeat.Changes.Count) { throw 'RC8 upgrade planned changes on repeat.' }
            [NexusUpdate.Engine]::Rollback($onRc8,(Join-Path $journal 'rc8-update/changed-blocks.nxj'))
            Assert-Restored $onRc8 $change

            $onRc8.Blocks[$change.Changes[0].Offset][0] = 255
            $before = $onRc8.Writes
            try {
                $null = [NexusUpdate.Engine]::Build($next,$onRc8,$successor.Document.system.sha256,$successor.Requirements)
                throw 'Unknown PS1 runtime accepted.'
            } catch { if ($_.Exception.Message -notlike '*No approved upgrade path for PP.NEXUS.PSX*') { throw } }
            if ($onRc8.Writes -ne $before) { throw 'Rejected update wrote to disk.' }
            Write-Host "$key RC8 runtime upgrade, interruption recovery and unknown runtime refusal passed."

            $otherKey = if ($key -eq 'sony') {'third-party'} else {'sony'}
            $otherSpec = Get-Content -Raw -LiteralPath (Join-Path $fixture "$otherKey/inputs.json") | ConvertFrom-Json
            $other = [IO.File]::OpenRead($otherSpec.rc7)
            try {
                $wrongProfile = [NexusUpdateModel]::new($other,$games,$gameAt)
                try {
                    $null = [NexusUpdate.Engine]::Build($source,$wrongProfile,$release.Document.system.sha256,$release.Requirements)
                    throw 'Wrong RC7 adapter profile accepted.'
                } catch { if ($_.Exception.Message -notlike '*No approved upgrade path for PP.NEXUS.RUNTIME*') { throw } }
                if ($wrongProfile.Writes) { throw 'Wrong adapter update wrote to disk.' }
            } finally { $other.Dispose() }
            [ordered]@{profile=$inputSpec.profile; rc7_sha256=$inputSpec.rc7_sha; rc8_sha256=$inputSpec.rc8_sha;
                rc7_upgrade_bytes=$plan.ChangedBytes; rc8_successor_qa_bytes=$change.ChangedBytes; exfat_writes=0;
                repeat_writes=0; rollback_verified=$true; partial_write_recovered=$true;
                wrong_adapter_refused=$true; unknown_runtime_refused=$true; physical_access=$false}
        } finally { $source.Dispose(); $old.Dispose(); $base.Dispose() }
    })
    $results | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $fixture 'upgrade-checks.json')
} finally { $games.Dispose() }
