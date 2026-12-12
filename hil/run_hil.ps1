# hil\run_hil.ps1
# Flash an ELF over SWD and capture the serial output on COM3.
# Flash and capture are started in the SAME invocation so that no boot output
# is lost (lesson recorded in docs\rtos_testing_report.md §5.1).
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File hil\run_hil.ps1 -Elf <path> -Tag <name> `
#       -Seconds 60 -Terminator 'BM\|DONE' [-ReplyOn 'ST\|ISR\|ARM' -Reply 'X']
param(
    [Parameter(Mandatory = $true)][string] $Elf,
    [Parameter(Mandatory = $true)][ValidatePattern('\A[A-Za-z0-9_.-]+\z')][string] $Tag,
    [ValidateRange(1,2147483647)][int] $Seconds = 60,
    [string] $Terminator = '',
    [string] $ReplyOn = '',
    [string] $Reply = 'X',
    [string] $Port = 'COM3',
    [int]    $Baud = 115200,
    [ValidatePattern('^[A-Fa-f0-9]{24}$')][string] $Probe,
    [string] $OutDir = '',
    [switch] $NoFlash,
    [switch] $ReviewWitness,
    [switch] $AllowFailures,
    [switch] $LiveLog
)
$ErrorActionPreference = 'Stop'

$CLI = 'E:\ST\STM32CubeIDE_1.13.2\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.cubeprogrammer.win32_2.1.100.202311100844\tools\bin\STM32_Programmer_CLI.exe'
if ($OutDir -eq '') { $OutDir = Join-Path $PSScriptRoot 'logs' }
if (-not (Test-Path $OutDir)) { New-Item -ItemType Directory -Path $OutDir | Out-Null }
. (Join-Path $PSScriptRoot 'serial_capture.ps1')
$OutDir = (Resolve-Path -LiteralPath $OutDir).Path
$log = Join-Path $OutDir "log_$Tag.txt"
$rawPath = Join-Path $OutDir "uart_$Tag.bin"
$timeline = Join-Path $OutDir "chunks_$Tag.csv"
$meta = Join-Path $OutDir "run_$Tag.json"
$report = Join-Path $OutDir "compare_$Tag.json"
$elfPath = (Resolve-Path -LiteralPath $Elf).Path
$started = (Get-Date).ToString('o')
$firmwareHash = (Get-FileHash -LiteralPath $elfPath -Algorithm SHA256).Hash
if ($ReviewWitness) {
    if (-not $Probe -or $NoFlash -or $AllowFailures) {
        throw 'ReviewWitness requires an explicit probe and a verified flash, without AllowFailures'
    }
    foreach ($path in @($log,$meta,$report,$rawPath,$timeline,
            "$OutDir/firmware_$Tag.elf","$OutDir/flash_$Tag.txt",
            "$OutDir/witness_$Tag.bin","$OutDir/swd_$Tag.txt")) {
        if (Test-Path -LiteralPath $path) { throw "Use a fresh tag: $path" }
    }
    . (Join-Path $PSScriptRoot 'review_swd.ps1')
    $plugins = [IO.FileInfo]::new($CLI).Directory.Parent.Parent.Parent
    $nm = Join-Path $plugins.FullName 'com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.11.3.rel1.win32_1.1.100.202309141235/tools/bin/arm-none-eabi-nm.exe'
    $symbols = Get-HilReviewSymbols -Elf $elfPath -Nm $nm
    $checker = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot 'check_review_witness.py')).Path
    $python = (Get-Command python -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
}
Copy-Item -LiteralPath $elfPath -Destination (Join-Path $OutDir "firmware_$Tag.elf") -Force

$sp = New-Object System.IO.Ports.SerialPort $Port, $Baud, 'None', 8, 'One'
$sp.ReadTimeout = 200
$sp.WriteTimeout = 1000
$sp.ReadBufferSize = 65536
$raw = [IO.MemoryStream]::new()
$sb = [Text.StringBuilder]::new()
$chunks = [System.Collections.Generic.List[string]]::new()
$chunks.Add('elapsed_ticks,offset,count')
$errors = [System.Collections.Generic.List[string]]::new()
$clock = [Diagnostics.Stopwatch]::StartNew()
$buffer = [byte[]]::new(8192)
$replied = $false
$terminatorMatched = $false
$replyAt = -1
$nextLive = 0
$tailUntil = -1
$flashFinished = $false
$launched = $false
$process = $null
$deadline = [long]::MaxValue
$text = ''
try {
    $sp.Open()
    $sp.DiscardInBuffer()
    if (-not $NoFlash) {
        # Drain the UART while CubeProgrammer is still working. No shell is used.
        $argsText = '-c port=SWD mode=UR'
        if ($Probe) { $argsText += " sn=$Probe" }
        $argsText += ' -w "' + $elfPath + '" -v -rst'
        $process = [Diagnostics.Process]::new()
        $process.StartInfo.FileName = $CLI
        $process.StartInfo.Arguments = $argsText
        $process.StartInfo.UseShellExecute = $false
        $process.StartInfo.CreateNoWindow = $true
        $process.StartInfo.RedirectStandardOutput = $true
        $process.StartInfo.RedirectStandardError = $true
        $launched = $process.Start()
        if (-not $launched) { throw 'could not start CubeProgrammer' }
        $stdout = $process.StandardOutput.ReadToEndAsync()
        $stderr = $process.StandardError.ReadToEndAsync()
    }

    while ($true) {
        $count = Read-HilSerialChunk $sp $buffer $raw $sb $chunks $clock
        $now = $clock.ElapsedMilliseconds
        if (-not $flashFinished -and ($NoFlash -or $process.HasExited)) {
            $flashFinished = $true
            if (-not $NoFlash -and $process.ExitCode -ne 0) { break }
            $deadline = $now + 1000L * $Seconds
        }
        if ($count -gt 0) {
            $text = $sb.ToString()
            if ($Terminator -and $text -match $Terminator) { $terminatorMatched = $true }
            if (-not $replied -and $replyAt -lt 0 -and $ReplyOn -and $text -match $ReplyOn) {
                $replyAt = $now + 150
            }
        }
        if ($LiveLog -and $now -ge $nextLive) {
            [IO.File]::WriteAllBytes($log + '.partial', $raw.ToArray())
            $nextLive = $now + 2000
        }
        if ($flashFinished -and $replyAt -ge 0 -and -not $replied -and $now -ge $replyAt) {
            $sp.Write($Reply)
            $replied = $true
        }
        if ($flashFinished -and $tailUntil -lt 0 -and
            ($now -ge $deadline -or $terminatorMatched)) {
            $tailUntil = $now + 300
        }
        if ($tailUntil -ge 0 -and $now -ge $tailUntil) { break }
        if ($count -eq 0) { Start-Sleep -Milliseconds 5 }
    }
} catch {
    $errors.Add("capture error at byte $($raw.Length): $($_.Exception.Message)")
} finally {
    try { $sp.Dispose() } catch { $errors.Add("serial close: $($_.Exception.Message)") }
    if ($launched) {
        # Never abandon an in-progress flash or hide its exit status on UART failure.
        $process.WaitForExit()
        $flashText = $stdout.Result + $stderr.Result
        [IO.File]::WriteAllText((Join-Path $OutDir "flash_$Tag.txt"), $flashText)
        $flashFinished = $process.ExitCode -eq 0 -and $flashText -match 'Download verified successfully'
        if (-not $flashFinished) { $errors.Add("flash or verification failed: $($process.ExitCode)") }
    }
    if ($null -ne $process) { $process.Dispose() }
    $bytes = $raw.ToArray()
    $raw.Dispose()
    $text = $sb.ToString()
    [IO.File]::WriteAllBytes($rawPath, $bytes)
    [IO.File]::WriteAllBytes($log, $bytes)
    [IO.File]::WriteAllLines($timeline, $chunks.ToArray())
    if ($LiveLog -and (Test-Path -LiteralPath ($log + '.partial'))) {
        Remove-Item -LiteralPath ($log + '.partial') -Force
    }
}

$seen = ($Terminator -eq '' -or $text -match $Terminator)
if (-not $seen) { $errors.Add("capture incomplete: missing terminator '$Terminator'") }
$frameError = Get-HilReviewFrameError -Text $text -RequireReview:$ReviewWitness
if ($frameError) { $errors.Add($frameError) }
$failureLines = @($text -split "\r?\n" | Where-Object { $_ -match '\|FAIL(?:\||$)' })
if (-not $AllowFailures -and $failureLines.Count) { $errors.Add('firmware reported a failed assertion') }
if ($ReviewWitness -and $flashFinished) {
    try {
        Save-HilReviewWitness -Cli $CLI -Probe $Probe -Symbols $symbols -OutDir $OutDir -Tag $Tag
        & $python -B $checker --uart $rawPath --witness "$OutDir/witness_$Tag.bin" --output $report
        if ($LASTEXITCODE -ne 0) { $errors.Add("independent review failed: $report") }
    } catch {
        $errors.Add("witness acquisition: $($_.Exception.Message)")
    }
}

[ordered]@{
    tag=$Tag; started=$started; finished=(Get-Date).ToString('o'); elf=$elfPath
    sha256=$firmwareHash; port=$Port; baud=$Baud; flashed=($flashFinished -and -not $NoFlash)
    terminator=$Terminator; terminator_seen=$seen; failure_lines=$failureLines
    bytes=$bytes.Length; chunks=($chunks.Count-1); stopwatch_hz=[Diagnostics.Stopwatch]::Frequency
    uart_sha256=(Get-FileHash -LiteralPath $rawPath).Hash; review_witness=[bool]$ReviewWitness
    accepted=($errors.Count -eq 0); capture_errors=$errors.ToArray()
} | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $meta -Encoding utf8
Write-Host ("===== " + $Tag + " (" + $bytes.Length + " bytes) -> " + $log + " =====")
Write-Host $text
if ($errors.Count) { throw (($errors -join '; ') + " (see $log)") }
