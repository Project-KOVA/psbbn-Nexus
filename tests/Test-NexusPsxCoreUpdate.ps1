param([Parameter(Mandatory)][string]$ManagerDirectory)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$manager = (Resolve-Path $ManagerDirectory).Path
$resources = Join-Path $manager 'win-unpacked/resources/nexus-installer'
$files = 'HddImageWriter.cs','NexusDiskGeometry.cs','ExfatFormat.cs','BlankHddWriter.cs','ArchiveCapture.cs','UpdateCapture.cs','Ext2Update.cs','NexusUpdateWriter.cs'
Add-Type -Path @($files | ForEach-Object { Join-Path $resources $_ })
Add-Type -Path (Join-Path $PSScriptRoot 'NexusUpdateModel.cs')
$sony = Join-Path $root 'build/worktrees/sony-adapter/build'
function Open-Image ($folder) {
    $manifest = Get-Content -Raw -LiteralPath (Join-Path $folder 'nexus-package.json') | ConvertFrom-Json
    [IO.File]::OpenRead((Join-Path $folder $manifest.system.name))
}
$release = Join-Path $sony 'nexus-hdd-package-sony-ps1-sets-v01'
$manifest = Get-Content -Raw -LiteralPath (Join-Path $release 'nexus-package.json') | ConvertFrom-Json
$receipt = Get-Content -Raw -LiteralPath (Join-Path $release 'build-receipt.json') | ConvertFrom-Json
$source = Open-Image $release
$base = Open-Image (Join-Path $sony 'nexus-hdd-package-sony-igr-v02')
$games = [IO.File]::OpenRead((Join-Path $root 'build/ps1-auto-sets-v06/preview/appearance.img'))
$journal = Join-Path $manager ('test-journal-' + [guid]::NewGuid().ToString('N'))
try {
    $gameAt = [NexusInstall.DiskGeometry]::GameOffset
    $psxAt = [long]$receipt.psx_partition_offset
    $size = [NexusUpdate.Engine]::RuntimeBytes
    $disk = [NexusUpdateModel]::new($base,$games,$gameAt)
    $null = [NexusArchiveCapture.Reader]::SurveyInstalled($disk,$disk.Length)
    $plan = [NexusUpdate.Engine]::Build($source,$disk,$manifest.system.sha256)
    if ($disk.Writes -or $plan.PsxCoreOffset -ne $psxAt -or !$plan.ChangedBytes) { throw 'Unexpected Sony baseline plan.' }
    [NexusUpdate.Engine]::Apply($disk,$plan,$journal)
    $verified = [NexusArchiveCapture.Reader]::SurveyInstalled($disk,$disk.Length)
    if (@($disk.Blocks.Keys | Where-Object { $_ -ge $gameAt }).Count) { throw 'A byte of the populated games volume was written.' }
    $readback = [NexusUpdate.Overlay]::new($disk)
    $dashboard = [NexusUpdate.Ext2]::new($readback,[NexusUpdate.Engine]::Dashboard,[NexusUpdate.Engine]::DashboardBytes)
    foreach ($file in $receipt.payload_sha256.PSObject.Properties) {
        if ($dashboard.ContentSha256($dashboard.Find($file.Name)) -ne $file.Value) { throw "Installed dashboard file differs: $($file.Name)" }
    }
    $source.Position = $psxAt
    $disk.Position = $psxAt
    $expected = [NexusInstall.Writer]::HashProgress($source,$size,$null,0,$size)
    $actual = [NexusInstall.Writer]::HashProgress($disk,$size,$null,0,$size)
    if ($expected -cne $actual) { throw 'Installed PsxCore partition readback differs.' }
    $repeat = [NexusUpdate.Engine]::Build($source,$disk,$manifest.system.sha256)
    if ($repeat.Changes.Count) { throw 'Repeat update has changes.' }
    [NexusUpdate.Engine]::Rollback($disk,(Join-Path $journal 'changed-blocks.nxj'))
    $restored = [NexusUpdate.Overlay]::new($disk)
    foreach ($c in $plan.Changes) {
        if ([Convert]::ToBase64String($restored.Read($c.Offset,4096)) -cne [Convert]::ToBase64String($c.Before)) { throw 'Rollback mismatch.' }
    }
    # Give the preferred slot to another APA title and place a save-data sentinel inside it.
    foreach ($change in $plan.Changes) {
        if ($change.Offset -in 0, $plan.RuntimeOffset, $psxAt) {
            $disk.Position = $change.Offset
            $disk.Write($change.After,0,4096)
        }
    }
    $title = [NexusUpdate.Overlay]::new($disk).Read($psxAt,4096)
    [Array]::Clear($title,16,32)
    $name = [Text.Encoding]::ASCII.GetBytes('PP.SAVED.GAME')
    [Array]::Copy($name,0,$title,16,$name.Length)
    $checksum = 0L
    for ($i=4; $i -lt 1024; $i+=4) { $checksum += [BitConverter]::ToUInt32($title,$i) }
    [Array]::Copy([BitConverter]::GetBytes([uint32]($checksum -band 0xffffffffL)),0,$title,0,4)
    $disk.Position = $psxAt
    $disk.Write($title,0,4096)
    $busy = [byte[]]::new(4096)
    $busy[0] = 1
    $disk.Position = $psxAt + 4096
    $disk.Write($busy,0,4096)
    $relocated = [NexusUpdate.Engine]::Build($source,$disk,$manifest.system.sha256)
    if ($relocated.PsxCoreOffset -ne $psxAt + $size -or
        @($relocated.Changes | Where-Object { $_.Offset -gt $psxAt -and $_.Offset -lt $psxAt + $size }).Count) { throw 'Occupied title was overwritten.' }
    $linked = @($relocated.Changes | Where-Object Offset -eq $psxAt)
    if ($linked.Count -ne 1 -or [Convert]::ToBase64String($linked[0].After,16,4080) -cne [Convert]::ToBase64String($title,16,4080)) {
        throw 'Existing APA title header or contents changed beyond the list link.'
    }
    $disk.Position = $psxAt + $size + 4096
    $disk.Write($busy,0,4096)
    $before = $disk.Writes
    try {
        $null = [NexusUpdate.Engine]::Build($source,$disk,$manifest.system.sha256)
        throw 'Full disk accepted.'
    } catch {
        if ($_.Exception.Message -notlike '*No empty 128 MiB APA slot*') { throw }
    }
    if ($disk.Writes -ne $before) { throw 'Refused plan wrote data.' }
    [ordered]@{package_sha256=$manifest.system.sha256; baseline=$receipt.sony_base_sha256; psx_offset=$psxAt;
        psx_partition_sha256=$actual; changed_bytes=$plan.ChangedBytes; repeat_changes=0; rollback_verified=$true;
        exfat_writes=0; exfat_fixture='FFIX v06 with shared save cards'; relocated_offset=$relocated.PsxCoreOffset;
        no_space_refused=$true; survey=$verified; physical_access=$false} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $manager 'sony-update-check.json')
} finally {
    $source.Dispose(); $base.Dispose(); $games.Dispose()
    if (Test-Path -LiteralPath $journal) {
        foreach ($file in 'changed-blocks.nxj','changed-blocks.nxj.sha256','update-started.flag','update-verified.flag','rollback-verified.flag') {
            $path = Join-Path $journal $file
            if (Test-Path -LiteralPath $path) { [IO.File]::Delete($path) }
        }
        [IO.Directory]::Delete($journal)
    }
}
