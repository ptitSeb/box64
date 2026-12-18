[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Position = 0)]
    [ValidateSet('Status', 'Install', 'Restore')]
    [string]$Action = 'Status',

    [ValidateSet('x64', 'x86')]
    [string]$Architecture = 'x64',

    [string]$DllPath
)

$ErrorActionPreference = 'Stop'

if ([Environment]::OSVersion.Platform -ne 'Win32NT' -or
    !(Get-CimInstance -ClassName Win32_Processor -Filter 'Architecture = 12' -Property Architecture)) {
    throw 'This tool requires Windows on Arm.'
}

$selector = 'amd64'
$dllName = 'Box64EC.dll'
$machine = 0x8664
$stock = $null
if ($Architecture -eq 'x86') {
    $selector = 'x86'
    $dllName = 'WOWBox64.dll'
    $machine = 0xaa64
    $stock = 'xtajit.dll'
}

$registryPath = "SOFTWARE\Microsoft\Wow64\$selector"
$systemDirectory = if ([Environment]::Is64BitProcess) { 'System32' } else { 'Sysnative' }
$destination = Join-Path (Join-Path $env:windir $systemDirectory) $dllName
$registry = [Microsoft.Win32.RegistryKey]::OpenBaseKey('LocalMachine', 'Registry64')
$hybridPath = "$registryPath\xtajit"
$hybridValue = 'LoadCHPEBinaries'
$hybridBackup = 'Box64OriginalLoadCHPEBinaries'

function Disable-X86HybridDlls($selectorKey) {
    $options = $registry.OpenSubKey($hybridPath, $true)
    try {
        if ($null -eq $selectorKey.GetValue($hybridBackup)) {
            $original = if ($null -eq $options) { 'MissingKey' } else {
                $value = $options.GetValue($hybridValue)
                if ($null -eq $value) { 'MissingValue' } else {
                    if ($options.GetValueKind($hybridValue) -ne 'DWord') {
                        throw "$hybridValue is not a DWORD. Its value has not been changed."
                    }
                    [string]$value
                }
            }
            $selectorKey.SetValue($hybridBackup, $original, 'String')
        }
        if ($null -eq $options) { $options = $registry.CreateSubKey($hybridPath) }
        $options.SetValue($hybridValue, 0, 'DWord')
    } finally {
        if ($null -ne $options) { $options.Dispose() }
    }
}

function Restore-X86HybridDlls($selectorKey) {
    $original = $selectorKey.GetValue($hybridBackup)
    if ($null -eq $original) { return }
    $options = $registry.OpenSubKey($hybridPath, $true)
    try {
        if ($original -in 'MissingKey', 'MissingValue') {
            if ($null -ne $options) { $options.DeleteValue($hybridValue, $false) }
        } else {
            if ($null -eq $options) { $options = $registry.CreateSubKey($hybridPath) }
            $options.SetValue($hybridValue, [int]$original, 'DWord')
        }
        $removeKey = $original -eq 'MissingKey' -and $null -ne $options -and
            $options.SubKeyCount -eq 0 -and $options.ValueCount -eq 0
    } finally {
        if ($null -ne $options) { $options.Dispose() }
    }
    if ($removeKey) { $registry.DeleteSubKey($hybridPath, $false) }
    $selectorKey.DeleteValue($hybridBackup, $false)
}

try {
    $current = $null
    $hybridSaved = $false
    $key = $registry.OpenSubKey($registryPath)
    if ($null -ne $key) {
        try {
            $current = $key.GetValue('')
            $hybridSaved = $Architecture -eq 'x86' -and $null -ne $key.GetValue($hybridBackup)
        } finally {
            $key.Dispose()
        }
    }

    if ($Action -eq 'Status') {
        [pscustomobject]@{
            Architecture = $Architecture
            RegistryKey = "HKLM\$registryPath"
            Emulator = if ($null -eq $current) { '(Windows default)' } else { $current }
        }
        return
    }

    if ($Action -eq 'Restore' -and $current -eq $stock -and !$hybridSaved) {
        Write-Output "The Windows default is already selected for $Architecture."
        return
    }
    if ($current -ne $stock -and $current -ne $dllName) {
        throw "The $Architecture selector has an unexpected value '$current'. Check HKLM\$registryPath before switching it."
    }

    if ($Action -eq 'Install') {
        if (!$DllPath) {
            $DllPath = Join-Path $PSScriptRoot "..\build-woa\native\$dllName"
        }
        $source = Get-Item -LiteralPath $DllPath
        $reader = [System.IO.BinaryReader]::new([System.IO.File]::OpenRead($source.FullName))
        try {
            if ($reader.BaseStream.Length -lt 88 -or $reader.ReadUInt16() -ne 0x5a4d) {
                throw "$($source.FullName) is not a PE DLL."
            }
            $reader.BaseStream.Position = 60
            $peOffset = $reader.ReadUInt32()
            $stub = [System.Text.Encoding]::ASCII.GetString($reader.ReadBytes(16))
            if ($stub -eq 'Wine builtin DLL') {
                throw 'Build the DLL with -DWOA=ON.'
            }
            if ($peOffset -lt 64 -or $peOffset -gt ($reader.BaseStream.Length - 24)) {
                throw "$($source.FullName) has an invalid PE header."
            }
            $reader.BaseStream.Position = $peOffset
            if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne $machine) {
                throw "$($source.FullName) does not match the $Architecture emulator."
            }
            $reader.BaseStream.Position = $peOffset + 22
            if (($reader.ReadUInt16() -band 0x2000) -eq 0) {
                throw "$($source.FullName) is not a DLL."
            }
            if ($Architecture -eq 'x64') {
                $reader.BaseStream.Position = $peOffset + 6
                $sectionCount = $reader.ReadUInt16()
                $reader.BaseStream.Position = $peOffset + 20
                $optionalSize = $reader.ReadUInt16()
                $optionalOffset = $peOffset + 24
                $sectionOffset = $optionalOffset + $optionalSize
                if ($optionalSize -lt 200 -or $sectionOffset + 40 * $sectionCount -gt $reader.BaseStream.Length) {
                    throw "$($source.FullName) has an invalid PE header."
                }
                $reader.BaseStream.Position = $optionalOffset
                if ($reader.ReadUInt16() -ne 0x20b) {
                    throw "$($source.FullName) does not have an ARM64EC header."
                }
                $reader.BaseStream.Position = $optionalOffset + 192
                $loadConfigRva = $reader.ReadUInt32()
                $loadConfigSize = $reader.ReadUInt32()
                $metadata = 0
                for ($section = 0; $loadConfigSize -ge 208 -and $section -lt $sectionCount; $section++) {
                    $reader.BaseStream.Position = $sectionOffset + 40 * $section + 12
                    $sectionRva = $reader.ReadUInt32()
                    $rawSize = $reader.ReadUInt32()
                    $rawOffset = $reader.ReadUInt32()
                    $offsetInSection = [long]$loadConfigRva - $sectionRva
                    $configOffset = [long]$rawOffset + $offsetInSection
                    if ($offsetInSection -ge 0 -and $offsetInSection + 208 -le $rawSize -and
                        $configOffset + 208 -le $reader.BaseStream.Length) {
                        $reader.BaseStream.Position = $configOffset + 200
                        $metadata = $reader.ReadUInt64()
                        break
                    }
                }
                if (!$metadata) {
                    throw "$($source.FullName) does not contain ARM64EC metadata."
                }
            }
        } finally {
            $reader.Dispose()
        }

        $alreadyCopied = (Test-Path -LiteralPath $destination -PathType Leaf) -and
            (Get-FileHash -LiteralPath $source.FullName).Hash -eq (Get-FileHash -LiteralPath $destination).Hash
        if ($current -eq $dllName -and (Test-Path -LiteralPath $destination -PathType Leaf)) {
            if ($alreadyCopied -and ($Architecture -ne 'x86' -or $hybridSaved)) {
                Write-Output "$dllName is already selected for $Architecture."
                return
            }
            if (!$alreadyCopied) {
                throw "Restore the Windows default for $Architecture before updating the selected DLL."
            }
        }
        $operation = if ($alreadyCopied) { "Select the installed $dllName" } else {
            "Copy $($source.FullName) to $destination and select $dllName"
        }
    } else {
        $operation = "Restore the Windows default for $Architecture"
    }
    if ($Architecture -eq 'x86') {
        $operation += if ($Action -eq 'Install') { ' and disable hybrid x86 DLLs' } else {
            ' and restore the previous hybrid x86 DLL setting'
        }
    }

    if (!$PSCmdlet.ShouldProcess("HKLM\$registryPath", $operation)) {
        return
    }
    $identity = [System.Security.Principal.WindowsIdentity]::GetCurrent()
    try {
        $principal = [System.Security.Principal.WindowsPrincipal]::new($identity)
        if (!$principal.IsInRole([System.Security.Principal.WindowsBuiltInRole]::Administrator)) {
            throw 'Run Install or Restore from an elevated PowerShell window.'
        }
    } finally {
        $identity.Dispose()
    }

    if ($Action -eq 'Install' -and !$alreadyCopied) {
        Copy-Item -LiteralPath $source.FullName -Destination $destination -Force
    }
    $key = $registry.CreateSubKey($registryPath)
    try {
        if ($Action -eq 'Install') {
            if ($Architecture -eq 'x86') {
                try {
                    Disable-X86HybridDlls $key
                    $key.SetValue('', $dllName, 'String')
                } catch {
                    if (!$hybridSaved) { Restore-X86HybridDlls $key }
                    throw
                }
            } else {
                $key.SetValue('', $dllName, 'String')
            }
        } elseif ($null -eq $stock) {
            $key.DeleteValue('', $false)
        } else {
            $key.SetValue('', $stock, 'String')
            Restore-X86HybridDlls $key
        }
    } finally {
        $key.Dispose()
    }
    Write-Output 'Start a fresh guest process to test the change.'
} finally {
    $registry.Dispose()
}
