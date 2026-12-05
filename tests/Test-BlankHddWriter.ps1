param([switch]$Fresh,[long]$DiskBytes=160041885696L,[string]$PackageFolder='build/nexus-hdd-package-v01',
    [string]$ManagerDirectory,[switch]$RequireFixManifest)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
if ($ManagerDirectory) {
    $manager = (Resolve-Path -LiteralPath $ManagerDirectory).Path
    $toolsPath = Join-Path $manager 'win-unpacked/resources/nexus-installer'
    $writer = Join-Path $toolsPath 'HddImageWriter.cs'
} else {
    $toolsPath = Join-Path $root 'tools/installer'
    $writer = Join-Path $root 'tools/HddImageWriter.cs'
}
Add-Type -Path (@($writer) + @('NexusDiskGeometry.cs','ExfatFormat.cs','BlankHddWriter.cs','Ext2Update.cs' | ForEach-Object { Join-Path $toolsPath $_ }))
$model = @'
using System;
using System.IO;

public sealed class BlankHddModel : Stream {
    readonly Stream system, template;
    readonly long length;
    readonly System.Func<Stream,long,uint,byte[]> createMetadata;
    Stream metadata;
    readonly byte[] boot = new byte[1024];
    readonly byte[] verify = new byte[4 * 1024 * 1024];
    long metadataWritten, systemWritten;
    int phase;
    public int Flushes;
    public bool Dirty;
    public bool Fresh;
    long clearedGap;
    bool clearedTail;
    public BlankHddModel(Stream system, Stream template, long length, System.Func<Stream,long,uint,byte[]> createMetadata) {
        this.system = system; this.template = template; this.length = length; this.createMetadata = createMetadata;
    }
    public override bool CanRead { get { return true; } }
    public override bool CanWrite { get { return true; } }
    public override bool CanSeek { get { return true; } }
    public override long Length { get { throw new IOException("Incorrect function."); } }
    public override long Position { get; set; }
    public override long Seek(long offset, SeekOrigin origin) { throw new NotSupportedException(); }
    public override void SetLength(long length) { throw new NotSupportedException(); }
    public override void Flush() {
        if (phase != Flushes + 1) throw new IOException("Invalid flush order.");
        if (Fresh && phase == 1 && (clearedGap != 1107296256L || !clearedTail)) throw new IOException("Incomplete fresh format.");
        Flushes++;
    }
    static void ReadFrom(Stream source, long at, byte[] bytes, int offset, int count) {
        source.Position = at;
        while (count > 0) {
            int got = source.Read(bytes, offset, count);
            if (got <= 0) throw new IOException("Short source read.");
            offset += got;
            count -= got;
        }
    }
    public override int Read(byte[] bytes, int offset, int count) {
        if (Fresh && Flushes >= 1 && ((Position >= 7516192768L && Position + count <= 8623489024L) || Position == length - count)) {
            Array.Clear(bytes, offset, count);
        } else if (phase == 0) {
            if (count != 1048576 || (Position != 0 && Position != length - count)) throw new IOException("Wrong blank-disk probe.");
            Array.Clear(bytes, offset, count);
            if (Dirty && Position == length - count) bytes[offset] = 1;
        } else if (Position >= 8623489024L && Position + count <= 8623489024L + metadataWritten) {
            if (Flushes < 1) throw new IOException("Metadata verified before flush.");
            ReadFrom(metadata, Position - 8623489024L, bytes, offset, count);
        } else {
            if (Flushes < 2 || Position + count > 1024 + systemWritten) throw new IOException("Invalid system readback.");
            int head = Position < 1024 ? (int)Math.Min(1024 - Position, count) : 0;
            if (head > 0) {
                if (Flushes != 3) throw new IOException("MBR read before publication.");
                Array.Copy(boot, (int)Position, bytes, offset, head);
            }
            if (head < count) ReadFrom(system, Position + head, bytes, offset + head, count - head);
        }
        Position += count;
        return count;
    }
    void Match(Stream source, long at, byte[] bytes, int offset, int count) {
        ReadFrom(source, at, verify, 0, count);
        for (int i = 0; i < count; i++) if (verify[i] != bytes[offset + i]) throw new IOException("Payload byte differs.");
    }
    public override void Write(byte[] bytes, int offset, int count) {
        if (Flushes == 0 && metadata == null && Position == 8623489024L && count >= 512) {
            uint serial = BitConverter.ToUInt32(bytes, offset + 100);
            metadata = new MemoryStream(createMetadata(template, length, serial), false);
        }
        if (Fresh && Flushes == 0 && metadataWritten == metadata.Length &&
            (Position == 7516192768L + clearedGap || (clearedGap == 1107296256L && Position == length - count))) {
            for (int i = 0; i < count; i++) if (bytes[offset + i] != 0) throw new IOException("Format range must be zero.");
            if (Position == length - count) clearedTail = true;
            else clearedGap += count;
        } else if (Flushes == 0 && Position == 8623489024L + metadataWritten && metadataWritten + count <= metadata.Length) {
            Match(metadata, metadataWritten, bytes, offset, count);
            metadataWritten += count;
            phase = 1;
        } else if (Flushes == 1 && metadataWritten == metadata.Length && Position == 1024 + systemWritten && Position + count <= system.Length) {
            Match(system, Position, bytes, offset, count);
            systemWritten += count;
            phase = 2;
        } else if (Flushes == 2 && systemWritten + 1024 == system.Length && Position == 0 && count == 1024) {
            Array.Copy(bytes, offset, boot, 0, count);
            ReadFrom(system, 0, verify, 0, count);
            uint sum = 0;
            for (int i = 4; i < count; i += 4) sum = unchecked(sum + BitConverter.ToUInt32(boot, i));
            if (sum != BitConverter.ToUInt32(boot, 0) || BitConverter.ToUInt32(boot, 440) == 0)
                throw new IOException("Invalid new signature or APA checksum.");
            if (BitConverter.ToUInt32(boot, 490) * 512L != length - 8623489024L)
                throw new IOException("MBR game extent differs from selected drive size.");
            for (int i = 4; i < count; i++)
                if ((i < 440 || i >= 444) && (i < 490 || i >= 494) && boot[i] != verify[i])
                    throw new IOException("APA boot header changed out of scope.");
            phase = 3;
        } else throw new IOException("An unexpected range was written.");
        Position += count;
    }
}
'@
Add-Type -TypeDefinition $model
$out = (Resolve-Path -LiteralPath (Join-Path $root $PackageFolder)).Path
if (!$out.StartsWith((Join-Path $root 'build\'), [StringComparison]::OrdinalIgnoreCase)) { throw 'Writer model requires a workspace build package.' }
$package = Get-Content -LiteralPath (Join-Path $out 'installer-package.json') -Raw | ConvertFrom-Json
$requirements = $null
if ($RequireFixManifest) {
    if (!$Fresh) { throw 'Use the fresh-install path to check required fixes.' }
    . (Join-Path $toolsPath 'Nexus-PackageRequirements.ps1')
    $manifest = Get-Content -LiteralPath (Join-Path $out 'nexus-package.json') -Raw | ConvertFrom-Json
    $manifestPath = Join-Path $out 'nexus-package.json'
    $requirements = Get-NexusPackageRequirements $manifest $manifestPath (Get-FileHash $manifestPath).Hash fresh
    if (!$requirements -or $manifest.system.sha256 -cne $package.system.sha256) { throw 'Expected the required-fix package.' }
}
$journal = Join-Path $out ('writer-model-' + [Guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $journal
# Use separate handles for the model's expected source bytes.
$system = [IO.File]::OpenRead($package.system.file)
$metadata = [IO.File]::OpenRead($package.fresh.file)
$expectedSystem = [IO.File]::OpenRead($package.system.file)
$expectedMetadata = [IO.File]::OpenRead($package.fresh.file)
try {
    $generate = [Func[IO.Stream,long,uint32,byte[]]]{param($stream,$bytes,$serial) return ,([NexusInstall.ExfatFormat]::CreateMetadata($stream,$bytes,$serial))}
    $disk = [BlankHddModel]::new($expectedSystem, $expectedMetadata, $DiskBytes, $generate)
    $disk.Fresh = [bool]$Fresh
    $flush = [Action]{ $disk.Flush() }
    if (!$Fresh) { try {
        $disk.Dirty = $true
        $null = [NexusInstall.Writer]::WriteBlankHybrid($system, $metadata, $disk, $flush,
            $DiskBytes, $package.system.sha256, $package.fresh.sha256, $journal)
        throw 'Expected rejection of an occupied disk tail.'
    } catch {
        if ($_ -notmatch 'existing data' -or (Test-Path -LiteralPath (Join-Path $journal 'image-write-started.flag'))) { throw }
    } }
    if ($Fresh) {
        $disk.Dirty = $true
        $verifyRequired = if ($requirements) { $requirements.Verifier } else { $null }
        if ($requirements -and $manifest.version -eq 2) {
            # A declared worker that disagrees with the source image must fail
            # before formatting starts, even when the overall image hash matches.
            $worker = $manifest.required.components | Where-Object path -eq '/bn/nexus/music-refresh'
            $worker.sha256 = '0' * 64
            $bad = Get-NexusPackageRequirements $manifest
            try {
                $null = [NexusInstall.Writer]::WriteFreshHybrid($system, $metadata, $disk, $flush,
                    $DiskBytes, $package.system.sha256, $package.fresh.sha256, $journal, $bad.Verifier)
                throw 'Expected required-component preflight failure.'
            } catch {
                if ($_ -notmatch 'Required Nexus component.*music-refresh' -or
                    (Test-Path -LiteralPath (Join-Path $journal 'image-write-started.flag'))) { throw }
            }
        }
        $result = [NexusInstall.Writer]::WriteFreshHybrid($system, $metadata, $disk, $flush,
            $DiskBytes, $package.system.sha256, $package.fresh.sha256, $journal, $verifyRequired)
        if (!$result.OldGptTailCleared) { throw 'Fresh format did not report tail clearing.' }
    } else {
        $disk.Dirty = $false
        $result = [NexusInstall.Writer]::WriteBlankHybrid($system, $metadata, $disk, $flush,
            $DiskBytes, $package.system.sha256, $package.fresh.sha256, $journal)
    }
    if ($disk.Flushes -ne 3 -or !$result.FlushCompleted) { throw 'Expected verified write and three flushes.' }
    if ($requirements) {
        if (!$result.RequiredComponentsVerified) { throw 'Fresh install did not verify the required fixes.' }
        if ([IO.File]::ReadAllText((Join-Path $journal 'writer-stage.txt')) -notmatch 'System, MBR and game volume verified') {
            throw 'Fresh install did not finish its raw-device verification.'
        }
        if ($manifest.version -eq 3) {
            [ordered]@{image_sha256=$package.system.sha256; components_verified=$requirements.Paths.Count;
                formatting_verified=$true; flushes=$disk.Flushes; physical_access=$false} | ConvertTo-Json |
                Set-Content -LiteralPath (Join-Path $out 'fresh-model.json')
        } elseif ($manager) {
            [ordered]@{image_sha256=$package.system.sha256; required_components=$requirements.Paths;
                formatting_verified=$true; mismatched_component_refused_before_write=$true;
                result=$result; physical_access=$false} | ConvertTo-Json -Depth 5 |
                Set-Content -LiteralPath (Join-Path $manager 'sony-fresh-required-check.json')
        }
    }
    $result | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $journal 'result.json') -Encoding utf8
    Write-Output 'Writer checked exact payload/clear ranges, publication order and readback on a simulated stream.'
} finally {
    $system.Dispose(); $metadata.Dispose(); $expectedSystem.Dispose(); $expectedMetadata.Dispose()
}
