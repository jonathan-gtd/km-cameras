# camup.ps1 - remet la camera en mode "firmware maison" depuis un boot d'origine
# (login, cloud coupe, Wi-Fi, wdkeep, notso, RTSP). Le relais serlog.ps1 doit tourner.
# Usage : .\camup.ps1 [-K0 700] [-K1 250] [-F 15]
param([int]$K0 = 700, [int]$K1 = 250, [int]$F = 15)
$d = Split-Path -Parent $MyInvocation.MyCommand.Path
$sq = Join-Path $d "sq.ps1"
function Q($cmds, $wait) { & $sq -Cmds $cmds -Wait $wait }

# 1) login
$o = Q @('^C', '', '#sleep 1500', 'root', '#sleep 1500', 'echo LOGIN_OK') 5
if ($o -notmatch 'LOGIN_OK') { $o = Q @('', '#sleep 2500', 'root', '#sleep 1500', 'echo LOGIN_OK') 5 }
if ($o -notmatch 'LOGIN_OK') { Write-Host "ECHEC login"; exit 1 }
Write-Host "login OK"

# 2) cloud coupe + feeder shell (pont) + Wi-Fi
$bs = @(
 'killall -9 daemon',
 '( while :; do echo 1 > /dev/watchdog 2>/dev/null; sleep 1; done ) &',
 '#sleep 800',
 'killall -9 ipc',
 'echo 0 > /proc/sys/kernel/panic_on_oops; echo 4 > /proc/sys/kernel/printk',
 "echo 'ctrl_interface=/var/run/wpa_supplicant' > /tmp/w.conf",
 "echo 'network={' >> /tmp/w.conf",
 "echo ' ssid=""<retire>""' >> /tmp/w.conf",
 "echo ' psk=""<retire>""' >> /tmp/w.conf",
 "echo ' key_mgmt=WPA-PSK' >> /tmp/w.conf",
 "echo ' scan_ssid=1' >> /tmp/w.conf",
 "echo '}' >> /tmp/w.conf",
 'ifconfig wlan0 up; mkdir -p /var/run/wpa_supplicant',
 '/app/bin/wpa_supplicant -Dnl80211 -i wlan0 -c /tmp/w.conf -B -P /tmp/w.pid',
 '#sleep 9000',
 'udhcpc -i wlan0 -s /usr/share/udhcpc/default.script -b',
 '#sleep 5000',
 "ifconfig wlan0 | grep 'inet addr' && echo WIFI_OK"
)
$o = Q $bs 24
if ($o -notmatch 'WIFI_OK') {
    $o = Q @('#sleep 6000', "ifconfig wlan0 | grep 'inet addr' && echo WIFI_OK") 9
    if ($o -notmatch 'WIFI_OK') { Write-Host "ECHEC wifi"; exit 1 }
}
Write-Host "wifi OK"

# 3) wdkeep (remplace le feeder shell), notso, RTSP
$o = Q @(
 'wget -q -O /tmp/wdkeep http://192.168.2.2:8088/wdkeep && chmod +x /tmp/wdkeep && kill %1 2>/dev/null; /tmp/wdkeep 60',
 '#sleep 1000',
 'cat /tmp/wdkeep.log',
 'wget -q -O /tmp/notso http://192.168.2.2:8088/notso && chmod +x /tmp/notso && /tmp/notso wlan0',
 "wget -q -O /tmp/up.sh http://192.168.2.2:8088/up.sh && K0=$K0 K1=$K1 F=$F sh /tmp/up.sh"
) 16
($o -split "`n") | Where-Object { $_ -match 'wdkeep:|notso|UP_DONE' } | ForEach-Object { Write-Host $_ }
