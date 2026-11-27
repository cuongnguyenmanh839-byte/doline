param(
    [Parameter(Position = 0)]
    [string]$Action = "menu",
    [string]$Port = ""
)

$ErrorActionPreference = "Continue"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$env:PYTHONUNBUFFERED = "1"

$ToolsDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectDir = (Resolve-Path (Join-Path $ToolsDir "..\firmware")).Path
$BoardConfigPath = Join-Path $ProjectDir "main\board_config.h"
$LineSensorPath = Join-Path $ProjectDir "main\hardware\line_sensor\src\line_sensor.c"
$EnvName = "esp32c3_supermini"

function Get-SafeBuildDir {
    if ($ProjectDir -notmatch '\s') {
        return $ProjectDir
    }
    $linkPath = Join-Path $env:USERPROFILE ".pio_doline_build"
    if (Test-Path $linkPath) {
        $item = Get-Item $linkPath -Force
        if ($item.LinkType -eq "Junction" -and $item.Target -eq $ProjectDir) {
            return $linkPath
        }
        cmd /c rmdir "$linkPath" 2>$null | Out-Null
    }
    cmd /c mklink /J "$linkPath" "$ProjectDir" | Out-Null
    if (Test-Path $linkPath) {
        return $linkPath
    }
    return $ProjectDir
}

$BuildDir = Get-SafeBuildDir

function Find-Pio {
    $cmd = Get-Command pio -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $candidates = @(
        "$env:LOCALAPPDATA\Programs\Python\Python311\Scripts\pio.exe",
        "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"
    )
    foreach ($c in $candidates) {
        if (Test-Path $c) { return $c }
    }
    return $null
}

$PioExe = Find-Pio
if (-not $PioExe) {
    Write-Host "[LOI] Khong tim thay PlatformIO (pio). Hay cai dat PlatformIO CLI!" -ForegroundColor Red
    exit 1
}

function Get-EspPorts {
    $ports = @()
    try {
        $pnp = Get-PnpDevice -Class Ports -PresentOnly -ErrorAction SilentlyContinue
        foreach ($p in $pnp) {
            if ($p.FriendlyName -match '\((COM\d+)\)') {
                $com = $Matches[1]
                $isEsp = ($p.FriendlyName -match 'USB|JTAG|Serial|CP210|CH34|Espressif') -or ($p.InstanceId -match 'VID_303A|VID_10C4|VID_1A86')
                $ports += [PSCustomObject]@{
                    Port = $com
                    Name = $p.FriendlyName
                    IsEsp = $isEsp
                }
            }
        }
    } catch {}
    return $ports
}

function Resolve-Port {
    param([string]$RequestedPort)
    if ($RequestedPort -and $RequestedPort.Trim() -ne "") {
        return $RequestedPort.Trim()
    }
    $ports = Get-EspPorts
    $espPort = $ports | Where-Object { $_.IsEsp } | Select-Object -First 1
    if ($espPort) {
        Write-Host "[AUTO] Tu dong chon cong ESP32-C3: $($espPort.Port) ($($espPort.Name))" -ForegroundColor Cyan
        return $espPort.Port
    }
    $anyPort = $ports | Where-Object { $_.Port -ne "COM1" } | Select-Object -First 1
    if ($anyPort) {
        Write-Host "[AUTO] Tu dong chon cong: $($anyPort.Port) ($($anyPort.Name))" -ForegroundColor Cyan
        return $anyPort.Port
    }
    return ""
}

function Show-PinCheck {
    Write-Host "================================================================" -ForegroundColor Cyan
    Write-Host "  KIEM TRA CHAN CAM BIEN & NGOAI VI TRONG MA NGUON (ESP32-C3)   " -ForegroundColor Yellow
    Write-Host "================================================================" -ForegroundColor Cyan

    if (-not (Test-Path $BoardConfigPath)) {
        Write-Host "[LOI] Khong tim thay file: $BoardConfigPath" -ForegroundColor Red
        return
    }

    $content = Get-Content $BoardConfigPath
    $defines = @{}
    $gpioUsage = @{}

    foreach ($line in $content) {
        if ($line -match '^\s*#define\s+(\w+)\s+([^\s/]+)') {
            $name = $Matches[1]
            $val = $Matches[2]
            $defines[$name] = $val
            if ($val -match '^GPIO_NUM_(\d+)$') {
                $gpio = "GPIO $($Matches[1])"
                if (-not $gpioUsage.ContainsKey($gpio)) {
                    $gpioUsage[$gpio] = @()
                }
                $gpioUsage[$gpio] += $name
            }
        }
    }

    Write-Host "`n[1] 4 MAT CAM BIEN DO LINE (ADC1 - line_sensor.c):" -ForegroundColor Green
    $lineRows = @(
        @{ Name = "LINE_S1_PIN (Ngoai Trai - mattrai_1)"; Key = "LINE_S1_PIN"; Adc = "ADC1_CH4" },
        @{ Name = "LINE_S2_PIN (Giua Trai  - mattrai_2)"; Key = "LINE_S2_PIN"; Adc = "ADC1_CH3" },
        @{ Name = "LINE_S3_PIN (Giua Phai  - matphai_2)"; Key = "LINE_S3_PIN"; Adc = "ADC1_CH1" },
        @{ Name = "LINE_S4_PIN (Ngoai Phai - matphai_1)"; Key = "LINE_S4_PIN"; Adc = "ADC1_CH0" }
    )
    foreach ($r in $lineRows) {
        $v = if ($defines.ContainsKey($r.Key)) { $defines[$r.Key] } else { "CHUA DINH NGHIA" }
        Write-Host ("    - {0,-38} : {1,-12} ({2})" -f $r.Name, $v, $r.Adc)
    }

    Write-Host "`n[2] CAM BIEN MAU TCS34725 (I2C):" -ForegroundColor Green
    Write-Host ("    - I2C_SDA_PIN                          : {0}" -f $defines["I2C_SDA_PIN"])
    Write-Host ("    - I2C_SCL_PIN                          : {0}" -f $defines["I2C_SCL_PIN"])
    Write-Host ("    - I2C_PORT_NUM / I2C_FREQ_HZ           : {0} / {1} Hz" -f $defines["I2C_PORT_NUM"], $defines["I2C_FREQ_HZ"])

    Write-Host "`n[3] DONG CO (LEDC PWM):" -ForegroundColor Green
    Write-Host ("    - Motor Trai (A / B)                   : {0} / {1}" -f $defines["MOTOR_L_A_PIN"], $defines["MOTOR_L_B_PIN"])
    Write-Host ("    - Motor Phai (A / B)                   : {0} / {1}" -f $defines["MOTOR_R_A_PIN"], $defines["MOTOR_R_B_PIN"])

    Write-Host "`n[4] DEN LED CHIEU SANG:" -ForegroundColor Green
    Write-Host ("    - W_LED_PIN  (LED trang roi mau PWM)   : {0}" -f $defines["W_LED_PIN"])
    Write-Host ("    - IR_LED_PIN (LED hong ngoai line)     : {0}" -f $defines["IR_LED_PIN"])
    Write-Host ("    - ONBOARD_LED_PIN                      : {0}" -f $defines["ONBOARD_LED_PIN"])

    Write-Host "`n[5] KIEM TRA TRUNG CHAN (CONFLICT CHECK):" -ForegroundColor Yellow
    $hasConflict = $false
    foreach ($g in $gpioUsage.Keys | Sort-Object) {
        if ($gpioUsage[$g].Count -gt 1) {
            $hasConflict = $true
            Write-Host ("    [CANH BAO] {0} dang dung chung cho: {1}" -f $g, ($gpioUsage[$g] -join ", ")) -ForegroundColor Red
        }
    }
    if (-not $hasConflict) {
        Write-Host "    [OK] Khong co xung dot chan GPIO nao!" -ForegroundColor Green
    }

    Write-Host "`n[6] CONG COM DANG KET NOI TREN MAY:" -ForegroundColor Cyan
    $ports = Get-EspPorts
    if ($ports.Count -eq 0) {
        Write-Host "    (Khong phat hien cong COM nao. Hay cam cap USB-C vao ESP32-C3 SuperMini)" -ForegroundColor DarkYellow
    } else {
        foreach ($p in $ports) {
            $tag = if ($p.IsEsp) { "[ESP32/USB]" } else { "[COM]" }
            $color = if ($p.IsEsp) { "Green" } else { "Gray" }
            Write-Host ("    - {0,-6} {1,-12} {2}" -f $p.Port, $tag, $p.Name) -ForegroundColor $color
        }
    }
    Write-Host "================================================================" -ForegroundColor Cyan
}

function Invoke-Build {
    Write-Host "`n[BUILD] Dang bien dich firmware ESP32-C3 SuperMini..." -ForegroundColor Cyan
    Push-Location $BuildDir
    & $PioExe run -e $EnvName
    $code = $LASTEXITCODE
    Pop-Location
    if ($code -eq 0) {
        Write-Host "`n[THANH CONG] Bien dich hoan tat!" -ForegroundColor Green
    } else {
        Write-Host "`n[THAT BAI] Bien dich co loi (exit code: $code)." -ForegroundColor Red
    }
    return $code
}

function Invoke-Flash {
    param([string]$TargetPort)
    $p = Resolve-Port $TargetPort
    Push-Location $BuildDir
    if ($p) {
        Write-Host "`n[FLASH] Dang nap firmware vao cong $p..." -ForegroundColor Yellow
        & $PioExe run -e $EnvName -t upload --upload-port $p
    } else {
        Write-Host "`n[FLASH] Chua thay cong ESP32-C3 USB! Dang thu tu dong quet..." -ForegroundColor Yellow
        & $PioExe run -e $EnvName -t upload
    }
    $code = $LASTEXITCODE
    Pop-Location
    return $code
}

function Invoke-Monitor {
    param([string]$TargetPort)
    $p = Resolve-Port $TargetPort
    if (-not $p) {
        Write-Host "`n[LOI] Khong tim thay cong COM nao cua ESP32-C3! Hay kiem tra cap USB-C." -ForegroundColor Red
        return 1
    }
    $monitorScript = Join-Path $ToolsDir "serial_monitor.py"
    $pyExe = "python"
    $venvPy = "$env:USERPROFILE\.platformio\penv\.espidf-5.5.5\Scripts\python.exe"
    if (Test-Path $venvPy) { $pyExe = $venvPy }

    Write-Host "`n[MONITOR] Mo Serial Monitor tren $p @ 115200 baud (Bam Ctrl+C de thoat)..." -ForegroundColor Magenta
    & $pyExe $monitorScript -p $p -b 115200
    return $LASTEXITCODE
}

function Invoke-FlashMonitor {
    param([string]$TargetPort)
    $code = Invoke-Flash $TargetPort
    if ($code -eq 0) {
        Invoke-Monitor $TargetPort
    } else {
        Write-Host "`n[LOI] Nap firmware that bai nen khong mo Monitor." -ForegroundColor Red
        return $code
    }
}

function Invoke-Clean {
    Write-Host "`n[CLEAN] Dang don sach thu muc build..." -ForegroundColor Yellow
    Push-Location $BuildDir
    & $PioExe run -e $EnvName -t clean
    $code = $LASTEXITCODE
    Pop-Location
    return $code
}

switch ($Action.ToLower()) {
    "build" { exit (Invoke-Build) }
    "flash" { exit (Invoke-Flash $Port) }
    "monitor" { exit (Invoke-Monitor $Port) }
    "flash-monitor" { exit (Invoke-FlashMonitor $Port) }
    "check-pins" { Show-PinCheck; exit 0 }
    "clean" { exit (Invoke-Clean) }
    "menu" {
        while ($true) {
            Write-Host "`n================================================================" -ForegroundColor Cyan
            Write-Host "      ESP32-C3 SUPERMINI - CONG CU BIEN DICH & NAP CODE         " -ForegroundColor Yellow
            Write-Host "================================================================" -ForegroundColor Cyan
            Write-Host " [1] Bien dich firmware         (Build)"
            Write-Host " [2] Nap firmware vao ESP32-C3  (Flash)"
            Write-Host " [3] Xem Log Serial             (Monitor)"
            Write-Host " [4] Nap + Xem Log ngay         (Flash & Monitor)"
            Write-Host " [5] Kiem tra chan cam bien & cong COM"
            Write-Host " [6] Don sach ban build         (Clean)"
            Write-Host " [0] Thoat"
            Write-Host "================================================================" -ForegroundColor Cyan
            $opt = Read-Host "Chon chuc nang [0-6]"
            switch ($opt) {
                "1" { Invoke-Build }
                "2" { Invoke-Flash $Port }
                "3" { Invoke-Monitor $Port }
                "4" { Invoke-FlashMonitor $Port }
                "5" { Show-PinCheck }
                "6" { Invoke-Clean }
                "0" { exit 0 }
                default { Write-Host "Lua chon khong hop le!" -ForegroundColor Red }
            }
        }
    }
    default {
        Write-Host "Lenh khong hop le: $Action (dung: build, flash, monitor, flash-monitor, check-pins, clean, menu)" -ForegroundColor Red
        exit 1
    }
}
