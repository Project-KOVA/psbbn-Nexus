param([string]$OutputDirectory,[switch]$PreviewCleanup)
$ErrorActionPreference='Stop'
$root=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
Add-Type -Path @('tools/HddImageWriter.cs','tools/installer/NexusDiskGeometry.cs','tools/installer/ExfatFormat.cs','tools/installer/BlankHddWriter.cs','tools/ArchiveCapture.cs','tools/installer/UpdateCapture.cs','tools/installer/Ext2Update.cs','tools/installer/NexusUpdateWriter.cs')
Add-Type -Path (Join-Path $PSScriptRoot 'NexusUpdateModel.cs')
$out=if($OutputDirectory){[IO.Path]::GetFullPath($OutputDirectory)}elseif($PreviewCleanup){Join-Path $root 'build/nexus-update-preview-cleanup-v01'}else{Join-Path $root 'build/nexus-update-writer-v01'}
if(!$out.StartsWith($root+'\build\')){throw 'Model output must stay in the project build directory.'}
$null=New-Item -ItemType Directory -Force $out
$package=if($PreviewCleanup){'build/nexus-hdd-package-third-party-latest-v03'}else{'build/nexus-hdd-package-v01'}
$manifest=Get-Content (Join-Path $package 'nexus-package.json') -Raw|ConvertFrom-Json
$sourcePath=Join-Path $package $manifest.system.name
$baselinePath=if($PreviewCleanup){$sourcePath}else{'build/sonic-hitachi-v24/candidate.img'}
$source=[IO.File]::OpenRead((Join-Path $root $sourcePath))
$baseline=[IO.File]::OpenRead((Join-Path $root $baselinePath))
try {
    $disk=[NexusUpdateModel]::new($baseline)
    $boot=[byte[]]::new(4096)
    if($disk.Read($boot,0,$boot.Length) -ne $boot.Length){throw 'Short fixture MBR read.'}
    $gameOffset=[NexusInstall.DiskGeometry]::GameOffset
    [Array]::Copy([BitConverter]::GetBytes([uint32](($disk.Length-$gameOffset)/512)),0,$boot,490,4)
    $checksum=0L
    for($at=4;$at -lt 1024;$at+=4){$checksum+=[BitConverter]::ToUInt32($boot,$at)}
    [Array]::Copy([BitConverter]::GetBytes([uint32]($checksum -band 0xffffffffL)),0,$boot,0,4)
    $disk.Blocks.Add(0,$boot)
    $template=[IO.File]::OpenRead((Join-Path $root (Join-Path $package 'exfat-metadata.bin')))
    try{$metadata=[NexusInstall.ExfatFormat]::CreateMetadata($template,$disk.Length,123)}finally{$template.Dispose()}
    $gameBoot=[byte[]]::new(4096)
    [Array]::Copy($metadata,$gameBoot,$gameBoot.Length)
    $disk.Blocks.Add($gameOffset,$gameBoot)
    $survey=[NexusArchiveCapture.Reader]::SurveyInstalled($disk,$disk.Length)
    if($survey -notmatch [string]($disk.Length-$gameOffset)){throw 'Existing game volume geometry was not accepted.'}
    try{[NexusArchiveCapture.Reader]::SurveyInstalled($disk,160041885696L);throw 'Out-of-bounds game volume accepted.'}
    catch{if($_ -notmatch 'extends beyond'){throw}}
    $setup=[NexusUpdate.Overlay]::new($disk)
    $old=[NexusUpdate.Ext2]::new($setup,[NexusUpdate.Engine]::Dashboard,[NexusUpdate.Engine]::DashboardBytes)
    $new=[NexusUpdate.Ext2]::new([NexusUpdate.Overlay]::new($source),[NexusUpdate.Engine]::Dashboard,[NexusUpdate.Engine]::DashboardBytes)
    $pin=$manifest.system.sha256
    if($PreviewCleanup){
        $dashboard=[NexusUpdate.Engine]::Dashboard
        $dashboardBytes=[NexusUpdate.Engine]::DashboardBytes
        $flag='/bn/nexus/vmc/create-preview.cap'
        $backing='/bn/nexus/vmc/vmc-test.exfat'
        $fixture=[NexusUpdate.Entry]::new(); $fixture.Inode=[byte[]]::new(128); $fixture.Inode[0]=0xa4; $fixture.Inode[1]=0x81
        $original=[IO.File]::ReadAllBytes((Join-Path $root 'build/vmc-assets-v01/contiguous-exfat.bin'))
        $null=$old.Install($flag,$fixture,[Text.Encoding]::ASCII.GetBytes("Nexus VMC Preview 05`n"))
        $null=$old.Install($backing,$fixture,$original)
        $settings='/bn/nexus/game-settings'
        $old.Directory($settings,$new.Find('/bn/nexus'))
        $saved=@('/bn/nexus/vmc/user-save.vmc','/bn/nexus/library/games.nxc','/bn/nexus/library/ps1/catalog.nxp',"$settings/user-choice")
        foreach($file in $saved){$null=$old.Install($file,$fixture,[Text.Encoding]::ASCII.GetBytes("Saved $file"))}
        $old.Finish()
        foreach($c in $setup.Changes()){$disk.Position=$c.Offset;$disk.Write($c.After,0,4096)}
        $disk.Writes=0
        $plan=[NexusUpdate.Engine]::Build($source,$disk,$pin)
        if($disk.Writes -or ($plan.RemovedFiles -join ',') -cne "$flag,$backing" -or $plan.UpdatedFiles.Count){throw 'Unexpected preview cleanup plan.'}
        foreach($c in $plan.Changes){if($c.Offset -lt $dashboard -or $c.Offset+4096 -gt $dashboard+$dashboardBytes){throw 'Cleanup changes escaped the dashboard.'}}
        $journal=Join-Path $out 'apply'
        [NexusUpdate.Engine]::Apply($disk,$plan,$journal)
        $edited=[NexusUpdate.Overlay]::new($disk)
        $merged=[NexusUpdate.Ext2]::new($edited,$dashboard,$dashboardBytes)
        if($merged.Find($flag) -or $merged.Find($backing)){throw 'Retired preview file still exists.'}
        foreach($file in $saved){if([Text.Encoding]::ASCII.GetString($merged.Content($merged.Find($file))) -cne "Saved $file"){throw "Saved data changed: $file"}}
        $disk.Export($dashboard,$dashboardBytes,(Join-Path $out 'dashboard.ext2'))
        [NexusUpdate.Engine]::Rollback($disk,(Join-Path $journal 'changed-blocks.nxj'))
        $rolledBack=[NexusUpdate.Overlay]::new($disk)
        foreach($c in $plan.Changes){if([Convert]::ToBase64String($rolledBack.Read($c.Offset,4096)) -cne [Convert]::ToBase64String($c.Before)){throw 'Cleanup rollback mismatch.'}}
        [NexusUpdate.Engine]::Apply($disk,$plan,(Join-Path $out 'repeat-apply'))
        $edited=[NexusUpdate.Overlay]::new($disk)
        $merged=[NexusUpdate.Ext2]::new($edited,$dashboard,$dashboardBytes)
        $original[4096]=$original[4096] -bxor 1
        $null=$merged.Install($backing,$fixture,$original)
        $merged.Finish()
        foreach($c in $edited.Changes()){$disk.Position=$c.Offset;$disk.Write($c.After,0,4096)}
        $repeat=[NexusUpdate.Engine]::Build($source,$disk,$pin)
        if($repeat.Changes.Count -or $repeat.RemovedFiles.Count){throw 'Repeat cleanup would change a modified preview backing.'}
        [ordered]@{passed=$true;physical_access=$false;removed=$plan.RemovedFiles;dashboard_blocks=$plan.Changes.Count;saved_data_verified=$saved;modified_backing_preserved=$true;rollback_verified=$true}|ConvertTo-Json|Set-Content (Join-Path $out 'result.json')
        Write-Output "Preview cleanup model passed. $($plan.Changes.Count) dashboard blocks. No physical access."
        return
    }
    foreach($path in '/bn/nexus','/bn/nexus/appearance','/bn/nexus/appearance/state','/bn/nexus/library','/bn/nexus/library/ps1','/bn/nexus/game-settings'){
        $template=$new.Find($path);if($null -eq $template){$template=$new.Find('/bn/nexus')};$old.Directory($path,$template)
    }
    $fixture=[NexusUpdate.Entry]::new();$fixture.Inode=[byte[]]::new(128);$fixture.Inode[0]=0xa4;$fixture.Inode[1]=0x81
    foreach($path in '/bn/nexus/library/games.nxc','/bn/nexus/library/ps1/catalog.nxp','/bn/nexus/game-settings/PP.NEXUS.SLUS_207.18'){
        $null=$old.Install($path,$fixture,[Text.Encoding]::ASCII.GetBytes('saved user fixture '+$path))
    }
    $choice='/bn/nexus/appearance/state/wallpaper-layers'
    $null=$old.Install($choice,$new.Find($choice),[Text.Encoding]::ASCII.GetBytes('../wallpapers/original'))
    $old.Finish()
    foreach($c in $setup.Changes()){$disk.Position=$c.Offset;$disk.Write($c.After,0,4096)}
    $disk.Writes=0
    $initial=@{};foreach($key in $disk.Blocks.Keys){$initial[$key]=$disk.Blocks[$key].Clone()}
    $plan=[NexusUpdate.Engine]::Build($source,$disk,$pin)
    if($disk.Writes -ne 0){throw 'Planning wrote target data.'}
    if($plan.UpdatedFiles.Count -lt 80 -or $plan.RuntimeOffset -eq [NexusUpdate.Engine]::Runtime){throw 'Expected program merge and a separate shared runtime, preserving Sonic.'}
    foreach($path in '/bn/nexus/library/games.nxc','/bn/nexus/library/ps1/catalog.nxp','/bn/nexus/game-settings/PP.NEXUS.SLUS_207.18',$choice){if($plan.UpdatedFiles -contains $path){throw "Saved state overwritten $path"}}
    foreach($c in $plan.Changes){if($c.Offset -ge 7516192768){throw 'Write beyond the system prefix.'}}
    [NexusUpdate.Engine]::Apply($disk,$plan,(Join-Path $out 'apply'))
    $survey=[NexusArchiveCapture.Reader]::SurveyInstalled($disk,$disk.Length)
    if($survey -notmatch '17 APA headers'){throw 'Original title must remain alongside the new shared runtime.'}
    if([Convert]::ToBase64String($disk.Blocks[$gameOffset]) -cne [Convert]::ToBase64String($gameBoot)){throw 'Update changed the game boot sector.'}
    $merged=[NexusUpdate.Ext2]::new([NexusUpdate.Overlay]::new($disk),[NexusUpdate.Engine]::Dashboard,[NexusUpdate.Engine]::DashboardBytes)
    if([Text.Encoding]::ASCII.GetString($merged.Content($merged.Find($choice))) -ne '../wallpapers/original'){throw 'Wallpaper choice changed.'}
    $disk.Export([NexusUpdate.Engine]::Dashboard,[NexusUpdate.Engine]::DashboardBytes,(Join-Path $out 'dashboard.ext2'))
    $disk.Export($plan.RuntimeOffset,[NexusUpdate.Engine]::RuntimeBytes,(Join-Path $out 'runtime.pfs'))
    $again=[NexusUpdate.Engine]::Build($source,$disk,$pin)
    if($again.Changes.Count -ne 0){throw "Repeated update should have no changes, got $($again.Changes.Count)."}
    [NexusUpdate.Engine]::Rollback($disk,(Join-Path $out 'apply/changed-blocks.nxj'))
    foreach($c in $plan.Changes){$actual=[NexusUpdate.Overlay]::new($disk).Read($c.Offset,4096);if([Convert]::ToBase64String($actual) -cne [Convert]::ToBase64String($c.Before)){throw 'Rollback mismatch.'}}
    $disk.Writes=0;$disk.FailWrite=5
    try{[NexusUpdate.Engine]::Apply($disk,$plan,(Join-Path $out 'failure'));throw 'Expected partial write failure.'}catch{if($_ -notmatch 'Injected partial write'){throw}}
    if(!(Test-Path (Join-Path $out 'failure/rollback-verified.flag'))){throw 'Automatic rollback missing.'}
    $disk.FailWrite=-1;$disk.Writes=0
    $changed=$plan.Changes[$plan.Changes.Count-1];$mutated=[byte[]]$changed.Before.Clone();$mutated[3000]=$mutated[3000] -bxor 255
    $disk.Position=$changed.Offset;$disk.Write($mutated,0,4096);$disk.Writes=0
    try{[NexusUpdate.Engine]::Apply($disk,$plan,(Join-Path $out 'refusal'));throw 'Changed target accepted.'}catch{if($_ -notmatch 'Target changed'){throw}}
    if($disk.Writes){throw 'Changed target caused writes.'}
    try{[NexusUpdate.Engine]::Rollback($disk,(Join-Path $out 'apply/changed-blocks.nxj'));throw 'Unrelated rollback target accepted.'}catch{if($_ -notmatch 'unrelated changes'){throw}}
    if($disk.Writes){throw 'Rollback refusal wrote data.'}
    [ordered]@{passed=$true;physical_access=$false;files=$plan.UpdatedFiles;changed_blocks=$plan.Changes.Count;changed_bytes=$plan.ChangedBytes;runtime_offset=$plan.RuntimeOffset;survey=$survey;preserves=@('settings','PS1 and PS2 saved catalog fixtures','old Sonic title','catalog filesystem','exFAT games and saves');checks=@('in-memory plan only','apply and changed-range readbacks','no changes on repeated apply','journal rollback','partial-write automatic rollback','changed-target refusal before writes','unrelated rollback refusal')}|ConvertTo-Json -Depth 5|Set-Content (Join-Path $out 'result.json')
    Write-Output "Update model passed $($plan.UpdatedFiles.Count) files, $($plan.Changes.Count) changed blocks. No physical access."
}finally{$source.Dispose();$baseline.Dispose()}
