set +e
echo "===== /app/bin/wifi : invocation wpa_supplicant / driver / conf ====="
strings -n 4 /fw/app/bin/wifi | grep -iE "wpa_supplicant|wpa_cli|-D ?nl80211|-D ?wext|-i ?wlan|udhcpc|\.conf|/tmp/|/conf/|ctrl_interface|iwpriv|iwconfig|insmod|atbm|wlan0|p2p" | sort -u | head -40
echo
echo "===== wpa_supplicant du dump : version + drivers compiles ====="
strings -n 5 /fw/app/bin/wpa_supplicant | grep -iE "^v[0-9]|hostap|nl80211|wext|Driver|CTRL-EVENT|ctrl_interface" | sort -u | head
echo
echo "===== scripts wifi dans le firmware ? ====="
grep -rsliE "wpa_supplicant|wlan0|udhcpc" /fw/rootfs /fw/app 2>/dev/null | head
echo "--- contenu des scripts trouves ---"
for f in $(grep -rsliE "wpa_supplicant|udhcpc wlan0|wlan0" /fw/rootfs/etc /fw/app 2>/dev/null | head -5); do echo "### $f ###"; grep -vE "^\s*$" "$f" 2>/dev/null | head -40; done
echo
echo "===== comment ipc monte le wifi (sequence) ====="
strings -n 6 /fw/app/bin/ipc | grep -iE "wpa_supplicant.*-|udhcpc|-Dnl80211|-Dwext|ctrl_interface|/tmp/wpa|wlan0|killall wpa|insmod.*atbm|wifi_bt_comb" | sort -u | head -30
