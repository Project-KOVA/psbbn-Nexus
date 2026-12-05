# SPDX-License-Identifier: MIT
param([switch]$Responsive, [switch]$MusicRefresh, [switch]$FromV14, [switch]$BatchedVmc, [switch]$DiagnosticVmc, [switch]$FastVmc,
      [int]$ManagerVersion = 17, [string]$JournalFixture)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$manager = Join-Path $root "build/orbit-nexus-manager-v$ManagerVersion"
$installer = Join-Path $manager 'win-unpacked/resources/nexus-installer'
$inputs = @('HddImageWriter.cs', 'NexusDiskGeometry.cs', 'ExfatFormat.cs', 'BlankHddWriter.cs',
    'ArchiveCapture.cs', 'UpdateCapture.cs', 'Ext2Update.cs', 'NexusUpdateWriter.cs')
Add-Type -Path @($inputs | ForEach-Object { Join-Path $installer $_ })
if ($JournalFixture) {
    Add-Type -TypeDefinition @'
using System;
using System.IO;
public sealed class DashboardFixture : Stream {
    readonly Stream image, dashboard;
    readonly long start;
    public DashboardFixture(Stream image, Stream dashboard, long start) {
        this.image = image; this.dashboard = dashboard; this.start = start;
    }
    public override bool CanRead { get { return true; } }
    public override bool CanSeek { get { return true; } }
    public override bool CanWrite { get { return false; } }
    public override long Length { get { return image.Length; } }
    public override long Position { get; set; }
    public override int Read(byte[] buffer, int offset, int count) {
        int done = 0;
        while (done < count) {
            long end = start + dashboard.Length;
            Stream part = Position >= start && Position < end ? dashboard : image;
            long limit = Position < start ? start : Position < end ? end : Length;
            part.Position = part == dashboard ? Position - start : Position;
            int read = part.Read(buffer, offset + done, (int)Math.Min(count - done, limit - Position));
            if (read == 0) break;
            Position += read; done += read;
        }
        return done;
    }
    public override long Seek(long offset, SeekOrigin origin) {
        return Position = offset + (origin == SeekOrigin.Begin ? 0 : origin == SeekOrigin.Current ? Position : Length);
    }
    public override void Flush() { throw new NotSupportedException(); }
    public override void SetLength(long length) { throw new NotSupportedException(); }
    public override void Write(byte[] data, int offset, int count) { throw new NotSupportedException(); }
}
'@
}

$before = if ($FastVmc -or $DiagnosticVmc) { 17 } elseif ($BatchedVmc) { 16 } elseif ($MusicRefresh -and !$FromV14) { 15 } elseif ($Responsive -or $MusicRefresh) { 14 } else { 13 }
$after = if ($FastVmc) { 19 } elseif ($MusicRefresh) { 16 } else { $before + 1 }
$base = Join-Path $root "build/nexus-hdd-package-third-party-latest-v$before/nexus-third-party-v$before-system.img"
$out = Join-Path $root "build/nexus-hdd-package-third-party-latest-v$after"
$manifest = Get-Content -LiteralPath (Join-Path $out 'nexus-package.json') -Raw | ConvertFrom-Json
$source = [IO.File]::OpenRead((Join-Path $out $manifest.system.name))
$journalHash = $null
try {
    $target = [IO.File]::OpenRead($base)
    try {
        if ($JournalFixture) {
            if ($before -ne 15) { throw 'The journal fixture must use the v15 target.' }
            $partition = [IO.File]::OpenRead((Join-Path $JournalFixture 'dashboard.ext2'))
            try {
                $fixture = [DashboardFixture]::new($target, $partition, [NexusUpdate.Engine]::Dashboard)
                $plan = [NexusUpdate.Engine]::Build($source, $fixture, $manifest.system.sha256)
                $merged = [NexusUpdate.Overlay]::new($fixture)
                foreach ($block in $plan.Changes) { $merged.Write($block.Offset, $block.After) }
                $fs = [NexusUpdate.Ext2]::new($merged, [NexusUpdate.Engine]::Dashboard, [NexusUpdate.Engine]::DashboardBytes)
                $journal = $fs.Find('/bn/nexus/vmc/card-create.txn')
                if ($null -eq $journal -or $journal.Size -le 32MB) { throw 'Missing large journal after planning.' }
                $journalHash = $fs.ContentSha256($journal)
                $expectedHash = (Get-Content -Raw -LiteralPath (Join-Path $JournalFixture 'fixture-sha256.txt')).Trim()
                if ($journalHash -ne $expectedHash) { throw 'The staged update changed the virtual card journal.' }
            } finally { $partition.Dispose() }
        } else {
            $plan = [NexusUpdate.Engine]::Build($source, $target, $manifest.system.sha256)
        }
    } finally { $target.Dispose() }
} finally { $source.Dispose() }

$expected = @('/bn/bn', '/bn/nexus/vmc/nexus-vmc-create')
if ($BatchedVmc) {
    $expected = @('/bn/nexus/vmc/nexus-vmc-create')
} elseif ($MusicRefresh) {
    $receipt = Get-Content -LiteralPath (Join-Path $out 'build-receipt.json') -Raw | ConvertFrom-Json
    $expected = @($receipt.updated_files.PSObject.Properties.Name)
    if ($before -eq 14) { $expected += '/bn/nexus/vmc/nexus-vmc-create' }
} elseif (!$Responsive -and !$DiagnosticVmc -and !$FastVmc) { $expected += '/bn/nexus/vmc/create-console.cap' }
if (@(Compare-Object $expected ($plan.UpdatedFiles | Sort-Object)).Count -or $plan.RemovedFiles.Count) {
    throw 'Manager did not include exactly the staged files in the update.'
}
$start = [NexusUpdate.Engine]::Dashboard
$end = $start + [NexusUpdate.Engine]::DashboardBytes
if ($plan.KernelUpdated -or !$plan.ChangedBytes -or @($plan.Changes | Where-Object { $_.Offset -lt $start -or $_.Offset + 4096 -gt $end }).Count) {
    throw 'Manager update extends outside the dashboard filesystem.'
}
$planName = if ($MusicRefresh -and $FromV14) { 'manager-update-plan-from-v14.json' } else { 'manager-update-plan.json' }
$report = if ($JournalFixture) { Join-Path $manager 'large-journal-check.json' } else { Join-Path $out $planName }
[ordered]@{
    manager = "v$ManagerVersion"; source = "v$before"; target = "v$after"; updated_files = $plan.UpdatedFiles;
    dashboard_blocks = $plan.Changes.Count; changed_bytes = $plan.ChangedBytes;
    physical_disk_accessed = $false; journal_sha256 = $journalHash
} | ConvertTo-Json | Set-Content -LiteralPath $report -Encoding UTF8
Write-Host "Manager v$ManagerVersion planned $($plan.Changes.Count) dashboard blocks for the v$before to v$after update."
