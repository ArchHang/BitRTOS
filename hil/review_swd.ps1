# Dot-source from run_hil.ps1. No connection or file access at import time.
# Live F446 observations are sequential, not an atomic snapshot.

function Assert-HilReviewSymbol {
    param([string] $Name, $Symbol)

    # Bound the whole object, including the last byte, before handing any
    # address to CubeProgrammer. Use 64-bit arithmetic for malformed inputs.
    $start = [long]$Symbol.Address
    $size = [long]$Symbol.Size
    if ($start -lt 0x20000000 -or $size -lt 1 -or ($start + $size) -gt 0x20020000) {
        throw "Missing or invalid F446 SRAM symbol: $Name"
    }
    if ($size -ne 1 -and ($start % 4) -ne 0) {
        throw "Unaligned F446 word symbol: $Name"
    }
    switch ($Name) {
        'g_review_witness' { if ($size -ne 4192) { throw "Unexpected witness size: $size" } }
        'rtos_kernel'      { if ($size -lt 32) { throw "Truncated kernel: $size" } }
        default            { if ($size -notin 1, 4) { throw "Unexpected scalar size: $Name" } }
    }
}

function Get-HilReviewSymbols {
    param(
        [Parameter(Mandatory = $true)][string] $Elf,
        [Parameter(Mandatory = $true)][string] $Nm
    )
    $ErrorActionPreference = 'Stop'
    $names = @('g_review_witness', 'rtos_kernel', 'rtos_port_crit_nest', 's_checks',
               's_failures', 's_deadline', 's_armed', 's_tick_cycles', 'uwTick',
               'g_review_primask', 'g_review_basepri')
    $elfFile = Get-Item -LiteralPath $Elf
    $rows = & $Nm -S -n --defined-only -- $elfFile.FullName
    if ($LASTEXITCODE -ne 0) { throw "nm failed ($LASTEXITCODE): $Elf" }

    $symbols = @{}
    foreach ($row in $rows) {
        if ($row -notmatch '\s(\S+)$' -or $names -cnotcontains $Matches[1]) { continue }
        $name = $Matches[1]
        if ($symbols.ContainsKey($name)) { throw "Duplicate ELF symbol: $name" }
        if ($row -notmatch '^\s*([0-9a-f]{8})\s+([0-9a-f]{1,8})\s+[bds]\s+\S+$') {
            throw "Expected a sized data symbol from GNU nm: $row"
        }
        $symbol = [pscustomobject]@{
            Address = [Convert]::ToUInt32($Matches[1], 16)
            Size = [Convert]::ToUInt32($Matches[2], 16)
        }
        Assert-HilReviewSymbol $name $symbol
        $symbols[$name] = $symbol
    }
    if (-not $symbols.ContainsKey('g_review_witness')) {
        throw "Missing g_review_witness in $Elf. Build with RTOS_HIL_REVIEW_WITNESS."
    }
    return $symbols
}

function Save-HilReviewWitness {
    param(
        [Parameter(Mandatory = $true)][string] $Cli,
        [Parameter(Mandatory = $true)][ValidatePattern('\A[A-Fa-f0-9]{24}\z')][string] $Probe,
        [Parameter(Mandatory = $true)][hashtable] $Symbols,
        [Parameter(Mandatory = $true)][string] $OutDir,
        [Parameter(Mandatory = $true)][ValidatePattern('\A[A-Za-z0-9_.-]+\z')][string] $Tag
    )
    $ErrorActionPreference = 'Stop'
    $folder = Get-Item -LiteralPath $OutDir
    if ($folder -isnot [System.IO.DirectoryInfo]) { throw "Invalid output directory: $OutDir" }
    $binary = Join-Path $folder.FullName "witness_$Tag.bin"
    $report = Join-Path $folder.FullName "swd_$Tag.txt"
    if ((Test-Path -LiteralPath $binary) -or (Test-Path -LiteralPath $report)) {
        throw "SWD evidence already exists. Use a new tag: $Tag"
    }

    Assert-HilReviewSymbol 'g_review_witness' $Symbols.g_review_witness
    Assert-HilReviewSymbol 'rtos_kernel' $Symbols.rtos_kernel
    $witness = '0x{0:X8}' -f $Symbols.g_review_witness.Address
    $kernel = '0x{0:X8}' -f $Symbols.rtos_kernel.Address
    $lines = @("UTC=$([DateTime]::UtcNow.ToString('o')) F446 live SWD, sequential samples",
               'rtos_kernel[0..7]: state tick_count ready_bitmap delay_head current_tcb next_tcb switch_count idle_tcb',
               'Core PRIMASK/BASEPRI require a halt. Only firmware-sampled mask symbols, if present, are shown.',
               'SCB: ICSR=0xE000ED04 CFSR/HFSR=0xE000ED28 RCC: CSR=0x40023874')
    $options = @('-c', 'port=SWD', 'mode=HOTPLUG', "sn=$Probe", '-score', '-r32', $kernel, '32')
    $reads = @()
    foreach ($name in ($Symbols.Keys | Sort-Object)) {
        $symbol = $Symbols[$name]
        Assert-HilReviewSymbol $name $symbol
        $lines += '{0} 0x{1:X8} bytes={2}' -f $name, $symbol.Address, $symbol.Size
        if ($name -in 'g_review_witness', 'rtos_kernel') { continue }
        # A bool can be at any byte offset. Read its enclosing aligned word.
        $word = '0x{0:X8}' -f ($symbol.Address -band 0x7FFFFFFC)
        if ($word -notin $reads) {
            $reads += $word
            $options += @('-r32', $word, '4')
        }
    }
    # Do not read SysTick CTRL (clears COUNTFLAG), USART data or core register
    # selectors. -u is a target-to-host upload into a fresh absolute filename.
    $reads += @('0xE000ED04', '0xE000ED28', '0x40023874')
    $options += @('-r32', '0xE000ED04', '4', '-r32', '0xE000ED28', '8', '-r32', '0x40023874', '4',
                  '-u', $witness, '4192', $binary, '-r32', $kernel, '32', '-score')
    $lines += "Command: $Cli $($options -join ' ')"
    try {
        $output = & $Cli @options 2>&1
        $exitCode = $LASTEXITCODE
        $lines += $output
        $lines += "ExitCode=$exitCode"
        $raw = $output -join "`n"
        if ($exitCode -ne 0 -or $raw -match '(?im)^\s*Error\s*:') {
            throw "SWD read failed ($exitCode). See $report"
        }
        if (-not (Test-Path -LiteralPath $binary -PathType Leaf) -or
            (Get-Item -LiteralPath $binary).Length -ne 4192) {
            throw "Missing or truncated SWD witness. See $report"
        }
        foreach ($word in $reads) {
            if ($raw -notmatch "(?im)^\s*$word\s*:\s*[a-f0-9]{8}\b") {
                throw "Missing SWD data at $word. See $report"
            }
        }
        $samples = [regex]::Matches($raw, "(?im)^\s*$kernel\s*:\s*[a-f0-9]{8}\s+([a-f0-9]{8})\b")
        if ($samples.Count -ne 2) { throw "Missing kernel tick samples. See $report" }
        $before = [Convert]::ToUInt32($samples[0].Groups[1].Value, 16)
        $after = [Convert]::ToUInt32($samples[1].Groups[1].Value, 16)
        # An unchanged tick is diagnostic evidence, not an SWD transport error.
        $lines += "tick_before=$before tick_after=$after tick_changed=$($before -ne $after)"
    } catch {
        $lines += "Capture error: $($_.Exception.Message)"
        throw
    } finally {
        [System.IO.File]::WriteAllLines($report, [string[]]$lines)
    }
}
