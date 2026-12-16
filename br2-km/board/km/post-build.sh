#!/bin/sh
# Fin de construction : copie les réglages propres à l'installation (Wi-Fi, MQTT, clé SSH, console),
# gardés hors du dépôt, dans $KM_SECRETS (par défaut ../firmware/secrets/km01 à côté de br2-km).
# Une autre caméra : firmware/tools/arbo_camera.sh remplace ces réglages par les siens.
set -e
TARGET=$1
S=${KM_SECRETS:-$BR2_EXTERNAL_KM_PATH/../firmware/secrets/km01}
for f in wifi.conf mqtt.conf km.conf known_hosts authorized_keys console.hash cloud.conf mcu_cfg_v2.txt lieu.conf; do
	if [ -r "$S/$f" ]; then install -D -m 0600 "$S/$f" "$TARGET/usr/km/$f"
	else echo "post-build : $S/$f absent, la caméra n'aura pas ce réglage" >&2; fi
done

# /usr est la seule partition écrite par la mise à jour : ses applets doivent viser le busybox de
# /usr, pas /bin/busybox (sur la partition système d'origine, c'est encore le busybox Anyka).
for d in usr/bin usr/sbin; do
	for l in "$TARGET/$d"/*; do
		[ -L "$l" ] || continue
		case $(readlink "$l") in
		*/bin/busybox) ln -sfn "$( [ $d = usr/bin ] && echo busybox || echo ../bin/busybox )" "$l" ;;
		esac
	done
done
