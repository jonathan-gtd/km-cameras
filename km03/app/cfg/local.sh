#!/bin/sh
# /home/cfg/km/local.sh (jffs2 de km03, lancé par /app/km/start à chaque démarrage) : remplace l'appli
# d'origine (ppsapp) par nos programmes, le temps d'un flux vers go2rtc/Frigate, puis laisse la puce
# Wi-Fi couper l'alimentation (ordre de veille).
#   kmhi -d   battement vers la puce (sans lui, coupure en ~10 s), chien de garde, infos de démarrage
#             (cause du réveil, signal Wi-Fi) dans /tmp/km/bootinfo ; kmhi -n : heure par SNTP
#   kmimp -r  capture (sc3338, H.264) publiée en RTSP
#   kmbat     jauge de batterie CW2015 (I2C)
#   kmpub     MQTT : état et découverte Home Assistant, caméra Frigate allumée pendant le flux,
#             commandes <TOPIC>/<objet>/set retenues (kmcloud réveille la caméra quand HA en laisse une)
# Fichiers à côté : « arret » (présent : on ne touche à rien, ppsapp reste), « duree » (secondes de
# flux, 60 par défaut), « sans_osd » (présent : pas d'horodatage incrusté), « url » (rtsp://192.168.2.2:8554/km03 par défaut), « maint » (présent : la
# caméra reste allumée après le flux), « mqtt.conf » (HOST, PORT, USER, PASS, TOPIC ; sans lui, pas de
# MQTT). Busybox de km03 : ni grep, ni sed, ni cut, ni head ; tout est fait avec le shell.
C=/home/cfg/km
L=/tmp/km.log
log() { echo "$(date '+%F %T') local : $*" >> $L; }
[ -e $C/arret ] && { log "arret présent : appli d'origine conservée"; exit 0; }
URL=$(cat $C/url 2>/dev/null); [ -n "$URL" ] || URL=rtsp://192.168.2.2:8554/km03
duree() { DUREE=$(cat $C/duree 2>/dev/null); case "$DUREE" in ''|*[!0-9]*) DUREE=60 ;; esac; }
duree

# réseau d'abord (route par défaut), au plus ~10 s
a_route() { while read -r _if _dst _reste; do [ "$_dst" = 00000000 ] && return 0; done < /proc/net/route; return 1; }
i=0
while [ $i -lt 10 ] && ! a_route; do sleep 1; i=$((i + 1)); done
log "réseau après ~$i s"

for p in /proc/[0-9]*; do [ "$(cat $p/comm 2>/dev/null)" = ppsapp ] && kill -9 ${p#/proc/}; done
log "ppsapp arrêté"
$C/kmhi -d -w >> /tmp/kmhi.log 2>&1 &
H=$!
$C/kmhi -n >> $L 2>&1   # heure (passerelle) : sans elle, la caméra se croit en 2015

# ---- MQTT ----------------------------------------------------------------------------------------
MQ=0
if [ -r $C/mqtt.conf ]; then . $C/mqtt.conf; MQ=1; fi
: "${PORT:=1883}" "${TOPIC:=km03}" "${FRIGATE_PREFIXE:=frigate}" "${FRIGATE_CAMERA:=$TOPIC}"
# pub <client> < lignes « sujet<TAB>message » : une seule connexion (EMQX refuse un identifiant qui
# se reconnecte trop vite), messages retenus
pub() { [ $MQ = 1 ] && $C/kmpub -l -h "$HOST" -p "$PORT" -u "$USER" -P "$PASS" -i "$TOPIC-$1" -q 1 -r; }
T="	"
etat() {   # état publié (retenu) pour Home Assistant
  B=$($C/kmbat 2>/dev/null)
  {
    [ -n "$B" ] && echo "$TOPIC/power$T$B"
    echo "$TOPIC/duree$T$DUREE"
    echo "$TOPIC/maint$T$([ -e $C/maint ] && echo ON || echo OFF)"
    echo "$TOPIC/flux$T$1"
    echo "$TOPIC/osd$T$([ -e $C/sans_osd ] && echo OFF || echo ON)"
    [ -r /tmp/km/bootinfo ] && echo "$TOPIC/demarrage$T$(cat /tmp/km/bootinfo)"
    echo "$FRIGATE_PREFIXE/$FRIGATE_CAMERA/enabled/set$T$1"
  } | pub "etat$1"
  log "état publié ($1) $B"
}
decouverte() {   # découverte Home Assistant, à chaque réveil (le courtier peut avoir tout oublié)
  D='"device":{"identifiers":["'$TOPIC'"],"name":"Caméra '$TOPIC'","manufacturer":"Meari (Ingenic T31)","model":"KM03, firmware maison"}'
  h=homeassistant
  {
    echo "$h/binary_sensor/${TOPIC}_flux/config$T"'{"name":"Flux vidéo","unique_id":"'$TOPIC'_flux","state_topic":"'$TOPIC'/flux","icon":"mdi:video-wireless",'"$D"'}'
    echo "$h/sensor/${TOPIC}_batterie/config$T"'{"name":"Batterie","unique_id":"'$TOPIC'_cap","state_topic":"'$TOPIC'/power","value_template":"{{ value_json.pct }}","unit_of_measurement":"%","device_class":"battery","state_class":"measurement","suggested_display_precision":0,'"$D"'}'
    echo "$h/sensor/${TOPIC}_tension/config$T"'{"name":"Tension batterie","unique_id":"'$TOPIC'_volt","state_topic":"'$TOPIC'/power","value_template":"{{ value_json.volt / 1000 }}","unit_of_measurement":"V","device_class":"voltage","state_class":"measurement","suggested_display_precision":3,'"$D"'}'
    echo "$h/number/${TOPIC}_duree/config$T"'{"name":"Durée du flux au réveil","unique_id":"'$TOPIC'_duree","command_topic":"'$TOPIC'/duree/set","state_topic":"'$TOPIC'/duree","min":10,"max":600,"step":10,"unit_of_measurement":"s","mode":"box","retain":true,"entity_category":"config","icon":"mdi:timer-outline",'"$D"'}'
    echo "$h/switch/${TOPIC}_osd/config$T"'{"name":"Horodatage incrusté","unique_id":"'$TOPIC'_osd","command_topic":"'$TOPIC'/osd/set","state_topic":"'$TOPIC'/osd","retain":true,"entity_category":"config","icon":"mdi:clock-outline",'"$D"'}'
    # infos de démarrage données par la puce Wi-Fi ; cause 8 = réveil à distance (kmcloud), les autres
    # codes ne sont pas encore identifiés
    echo "$h/sensor/${TOPIC}_reveil/config$T"'{"name":"Cause du réveil","unique_id":"'$TOPIC'_reveil","state_topic":"'$TOPIC'/demarrage","value_template":"{{ '"'"'à distance'"'"' if value_json.reveil == 8 else '"'"'code '"'"' ~ value_json.reveil }}","icon":"mdi:alarm",'"$D"'}'
    echo "$h/sensor/${TOPIC}_rssi/config$T"'{"name":"Signal Wi-Fi","unique_id":"'$TOPIC'_rssi","state_topic":"'$TOPIC'/demarrage","value_template":"{{ value_json.rssi }}","unit_of_measurement":"dBm","device_class":"signal_strength","state_class":"measurement","entity_category":"diagnostic",'"$D"'}'
    echo "$h/sensor/${TOPIC}_batpuce/config$T"'{"name":"Batterie (selon la puce)","unique_id":"'$TOPIC'_batpuce","state_topic":"'$TOPIC'/demarrage","value_template":"{{ value_json.batterie_pct }}","unit_of_measurement":"%","state_class":"measurement","entity_category":"diagnostic","icon":"mdi:battery-outline",'"$D"'}'
    echo "$h/switch/${TOPIC}_maint/config$T"'{"name":"Mode maintenance","unique_id":"'$TOPIC'_maint","command_topic":"'$TOPIC'/maint/set","state_topic":"'$TOPIC'/maint","retain":true,"entity_category":"config","icon":"mdi:wrench-clock",'"$D"'}'
  } | pub ha
}
commande() {   # commande <objet> <valeur>
  case "$1" in
    duree) case "$2" in ''|*[!0-9]*) ;; *) [ "$2" -ge 10 ] && [ "$2" -le 600 ] && echo "$2" > $C/duree.n && mv $C/duree.n $C/duree ;; esac ;;
    maint) if [ "$2" = ON ]; then touch $C/maint; else rm -f $C/maint; fi ;;
    osd) if [ "$2" = ON ]; then rm -f $C/sans_osd; else touch $C/sans_osd; fi ;;   # au prochain flux
    *) log "commande inconnue : $1 $2"; return ;;
  esac
  log "commande : $1 $2"
  duree
  {
    echo "$TOPIC/duree$T$DUREE"
    echo "$TOPIC/maint$T$([ -e $C/maint ] && echo ON || echo OFF)"
    echo "$TOPIC/osd$T$([ -e $C/sans_osd ] && echo OFF || echo ON)"
  } | pub "cmd-$1"
}
if [ $MQ = 1 ]; then
  decouverte
  # commandes : celles laissées pendant le sommeil (retenues) et celles qui arrivent pendant le réveil ;
  # chacune est effacée une fois appliquée
  (
    $C/kmpub -S -h "$HOST" -p "$PORT" -u "$USER" -P "$PASS" -i "$TOPIC-cmd" -t "$TOPIC/+/set" |
    while read -r sujet val; do
      [ -n "$val" ] || continue
      o=${sujet%/set}; o=${o##*/}
      commande "$o" "$val"
      echo "$sujet$T" | pub "cmdx-$o"
    done
  ) &
  S=$!
  sleep 2          # laisse arriver les commandes retenues (durée, maintenance) avant le flux
  duree
  etat ON
fi

# ---- flux ----------------------------------------------------------------------------------------
log "flux $DUREE s vers $URL"
E=3; [ -e $C/sans_osd ] && E=0   # échelle de l'horodatage (0 : sans)
LD_LIBRARY_PATH=/app/lib $C/kmimp -r "$URL" -t "$DUREE" -s $E >> $L 2>&1
log "fin du flux ($?)"
[ $MQ = 1 ] && etat OFF

# mode maintenance : reste allumée (SSH, tunnel) tant que le fichier « maint » est là
while [ -e $C/maint ]; do sleep 5; done

log "veille"
[ -n "$S" ] && kill $S 2>/dev/null
for p in /proc/[0-9]*; do [ "$(cat $p/comm 2>/dev/null)" = kmpub ] && kill ${p#/proc/}; done
sync
# ordre de veille à la puce (commande 03, comme ppsapp) : sans lui, une coupure par simple arrêt du
# battement est prise pour une panne et la puce rallume le SoC ~30 s plus tard, en boucle
kill -USR1 $H
sleep 5
kill $H
