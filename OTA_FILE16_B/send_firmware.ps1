[CmdletBinding()]
param(
    [string]$FilePath,
    [string]$OutputFile,
    [switch]$Corrupt,
    [switch]$SelfTest,
    [switch]$Force,
    [string]$FromElf = 'fromelf.exe'
)





$ErrorActionPreference = 'Stop'
function Get-Crc16([byte[]]$Bytes, [int]$Offset = 0, [int]$Count = -1) {
    if ($Count -lt 0) { $Count = $Bytes.Length - $Offset }
    [int]$crc = 65535
    for ($i = $Offset; $i -lt $Offset + $Count; $i++) {
        $crc = $crc -bxor ([int]$Bytes[$i] -shl 8)
        for ($bit = 0; $bit -lt 8; $bit++) {
            if (($crc -band 32768) -ne 0) { $crc = (($crc -shl 1) -bxor 4129) -band 65535 }
            else { $crc = ($crc -shl 1) -band 65535 }
        }
    }
    return $crc
}
function New-Header([byte[]]$Bytes) {
    if ($Bytes.Length -lt 1 -or $Bytes.Length -gt 49152) { throw 'Firmware size must be 1..49152 bytes.' }
    [byte[]]$h = New-Object byte[] 16
    $h[0]=0x4F; $h[1]=0x54; $h[2]=0x41; $h[3]=0x50
    $h[4]=1
    $h[6]=$Bytes.Length -band 255
    $h[7]=($Bytes.Length -shr 8) -band 255
    $crc=Get-Crc16 $Bytes
    $h[8]=$crc -band 255; $h[9]=($crc -shr 8) -band 255
    $h[10]=0; $h[11]=0x40; $h[12]=0; $h[13]=8
    $crc=Get-Crc16 $h 0 14
    $h[14]=$crc -band 255; $h[15]=($crc -shr 8) -band 255
    return ,$h
}
function New-Package([byte[]]$Bytes, [bool]$InjectError = $false) {
    $h=New-Header $Bytes
    [byte[]]$payload=$Bytes.Clone()
    if ($InjectError) { $payload[0]=$payload[0] -bxor 1 }
    $stream=New-Object IO.MemoryStream
    try {
        $stream.Write($h,0,$h.Length)
        for ($offset=0; $offset -lt $payload.Length; $offset+=$count) {
            $count=[Math]::Min(240,$payload.Length-$offset)
            $stream.Write($payload,$offset,$count)
            $crc=Get-Crc16 $payload $offset $count
            $stream.WriteByte([byte]($crc -band 255))
            $stream.WriteByte([byte](($crc -shr 8) -band 255))
        }
        return ,$stream.ToArray()
    } finally { $stream.Dispose() }
}
function Read-Package([byte[]]$Package) {
    if ($Package.Length -lt 19) { throw 'Truncated package.' }
    if ($Package[0] -ne 0x4F -or $Package[1] -ne 0x54 -or $Package[2] -ne 0x41 -or $Package[3] -ne 0x50 -or
        $Package[4] -ne 1 -or $Package[5] -ne 0 -or $Package[10] -ne 0 -or $Package[11] -ne 0x40 -or
        $Package[12] -ne 0 -or $Package[13] -ne 8) { throw 'Wrong package format or target.' }
    if ((Get-Crc16 $Package 0 14) -ne ($Package[14]+256*$Package[15])) { throw 'Header CRC mismatch.' }
    $length=$Package[6]+256*$Package[7]
    if ($length -lt 1 -or $length -gt 49152) { throw 'Invalid length.' }
    $expected=16+$length+2*[int][Math]::Ceiling($length/240.0)
    if ($Package.Length -ne $expected) { throw 'Package length mismatch.' }
    [byte[]]$result=New-Object byte[] $length
    $source=16
    for ($offset=0; $offset -lt $length; $offset+=$count) {
        $count=[Math]::Min(240,$length-$offset)
        if ((Get-Crc16 $Package $source $count) -ne ($Package[$source+$count]+256*$Package[$source+$count+1])) { throw 'Block CRC mismatch.' }
        [Array]::Copy($Package,$source,$result,$offset,$count)
        $source+=$count+2
    }
    if ((Get-Crc16 $result) -ne ($Package[8]+256*$Package[9])) { throw 'File CRC mismatch.' }
    return ,$result
}
if ($SelfTest) {
    if ((Get-Crc16 ([Text.Encoding]::ASCII.GetBytes('123456789'))) -ne 0x29B1) { throw 'CRC reference failed.' }
    foreach ($size in @(1,5,6,16,239,240,241,255,256,257,4095,4096,4097,10496,49152)) {
        [byte[]]$data=New-Object byte[] $size
        for ($i=0; $i -lt $size; $i++) { $data[$i]=($i -bxor ($i -shr 8)) -band 255 }
        $pkg=New-Package $data
        $decoded=Read-Package $pkg
        if ([Convert]::ToBase64String($decoded) -ne [Convert]::ToBase64String($data)) { throw 'Payload roundtrip failed.' }
    }
    foreach ($size in @(0,49153)) {
        $rejected=$false
        try { $null=New-Package (New-Object byte[] $size) } catch { $rejected=$true }
        if (-not $rejected) { throw 'Invalid size accepted.' }
    }
    foreach ($case in @('header','payload','crc','truncated','extra','wholefile')) {
        [byte[]]$data=[Text.Encoding]::ASCII.GetBytes('STM32_UART_FLASH')
        [byte[]]$bad=New-Package $data
        switch ($case) {
            'header' { $bad[6]=$bad[6] -bxor 1 }
            'payload' { $bad[16]=$bad[16] -bxor 1 }
            'crc' { $bad[$bad.Length-1]=$bad[$bad.Length-1] -bxor 1 }
            'truncated' { $bad=$bad[0..($bad.Length-2)] }
            'extra' { $bad=$bad+[byte]0 }
            'wholefile' { $bad=New-Package $data $true }
        }
        $rejected=$false
        try { $null=Read-Package $bad } catch { $rejected=$true }
        if (-not $rejected) { throw ('Invalid package accepted: '+$case) }
    }
    Write-Host 'SELFTEST PASS: headers, block/file CRC, bounds, malformed packages. No serial port used.'
    return
}
if (-not $FilePath) { $FilePath=Read-Host 'Source .bin or Keil .axf path' }
$resolved=(Resolve-Path -LiteralPath $FilePath.Trim('"')).Path
if ([IO.Path]::GetExtension($resolved) -ieq '.axf') {
    if (-not (Test-Path -LiteralPath $FromElf -PathType Leaf)) {
        $fromElfCommand = Get-Command $FromElf -ErrorAction SilentlyContinue
        if (-not $fromElfCommand) { throw 'fromelf.exe not found; use -FromElf with its full path or select a .bin.' }
        $FromElf = $fromElfCommand.Source
    }
    $binaryTemp=[IO.Path]::GetTempFileName()
    try {

        $arguments = '--bin --output "' + $binaryTemp + '" "' + $resolved + '"'
        $process = Start-Process -FilePath $FromElf -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru
        if ($process.ExitCode -ne 0) { throw ('AXF conversion failed: exit ' + $process.ExitCode) }
        [byte[]]$image=[IO.File]::ReadAllBytes($binaryTemp)
    } finally { Remove-Item -LiteralPath $binaryTemp -Force -ErrorAction SilentlyContinue }
} elseif ([IO.Path]::GetExtension($resolved) -ieq '.bin') {
    [byte[]]$image=[IO.File]::ReadAllBytes($resolved)
} else { throw 'Choose .bin or .axf; do not select .hex or an existing .ota.' }
[byte[]]$package=New-Package $image $Corrupt.IsPresent
if (-not $Corrupt) { $null=Read-Package $package }
if (-not $OutputFile) {
    $name=if ($Corrupt) { 'firmware_bad.ota' } else { 'firmware_update.ota' }
    $OutputFile=Join-Path $PSScriptRoot $name
}
$destination=[IO.Path]::GetFullPath($OutputFile)
if ($destination -ieq $resolved) { throw 'Output must not overwrite the source file.' }
if ([IO.Path]::GetExtension($destination) -ine '.ota') { throw 'Use .ota as the output extension.' }
if ((Test-Path -LiteralPath $destination) -and -not $Force) { throw 'Output already exists. Choose another -OutputFile or add -Force.' }
[IO.File]::WriteAllBytes($destination,$package)
Write-Host ('PACKAGE: '+$destination)
Write-Host ('Firmware={0} bytes, package={1} bytes, firmware CRC=0x{2:X4}' -f $image.Length,$package.Length,(Get-Crc16 $image))
if ($Corrupt) { Write-Host 'Intentional whole-file CRC error: use only to test rejection.' }
Write-Host 'Now close this script. Use a serial terminal: 9600 8N1, no flow control, SEND FILE as raw binary.'
Write-Host 'Wait for B READY, then send the .ota once. Do not send U or a length first.'
