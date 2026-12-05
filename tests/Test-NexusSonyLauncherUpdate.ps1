param([Parameter(Mandatory)][string]$ManagerDirectory, [string]$PackageFolder)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$manager = (Resolve-Path $ManagerDirectory).Path
$resources = Join-Path $manager 'win-unpacked/resources/nexus-installer'
$files = 'HddImageWriter.cs','NexusDiskGeometry.cs','ExfatFormat.cs','BlankHddWriter.cs','ArchiveCapture.cs','UpdateCapture.cs','Ext2Update.cs','NexusUpdateWriter.cs'
Add-Type -Path @($files | ForEach-Object { Join-Path $resources $_ })
Add-Type -Path (Join-Path $PSScriptRoot 'NexusUpdateModel.cs')

$build = Join-Path $root 'build/worktrees/sony-adapter/build'
$release = if ($PackageFolder) { (Resolve-Path -LiteralPath $PackageFolder).Path } else { Join-Path $build 'nexus-hdd-package-sony-current-v01' }
$receipt = Get-Content -Raw -LiteralPath (Join-Path $release 'build-receipt.json') | ConvertFrom-Json
$requirements = $null
if ($PackageFolder) {
    . (Join-Path $resources 'Nexus-PackageRequirements.ps1')
    $package = Get-Content -Raw -LiteralPath (Join-Path $release 'nexus-package.json') | ConvertFrom-Json
    $requirements = Get-NexusPackageRequirements $package
    if (!$requirements -or $package.system.sha256 -cne $receipt.system_sha256) { throw 'Expected the Sony required-fix package.' }
}
$source = [IO.File]::OpenRead((Join-Path $release $receipt.image))
$base = [IO.File]::OpenRead((Join-Path $build 'nexus-hdd-package-sony-igr-v02/nexus-sony-igr-v02-system.img'))
$games = [IO.File]::OpenRead((Join-Path $root 'build/ps1-auto-sets-v07/preview/appearance.img'))
$journal = Join-Path $manager ('test-journal-' + [guid]::NewGuid().ToString('N'))
$rootAt = 4299161600L
$rootBytes = 532676608L
$launcher = '/etc/rc.d/rc.bn'

function Root-Files($disk) {
    [NexusUpdate.Ext2]::new([NexusUpdate.Overlay]::new($disk), $rootAt, $rootBytes)
}

function Build-Plan($disk) {
    if ($requirements) { [NexusUpdate.Engine]::Build($source, $disk, $receipt.system_sha256, $requirements) }
    else { [NexusUpdate.Engine]::Build($source, $disk, $receipt.system_sha256) }
}

try {
    $gameAt = [NexusInstall.DiskGeometry]::GameOffset
    $disk = [NexusUpdateModel]::new($base, $games, $gameAt)
    $null = [NexusArchiveCapture.Reader]::SurveyInstalled($disk, $disk.Length)
    $before = Root-Files $disk
    $oldLauncher = $before.ContentSha256($before.Find($launcher))
    $poweroff = $before.ContentSha256($before.Find('/etc/rc.d/nexus-poweroff'))
    $fstab = $before.ContentSha256($before.Find('/etc/fstab'))
    if ($oldLauncher -cne 'c4d9a4ed7315c04fcceb3bb0fa8408538e85cf78413eb38c96827fb6153dd729') { throw 'Unexpected installed launcher fixture.' }

    $plan = Build-Plan $disk
    $rootEdits = @($plan.Changes | Where-Object { $_.Offset -ge $rootAt -and $_.Offset -lt $rootAt + $rootBytes })
    if ($disk.Writes -or !$plan.RootLauncherUpdated -or $plan.UpdatedFiles -notcontains $launcher -or $rootEdits.Count -ne 2) {
        throw 'The Sony update did not stage exactly the launcher data and inode blocks.'
    }
    [NexusUpdate.Engine]::Apply($disk, $plan, $journal)
    if ($requirements) { $requirements.Verify($disk) }
    $after = Root-Files $disk
    if ($after.ContentSha256($after.Find($launcher)) -cne $receipt.launcher_sha256 -or
        $after.ContentSha256($after.Find('/etc/rc.d/nexus-poweroff')) -cne $poweroff -or
        $after.ContentSha256($after.Find('/etc/fstab')) -cne $fstab -or
        @($disk.Blocks.Keys | Where-Object { $_ -ge $gameAt }).Count) { throw 'Sony update readback differs.' }
    $repeat = Build-Plan $disk
    if ($repeat.RootLauncherUpdated -or $repeat.Changes.Count) { throw 'Repeat Sony update has changes.' }

    [NexusUpdate.Engine]::Rollback($disk, (Join-Path $journal 'changed-blocks.nxj'))
    $restored = Root-Files $disk
    if ($restored.ContentSha256($restored.Find($launcher)) -cne $oldLauncher) { throw 'Sony launcher rollback differs.' }
    $readback = [NexusUpdate.Overlay]::new($disk)
    foreach ($change in $plan.Changes) {
        if ([Convert]::ToBase64String($readback.Read($change.Offset, 4096)) -cne [Convert]::ToBase64String($change.Before)) {
            throw 'Changed-block rollback differs.'
        }
    }

    # Simulate an installed local startup customization and require a read-only refusal.
    $overlay = [NexusUpdate.Overlay]::new($disk)
    $custom = [NexusUpdate.Ext2]::new($overlay, $rootAt, $rootBytes)
    $entry = $custom.Find($launcher)
    $contents = [byte[]]($custom.Content($entry) + [Text.Encoding]::ASCII.GetBytes("# local setting`n"))
    if (!$custom.Install($launcher, $entry, $contents)) { throw 'Could not stage the customized fixture.' }
    $custom.Finish()
    foreach ($change in $overlay.Changes()) {
        $disk.Position = $change.Offset
        $disk.Write($change.After, 0, 4096)
    }
    $writes = $disk.Writes
    try {
        $null = Build-Plan $disk
        throw 'Customized Sony launcher accepted.'
    } catch {
        if ($_.Exception.Message -notlike '*launcher has unrecognized changes*' -and
            $_.Exception.Message -notlike '*no upgrade path for /etc/rc.d/rc.bn with installed SHA-256*') { throw }
    }
    if ($disk.Writes -ne $writes) { throw 'The refused update wrote disk data.' }
    [ordered]@{image_sha256=$receipt.system_sha256; before_launcher=$oldLauncher; after_launcher=$receipt.launcher_sha256;
        root_changed_blocks=$rootEdits.Count; root_offsets=@($rootEdits.Offset); repeat_changes=0; rollback_verified=$true;
        customized_launcher_refused=$true; required_components=if ($requirements) {$plan.RequiredComponents} else {@()};
        exfat_writes=0; physical_access=$false} | ConvertTo-Json |
        Set-Content -LiteralPath (Join-Path $manager 'sony-launcher-update-check.json')
    Write-Host 'Sony launcher update, repeat, rollback, and customized-root refusal verified.'
} finally {
    $source.Dispose(); $base.Dispose(); $games.Dispose()
    if (Test-Path -LiteralPath $journal) {
        foreach ($file in 'changed-blocks.nxj','changed-blocks.nxj.sha256','update-started.flag','update-verified.flag','rollback-verified.flag') {
            [IO.File]::Delete((Join-Path $journal $file))
        }
        [IO.Directory]::Delete($journal)
    }
}
