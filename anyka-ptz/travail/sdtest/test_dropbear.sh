set +e
D=/work/fw/tools/dropbearmulti
Q="qemu-arm-static"
mkdir -p /conf/dropbear && chmod 700 /conf/dropbear
rm -f /conf/dropbear/ed25519_host_key /tmp/tk /tmp/tk.pub
$Q $D dropbearkey -t ed25519 -f /conf/dropbear/ed25519_host_key >/dev/null 2>&1 && echo "cle hote OK"
$Q $D dropbearkey -t ed25519 -f /tmp/tk 2>/dev/null | grep "^ssh-ed25519" > /conf/dropbear/authorized_keys
chmod 600 /conf/dropbear/authorized_keys; echo "authorized_keys: $(cut -c1-30 /conf/dropbear/authorized_keys)..."
pkill -f "dropbear -F" 2>/dev/null; sleep 1
$Q $D dropbear -F -E -s -p 127.0.0.1:2222 -r /conf/dropbear/ed25519_host_key > /tmp/db.log 2>&1 &
sleep 3
echo "=== connexion par cle (mot de passe desactive -s) ==="
timeout 25 $Q $D dbclient -y -i /tmp/tk -p 2222 root@127.0.0.1 "echo SSH_OK; uname -m" 2>&1 | tail -3
pkill -f "dropbear -F" 2>/dev/null
echo "=== log serveur ==="; grep -aE "auth|Pubkey|succeeded|error|Exit" /tmp/db.log | head -6
