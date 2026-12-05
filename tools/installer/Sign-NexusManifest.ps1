# Publisher-side only. Manager ships the public key.
param([string]$Manifest, [switch]$InitializeKey,
    [string]$KeyFile = (Join-Path $PSScriptRoot '../../private/package-signing/release-key.dpapi'))
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Security
$rsa = [Security.Cryptography.RSACryptoServiceProvider]::new(3072)
$rsa.PersistKeyInCsp = $false
$trust = Join-Path $PSScriptRoot 'nexus-release-public.xml'
try {
    if ($InitializeKey) {
        if ((Test-Path -LiteralPath $trust) -or (Test-Path -LiteralPath $KeyFile)) { throw 'A release signing identity already exists.' }
        $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($KeyFile)))
        $secret = $rsa.ExportCspBlob($true)
        try {
            $blob = [Security.Cryptography.ProtectedData]::Protect($secret,$null,'CurrentUser')
            $key = [IO.File]::Open($KeyFile,'CreateNew','Write','None')
            try { $key.Write($blob,0,$blob.Length) } finally { $key.Dispose() }
        } finally { [Array]::Clear($secret,0,$secret.Length) }
        [IO.File]::WriteAllText($trust,$rsa.ToXmlString($false))
        return
    }
    $secret = [Security.Cryptography.ProtectedData]::Unprotect([IO.File]::ReadAllBytes($KeyFile),$null,'CurrentUser')
    try { $rsa.ImportCspBlob($secret) } finally { [Array]::Clear($secret,0,$secret.Length) }
    if ($rsa.ToXmlString($false) -cne [IO.File]::ReadAllText($trust)) { throw 'Signing identity differs from the Manager trust key.' }
    $file = Get-Item -LiteralPath $Manifest
    $bytes = $rsa.SignData([IO.File]::ReadAllBytes($file.FullName),'SHA256')
    [IO.File]::WriteAllBytes([IO.Path]::ChangeExtension($file.FullName,'sig'),$bytes)
} finally { $rsa.Dispose() }
