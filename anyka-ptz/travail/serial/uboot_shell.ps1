# uboot_shell.ps1 — attrape U-Boot sur la camera Anyka et ouvre un shell root (init=/bin/sh)
# Rien n'est installe : utilise le port serie .NET de Windows.
# Usage :  powershell -ExecutionPolicy Bypass -File .\uboot_shell.ps1
#   -Com COM5        : force le port (sinon auto-detection)
#   -NoBoot          : s'arrete a l'invite U-Boot et te rend la main (ne lance pas le boot)
#   -Baud 115200     : debit (defaut 115200)

param(
    [string]$Com = "",
    [int]$Baud = 115200,
    [switch]$NoBoot
)

$ErrorActionPreference = "Stop"

# --- commandes envoyees a U-Boot : boot_normal du firmware, mais init=/bin/sh (shell root, sans mot de passe) ---
$BootCmds = @(
    'setenv bootargs console=ttySAK0,115200n8 root=/dev/mtdblock3 rootfstype=squashfs init=/bin/sh ${mtdparts} ${mem} ${memsize}',
    'run read_kernel',
    'run read_dtb',
    'bootm ${loadaddr} - ${fdtcontroladdr}'
)

function Find-Com {
    $names = [System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object -Unique
    if ($names.Count -eq 0) { return $null }
    # cherche un CP210x / Silicon Labs / USB-UART en priorite
    try {
        $pnp = Get-CimInstance Win32_PnPEntity -ErrorAction SilentlyContinue |
               Where-Object { $_.Name -match 'CP210|Silicon Labs|USB.*UART|CH340|FTDI|USB Serial' -and $_.Name -match '\(COM\d+\)' }
        foreach ($d in $pnp) {
            if ($d.Name -match '\((COM\d+)\)') {
                $c = $Matches[1]
                if ($names -contains $c) { return $c }
            }
        }
    } catch {}
    return $names[0]   # sinon le premier port dispo
}

if (-not $Com) { $Com = Find-Com }
if (-not $Com) {
    Write-Host "Aucun port COM trouve. Branche l'adaptateur USB-TTL et reessaie." -ForegroundColor Red
    exit 1
}
Write-Host "Port serie : $Com @ $Baud" -ForegroundColor Cyan

$port = New-Object System.IO.Ports.SerialPort $Com, $Baud, ([System.IO.Ports.Parity]::None), 8, ([System.IO.Ports.StopBits]::One)
$port.Handshake = [System.IO.Ports.Handshake]::None
$port.ReadTimeout = 50
$port.NewLine = "`n"
$port.DtrEnable = $true
$port.RtsEnable = $true

try {
    $port.Open()
} catch {
    Write-Host "Impossible d'ouvrir $Com : $($_.Exception.Message)" -ForegroundColor Red
    Write-Host "Ferme PuTTY / tout autre terminal qui utilise ce port, puis relance." -ForegroundColor Yellow
    exit 1
}

$CtrlC = [byte[]](3)

function Send-Line([string]$s) {
    $port.Write($s)
    $port.Write("`r")
}

try {
    Write-Host ""
    Write-Host ">>> COUPE puis REMETS l'alimentation de la camera MAINTENANT <<<" -ForegroundColor Yellow
    Write-Host "    (le script envoie Ctrl+C en boucle pour arreter l'autoboot)" -ForegroundColor DarkGray
    Write-Host ""

    $buf = New-Object System.Text.StringBuilder
    $tail = ""                      # derniers caracteres pour detecter l'invite
    $inUBoot = $false
    $sawAutoboot = $false
    $deadline = (Get-Date).AddSeconds(40)

    while ((Get-Date) -lt $deadline -and -not $inUBoot) {
        # envoie Ctrl+C
        $port.Write($CtrlC, 0, 1)
        Start-Sleep -Milliseconds 20

        # lit ce qui arrive
        try {
            $chunk = $port.ReadExisting()
        } catch { $chunk = "" }

        if ($chunk) {
            [void]$buf.Append($chunk)
            Write-Host -NoNewline $chunk
            $tail = ($tail + $chunk)
            if ($tail.Length -gt 200) { $tail = $tail.Substring($tail.Length - 200) }

            if ($tail -match 'stop autoboot') { $sawAutoboot = $true }

            # invite U-Boot : une ligne qui se termine par "# " ou "=> "
            if ($tail -match '(^|\r|\n)\s*(=>|[A-Za-z0-9_\-]*#)\s*$') {
                # confirme que ce n'est pas l'invite de login Linux
                if ($tail -notmatch 'login:\s*$') {
                    $inUBoot = $true
                }
            }
        }
    }

    Write-Host ""
    if (-not $inUBoot) {
        Write-Host "--- Invite U-Boot non detectee automatiquement ---" -ForegroundColor Yellow
        if (-not $sawAutoboot) {
            Write-Host "Je n'ai meme pas vu 'stop autoboot' : la camera n'a pas redemarre pendant la fenetre," -ForegroundColor Yellow
            Write-Host "ou le debit/port est mauvais. Relance le script et recoupe l'alim au bon moment." -ForegroundColor Yellow
        }
        Write-Host "Je te passe quand meme la main (tape 'version' + Entree pour voir si tu es dans U-Boot)." -ForegroundColor Yellow
    } else {
        Write-Host "=== Invite U-Boot detectee ===" -ForegroundColor Green
        Start-Sleep -Milliseconds 300
        $port.Write($CtrlC, 0, 1); Start-Sleep -Milliseconds 100
        $port.ReadExisting() | Out-Null

        if ($NoBoot) {
            Write-Host "(-NoBoot) Je m'arrete a l'invite U-Boot, a toi de jouer." -ForegroundColor Cyan
        } else {
            Write-Host "Envoi des commandes de boot (shell root, init=/bin/sh)..." -ForegroundColor Green
            foreach ($cmd in $BootCmds) {
                Send-Line $cmd
                Start-Sleep -Milliseconds 400
                try { $r = $port.ReadExisting() } catch { $r = "" }
                if ($r) { Write-Host -NoNewline $r }
            }
            Write-Host ""
            Write-Host "=== Le kernel demarre. Tu auras l'invite  / #  (root, sans mot de passe). ===" -ForegroundColor Green
        }
    }

    # ---- mode terminal : affiche le port, renvoie le clavier.  Quitter = Ctrl+]  ----
    Write-Host ""
    Write-Host "--- TERMINAL  (Ctrl+]=quitter, Ctrl+C transmis a la camera) ---" -ForegroundColor Cyan
    Write-Host ""
    while ($true) {
        try { $chunk = $port.ReadExisting() } catch { $chunk = "" }
        if ($chunk) { Write-Host -NoNewline $chunk }

        while ([Console]::KeyAvailable) {
            $k = [Console]::ReadKey($true)
            # Ctrl+]  -> quitter
            if (($k.Modifiers -band [ConsoleModifiers]::Control) -and $k.Key -eq [ConsoleKey]::Oem6) { throw "QUIT" }
            if (($k.Modifiers -band [ConsoleModifiers]::Control) -and $k.Key -eq [ConsoleKey]::C) { $port.Write($CtrlC,0,1); continue }
            switch ($k.Key) {
                'Enter'     { $port.Write("`r") }
                'Backspace' { $port.Write([byte[]](8),0,1) }
                'Tab'       { $port.Write("`t") }
                'UpArrow'   { $port.Write([char]27 + "[A") }
                'DownArrow' { $port.Write([char]27 + "[B") }
                'RightArrow'{ $port.Write([char]27 + "[C") }
                'LeftArrow' { $port.Write([char]27 + "[D") }
                default     { if ($k.KeyChar) { $port.Write([string]$k.KeyChar) } }
            }
        }
        Start-Sleep -Milliseconds 15
    }
}
catch {
    if ("$_" -notmatch 'QUIT') { Write-Host "`nErreur: $($_.Exception.Message)" -ForegroundColor Red }
}
finally {
    if ($port -and $port.IsOpen) { $port.Close() }
    Write-Host "`nPort ferme." -ForegroundColor DarkGray
}
