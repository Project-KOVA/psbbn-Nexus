param([switch]$MovieHistory)
$ErrorActionPreference='Stop'
$root=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$out=Join-Path $root 'build/nexus-manager-compat'
$resources=Join-Path $root 'build/nexus-manager/win-unpacked/resources/nexus-installer'
$files='HddImageWriter.cs','NexusDiskGeometry.cs','ExfatFormat.cs','BlankHddWriter.cs','ArchiveCapture.cs','UpdateCapture.cs','Ext2Update.cs','NexusUpdateWriter.cs'
Add-Type -Path @($files | ForEach-Object {Join-Path $resources $_})
Add-Type -Path (Join-Path $PSScriptRoot 'NexusUpdateModel.cs'),(Join-Path $PSScriptRoot 'NexusMixedMovieBaseline.cs')
. (Join-Path $resources 'Nexus-PackageRequirements.ps1')
function Get-GuestHash($stream,$at,$path) {
    $fs=[NexusUpdate.Ext2]::new([NexusUpdate.Overlay]::new($stream),$at,532676608L)
    return $fs.ContentSha256($fs.Find($path))
}
function Assert-Rollback($model,$plan,$folder) {
    [NexusUpdate.Engine]::Rollback($model,(Join-Path $folder 'changed-blocks.nxj'))
    $overlay=[NexusUpdate.Overlay]::new($model)
    foreach ($row in $plan.Changes) {
        if ([Convert]::ToBase64String($overlay.Read($row.Offset,4096)) -cne [Convert]::ToBase64String($row.Before)) {throw 'Rollback content differs.'}
    }
}
$base=[IO.File]::OpenRead((Join-Path $root 'build/nexus-hdd-package-third-party-latest-v21/nexus-third-party-v21-system.img'))
$games=[IO.File]::OpenRead((Join-Path $root 'build/menu-repair-v01/hitachi/appearance.img'))
$movie=$null
$label=if ($MovieHistory) {'movie'} else {'v21'}
try {
    $baseline=$base
    if ($MovieHistory) {
        $movie=[IO.File]::OpenRead((Join-Path $root 'build/sony-movie-refresh-v01/package/nexus-sony-movie-refresh-v01-system.img'))
        $baseline=[NexusMixedMovieBaseline]::new($base,$movie)
    }
    $model=[NexusUpdateModel]::new($baseline,$games,[NexusInstall.DiskGeometry]::GameOffset)
    $null=[NexusArchiveCapture.Reader]::SurveyInstalled($model,$model.Length)
    $record=@()
    foreach ($letter in 'A','B') {
        $folder=Join-Path $out $letter
        $manifest=Join-Path $folder 'nexus-package.json'
        $doc=Get-Content -Raw -LiteralPath $manifest | ConvertFrom-Json
        $req=Get-NexusPackageRequirements $doc $manifest (Get-FileHash $manifest).Hash update
        $src=[IO.File]::OpenRead((Join-Path $folder $doc.system.name))
        $work=Join-Path $out ('journal-'+[Guid]::NewGuid().ToString('N'))
        try {
            $launcher=Get-GuestHash $model 4299161600L '/etc/rc.d/rc.bn'
            $rule=$doc.required.components | Where-Object path -eq '/etc/rc.d/rc.bn'
            if ($rule.previousSha256 -cnotcontains $launcher) {throw "Missing release-history predecessor $launcher."}
            if ($letter -eq 'B') {
                if ($launcher -cne $launcherA) {throw 'A to B predecessor mismatch.'}
                $saved=$model.Blocks[$launcherBlock]
                $unknown=[byte[]]$saved.Clone()
                $unknown[8]=$unknown[8] -bxor 1
                $model.Blocks[$launcherBlock]=$unknown
                $writes=$model.Writes
                $pin=Get-GuestHash $model 4299161600L '/etc/rc.d/rc.bn'
                try { $null=[NexusUpdate.Engine]::Build($src,$model,$doc.system.sha256,$req); throw 'Unknown launcher accepted.' }
                catch { if ($_.Exception.Message -notlike "*no upgrade path*/etc/rc.d/rc.bn*$pin*") {throw} }
                if ($model.Writes -ne $writes) {throw 'Rejected update wrote data.'}
                $model.Blocks[$launcherBlock]=$saved
            }
            $plan=[NexusUpdate.Engine]::Build($src,$model,$doc.system.sha256,$req)
            if (!$plan.RootLauncherUpdated -or $plan.KernelUpdated -or $plan.UpdatedFiles -notcontains '/bn/nexus/programs/release-notes.txt') {throw 'Unexpected update plan.'}
            foreach ($row in $plan.Changes) {
                $allowed=$false
                foreach ($at in 4299161600L,4836032512L,5372903424L) {
                    if ($row.Offset -ge $at -and $row.Offset+4096 -le $at+532676608L) {$allowed=$true}
                }
                if (!$allowed) {throw "Unexpected write at $($row.Offset)."}
            }
            [NexusUpdate.Engine]::Apply($model,$plan,$work)
            $note=$doc.required.components | Where-Object path -eq '/bn/nexus/programs/release-notes.txt'
            if ((Get-GuestHash $model 4836032512L $note.path) -cne $note.sha256) {throw 'New component readback differs.'}
            $default='/bn/nexus/appearance/state/manager-test-default'
            if ($letter -eq 'A') {
                $defaultA=Get-GuestHash $model 4836032512L $default
                $launcherA=$rule.sha256
                $rows=@($plan.Changes | Where-Object {$_.Offset -ge 4299161600L -and $_.Offset -lt 4299161600L+532676608L -and [Text.Encoding]::ASCII.GetString($_.After).Contains('Nexus compatibility release A')})
                if ($rows.Count -ne 1) {throw 'Missing A launcher block.'}
                $launcherBlock=$rows[0].Offset
            } elseif ((Get-GuestHash $model 4836032512L $default) -cne $defaultA) {throw 'Existing user preference overwritten.'}
            $repeat=[NexusUpdate.Engine]::Build($src,$model,$doc.system.sha256,$req)
            if ($repeat.Changes.Count) {throw 'Repeat update changed blocks.'}
            Assert-Rollback $model $plan $work
            if ($letter -eq 'A') { [NexusUpdate.Engine]::Apply($model,$plan,($work+'-again')) }
            $record += [ordered]@{release=$letter; system_sha256=$doc.system.sha256; installed_predecessor=$launcher;
                changed_bytes=$plan.ChangedBytes; changed_files=$plan.UpdatedFiles.Length; repeat_blocks=0; rollback_verified=$true}
        } finally { $src.Dispose() }
    }
    [ordered]@{baseline=$label; releases=$record; unknown_launcher_writes=0; exfat_writes=0; runtime_writes=0;
        user_default_preserved=$true; physical_access=$false} | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $out ("update-"+$label+".json"))
} finally {
    if ($movie) { $movie.Dispose() }
    $base.Dispose(); $games.Dispose()
}
