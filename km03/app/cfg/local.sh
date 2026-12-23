#!/bin/sh
# /home/cfg/km/local.sh (jffs2 de km03, lancé par /app/km/start à chaque démarrage) : remplace l'appli
# d'origine (ppsapp) par nos programmes, le temps d'un flux vers go2rtc/Frigate, puis laisse la puce
# Wi-Fi couper l'alimentation (ordre de veille).
#   kmhi -d   battement vers la puce (sans lui, coupure en ~10 s), chien de garde, infos de démarrage
#             (cause du réveil, signal Wi-Fi) dans /tmp/km/bootinfo ; kmhi -n : heure par SNTP
#   kmimp -r  capture (sc3338, H.264) publiée en RTSP
#   kmson     son sur le haut-parleur (sirène)
#   kmbat     jauge de batterie CW2015 (I2C)
#   kmpub     MQTT : état et découverte Home Assistant, caméra Frigate allumée pendant le flux,
#             commandes <TOPIC>/<objet>/set retenues (kmcloud réveille la caméra quand HA en laisse une)
# Fichiers à côté : « arret » (présent : on ne touche à rien, ppsapp reste), « duree » (secondes de
# flux, 60 par défaut), « sans_pir » (présent : détecteur PIR coupé), « sans_osd » (présent : pas d'horodatage incrusté), « url » (rtsp://192.168.2.2:8554/km03 par défaut), « maint » (présent : la
# caméra reste allumée après le flux), « sirene_duree », « sirene_son », « sirene_volume » (réglages de la
# sirène), photo : /tmp/km/photo.jpg (voir photo_demande), « ir » (vision nocturne : auto, marche, arret), « sans_led » (présent : LED éteintes),
# « sans_sd » (présent : pas de clips sur la carte SD), « soleil » (présent : éveil continu au soleil), « bat_eveil », « bat_veille », « soleil_eveil »,
# « soleil_veille » (seuils, comme km01), « ntp » (serveur de temps, la passerelle par défaut), « reveils_pir » (compteur), « lieu.conf » (LAT, LON,
# SEUIL : hauteur du soleil pour la vision nocturne automatique), « mqtt.conf » (HOST, PORT, USER, PASS,
# TOPIC ; sans lui, pas de MQTT). Bouton reset du T31 : appui court = mode maintenance marche/arrêt, appui
# de 3 s ou plus (ou « reset » de la puce) = réglages d'usine de ce firmware (les fichiers ci-dessus). Busybox de km03 : ni grep, ni sed, ni cut, ni head ; tout est fait avec le shell.
C=/home/cfg/km
L=/tmp/km.log
log() { echo "$(date '+%F %T') local : $*" >> $L; }
[ -e $C/arret ] && { log "arret présent : appli d'origine conservée"; exit 0; }
URL=$(cat $C/url 2>/dev/null); [ -n "$URL" ] || URL=rtsp://192.168.2.2:8554/km03
duree() { DUREE=$(cat $C/duree 2>/dev/null); case "$DUREE" in ''|*[!0-9]*) DUREE=60 ;; esac; }
duree
E_OSD=3; [ -e $C/sans_osd ] && E_OSD=0   # échelle de l'horodatage (0 : sans)
# réglages de la sirène : durée (s), son, volume de libimp
sirene_reglages() {
  SDUREE=$(cat $C/sirene_duree 2>/dev/null); case "$SDUREE" in ''|*[!0-9]*) SDUREE=30 ;; esac
  SSON=$(cat $C/sirene_son 2>/dev/null); case "$SSON" in police|pompiers|alerte) ;; *) SSON=police ;; esac
  SVOL=$(cat $C/sirene_volume 2>/dev/null); case "$SVOL" in ''|*[!0-9]*) SVOL=100 ;; esac
}
sirene_reglages
sirene_fichier() {
  case "$SSON" in pompiers) echo /app/sound/fire_siren.g711u ;; alerte) echo /app/sound/warning.wav ;;
    *) echo /app/sound/police_siren.g711u ;; esac
}
# pid d'un programme de nos programmes (par son nom), vide s'il ne tourne pas
pid_de() { for p in /proc/[0-9]*; do [ "$(cat $p/comm 2>/dev/null)" = "$1" ] && { echo ${p#/proc/}; return; }; done; }

# réseau d'abord (route par défaut), au plus ~10 s
a_route() { while read -r _if _dst _reste; do [ "$_dst" = 00000000 ] && return 0; done < /proc/net/route; return 1; }
i=0
while [ $i -lt 10 ] && ! a_route; do sleep 1; i=$((i + 1)); done
log "réseau après ~$i s"

for p in /proc/[0-9]*; do [ "$(cat $p/comm 2>/dev/null)" = ppsapp ] && kill -9 ${p#/proc/}; done
log "ppsapp arrêté"
$C/kmhi -d -w >> /tmp/kmhi.log 2>&1 &
H=$!
$C/kmhi -n $(cat $C/ntp 2>/dev/null) >> $L 2>&1   # heure (passerelle par défaut) : sans elle, la caméra se croit en 2015
# journal des réveils, gardé en flash (une ligne par réveil, deux fichiers de 16 Ko au plus) : heure,
# uptime, infos de démarrage de la puce (cause, horloge_puce = secondes depuis son démarrage), /tmp/km/puce
( i=0; while [ $i -lt 6 ] && [ ! -r /tmp/km/bootinfo ]; do sleep 1; i=$((i + 1)); done
  J=$C/journal; [ -r $J ] && set -- $(ls -l $J) && [ "${5:-0}" -gt 16384 ] && mv $J $C/journal.1
  echo "$(date '+%F %T') up=$(cat /proc/uptime) $(cat /tmp/km/bootinfo 2>/dev/null) puce=$(cat /tmp/km/puce 2>/dev/null)" >> $J ) &
# détecteur PIR de la puce (commande 16, {u32 1|0}, comme ppsapp) : sert au réveil et aux signaux
# pendant le réveil ; autre identifiant netlink que kmhi -d pour recevoir la réponse
pir_puce() { $C/kmhi -p 1101 16 $([ -e $C/sans_pir ] && echo 00000000 || echo 01000000) > /dev/null 2>&1 || log "PIR : commande refusée"; }
pir_puce

# LED de la carte (kmhi -l ; relevé dans ppsapp : 0 bleue, 1 rouge). Comme l'appli d'origine : bleue
# allumée quand le réseau est là, rouge sinon ; toutes éteintes avec « sans_led » et pendant la veille.
leds() { $C/kmhi -l 0 $1 > /dev/null 2>&1; $C/kmhi -l 1 $2 > /dev/null 2>&1; }
led_etat() { if [ -e $C/sans_led ]; then leds 0 0; elif a_route; then leds 1 0; else leds 0 1; fi; }
clignote() {   # clignote <n° de LED> <fois> : accusé d'un appui sur un bouton, puis état normal
  [ -e $C/sans_led ] && return
  n=0; while [ $n -lt $2 ]; do leds 0 0; sleep 0.2; $C/kmhi -l $1 1 > /dev/null 2>&1; sleep 0.2; n=$((n + 1)); done
  led_etat
}
led_etat
# vision nocturne : /tmp/km/nuit (1 ou 0), lu par kmimp (filtre IR, LED infrarouges, ISP noir et blanc) ;
# en auto, selon la hauteur du soleil (comme km01) ; sans heure valable (avant 2025), jour
# hauteur du soleil : kmsoleil (kmhi -e lit mal LAT et LON : atof renvoie 0, flottants logiciels contre
# uClibc en flottants matériels ; corrigé le 21/12/2026), kmhi -e s'il manque. Sortie « NUIT HAUTEUR »
soleil_calc() { if [ -x $C/kmsoleil ]; then $C/kmsoleil "$@"; else $C/kmhi -e "$@"; fi; }
nuit_calcul() {
  MODE=$(cat $C/ir 2>/dev/null); N=0
  case "$MODE" in
    marche) N=1 ;;
    arret) ;;
    *) MODE=auto
       if [ -r $C/lieu.conf ] && [ "$(date +%Y)" -ge 2025 ]; then
         . $C/lieu.conf; set -- $(soleil_calc "$LAT" "$LON" "${SEUIL:--2}"); N=${1:-0}
       fi ;;
  esac
  mkdir -p /tmp/km; echo $N > /tmp/km/nuit.n; mv /tmp/km/nuit.n /tmp/km/nuit
}
nuit_calcul
etat_nuit() { [ "$(cat /tmp/km/nuit 2>/dev/null)" = 1 ] && echo ON || echo OFF; }
mode_ir() { M=$(cat $C/ir 2>/dev/null); case "$M" in marche|arret) echo $M ;; *) echo auto ;; esac; }
# nombre réglé dans un fichier, avec sa valeur par défaut (entier, signe permis)
reglage() { V=$(cat $C/$1 2>/dev/null); case "$V" in ''|-|*[!0-9-]*|?*-*) V=$2 ;; esac; echo $V; }
# batterie (kmbat) : PCT (entier), VOLT (mV) ; alimentation selon la puce (réponse au maintien, kmhi) :
# 0 batterie, 1 en charge, 2 chargée, 3 compté comme charge par ppsapp
batterie() {
  B=$($C/kmbat 2>/dev/null); PCT=${B#*'"pct":'}; PCT=${PCT%%[.,\}]*}; VOLT=${B#*'"volt":'}; VOLT=${VOLT%%[,\}]*}
  case "$PCT" in ''|*[!0-9]*) PCT=0 ;; esac; case "$VOLT" in ''|*[!0-9]*) VOLT=0 ;; esac
  set -- $(cat /tmp/km/puce 2>/dev/null); ALIM=${2:-0}
}
en_charge() { [ "$ALIM" = 1 ] || [ "$ALIM" = 2 ] || [ "$ALIM" = 3 ]; }
# mode économie (comme km01) : batterie sous 3650 mV sans charge ; plus de sirène (sauf maintenance),
# de flux prolongé ni d'éveil continu
economie() { batterie; [ "$VOLT" -gt 0 ] && [ "$VOLT" -lt 3650 ] && ! en_charge; }
hauteur_soleil() {   # SOLH : hauteur du soleil (degrés entiers) ; MONTE=1 avant midi solaire (soleil qui monte)
  SOLH=-90; MONTE=1
  if [ -r $C/lieu.conf ] && [ "$(date +%Y)" -ge 2025 ]; then
    . $C/lieu.conf; set -- $(soleil_calc "$LAT" "$LON"); SOLH=${2%.*}; case "$SOLH" in ''|-) SOLH=0 ;; esac
    # midi solaire ≈ 12 h UTC - 4 min par degré de longitude est (à un quart d'heure près)
    LO=${LON%.*}; case "$LO" in ''|-) LO=0 ;; esac
    [ $(( $(date +%s) % 86400 )) -lt $(( 43200 - LO * 240 )) ] || MONTE=0
  fi
}
# carte SD : clips H.264 bruts (lisibles par VLC, ffmpeg) dans km03/AAAAMMJJ-HHMMSS.h264, un par flux ;
# les plus anciens effacés sous 200 Mo libres. Le nœud de périphérique est créé d'après /proc/partitions
# (pas de mdev au démarrage). SD=/tmp/sd montée, sinon vide.
SD=
sd_monter() {
  [ -e $C/sans_sd ] && return
  while read -r ma mi bl nom; do
    case "$nom" in mmcblk0p1|mmcblk0) DEV=$nom; MA=$ma; MI=$mi; [ "$nom" = mmcblk0p1 ] && break ;; esac
  done < /proc/partitions
  [ -n "$DEV" ] || return
  [ -e /dev/$DEV ] || mknod /dev/$DEV b $MA $MI
  mkdir -p /tmp/sd
  if mount -t vfat /dev/$DEV /tmp/sd 2>> $L; then SD=/tmp/sd; mkdir -p $SD/$TOPIC; log "carte SD montée ($DEV)"
  else log "carte SD : montage impossible ($DEV)"; fi
}
sd_libre() { if [ -n "$SD" ] && set -- $($C/kmhi -f $SD); then echo ${1:-0}; else echo None; fi; }   # None : inconnu pour HA
clip() {   # options de kmimp pour un clip sur la carte (vide sans carte), après ménage
  [ -n "$SD" ] && [ ! -e $C/sans_sd ] || return
  n=0; while L2=$(sd_libre) && [ "$L2" != None ] && [ "$L2" -lt 200 ] && [ $n -lt 50 ]; do
    for f in $SD/$TOPIC/*.h264; do [ -e "$f" ] && { rm -f "$f"; log "carte SD : $f effacé"; }; break; done
    n=$((n + 1))
  done
  echo "-o $SD/$TOPIC/$(date +%Y%m%d-%H%M%S).h264"
}
# éveil continu au soleil (comme km01 0.14.6) : entrée si l'option est active, batterie ≥ bat_eveil % (en charge
# ou non ; tenue jusqu'à bat_veille %) et soleil au-dessus du seuil du moment : soleil_eveil le matin (-10 =
# 10° avant le lever), soleil_veille l'après-midi (-5 = 5° après le coucher) ; veille aussi en mode économie
# ou option coupée. continu_ok entree|maintien
continu_ok() {
  [ -e $C/soleil ] || return 1
  economie && return 1
  hauteur_soleil
  # seuil du soleil : celui du matin quand il monte, celui du soir quand il descend
  if [ $MONTE = 1 ]; then SEUIL=$(reglage soleil_eveil 10); else SEUIL=$(reglage soleil_veille 5); fi
  if [ "$1" = entree ]; then
    [ $PCT -ge $(reglage bat_eveil 90) ] && [ $SOLH -ge $SEUIL ]
  else
    BV=$(reglage bat_veille 75); BE=$(reglage bat_eveil 90); [ $BV -gt $BE ] && BV=$BE
    [ $PCT -ge $BV ] && [ $SOLH -ge $SEUIL ]
  fi
}

# ---- MQTT ----------------------------------------------------------------------------------------
MQ=0
if [ -r $C/mqtt.conf ]; then . $C/mqtt.conf; MQ=1; fi
: "${PORT:=1883}" "${TOPIC:=km03}" "${FRIGATE_PREFIXE:=frigate}" "${FRIGATE_CAMERA:=$TOPIC}"
# pub <client> < lignes « sujet<TAB>message » : une seule connexion (EMQX refuse un identifiant qui
# se reconnecte trop vite), messages retenus
pub() { [ $MQ = 1 ] && $C/kmpub -l -h "$HOST" -p "$PORT" -u "$USER" -P "$PASS" -i "$TOPIC-$1" -q 1 -r; }
T="	"
# ev <type> : événement du bouton pour HA (entité event), non retenu, sur sa propre connexion
NEV=0
ev() {
  NEV=$((NEV + 1))
  [ $MQ = 1 ] && $C/kmpub -h "$HOST" -p "$PORT" -u "$USER" -P "$PASS" -i "$TOPIC-ev$NEV-$(date +%s)" -q 1 \
    -t "$TOPIC/bouton" -m '{"event_type":"'"$1"'"}' > /dev/null 2>&1
  log "bouton : $1"
}
# photo : kmimp -j écrit /tmp/km/photo.jpg 2 s après le début du flux et à chaque /tmp/km/photo_demande ;
# la surveillance l'envoie (retenue) sur <TOPIC>/photo. Sans flux en cours, kmimp est lancé 5 s.
photo_demande() {
  if [ -n "$(pid_de kmimp)" ]; then touch /tmp/km/photo_demande
  else LD_LIBRARY_PATH=/app/lib $C/kmimp -o /dev/null -t 5 -s $E_OSD -j /tmp/km/photo.jpg >> $L 2>&1 &
  fi
}
photo_envoi() {
  [ -e /tmp/km/photo.jpg ] || return
  mv /tmp/km/photo.jpg /tmp/km/photo-envoi.jpg
  [ $MQ = 1 ] && $C/kmpub -h "$HOST" -p "$PORT" -u "$USER" -P "$PASS" -i "$TOPIC-photo-$(date +%s)" -q 1 -r \
    -t "$TOPIC/photo" -f /tmp/km/photo-envoi.jpg > /dev/null 2>&1 && log "photo envoyée"
}
# réglages publiés (retenus), après une commande ou au réveil
reglages() {
  echo "$TOPIC/pir$T$([ -e $C/sans_pir ] && echo OFF || echo ON)"
  echo "$TOPIC/sirene_duree$T$SDUREE"
  echo "$TOPIC/sirene_son$T$SSON"
  echo "$TOPIC/sirene_volume$T$SVOL"
  echo "$TOPIC/duree$T$DUREE"
  echo "$TOPIC/maint$T$([ -e $C/maint ] && echo ON || echo OFF)"
  echo "$TOPIC/osd$T$([ -e $C/sans_osd ] && echo OFF || echo ON)"
  echo "$TOPIC/infrarouge/mode$T$(mode_ir)"
  echo "$TOPIC/vision_nocturne$T$(etat_nuit)"
  echo "$TOPIC/led$T$([ -e $C/sans_led ] && echo OFF || echo ON)"
  echo "$TOPIC/ntp$T$(cat $C/ntp 2>/dev/null)"
  echo "$TOPIC/pir_cnt$T$(cat $C/reveils_pir 2>/dev/null || echo 0)"
  echo "$TOPIC/soleil$T$([ -e $C/soleil ] && echo ON || echo OFF)"
  for k in bat_eveil:90 bat_veille:75 soleil_eveil:10 soleil_veille:5; do echo "$TOPIC/${k%:*}$T$(reglage ${k%:*} ${k#*:})"; done
  echo "$TOPIC/continu$T$(cat /tmp/km/continu 2>/dev/null || echo OFF)"
  echo "$TOPIC/sd$T$([ -e $C/sans_sd ] && echo OFF || echo ON)"
  alim_etat
}
releve() {   # relevé régulier : batterie, signal Wi-Fi (réponse de la puce au maintien), dernier contact
  B=$($C/kmbat 2>/dev/null); [ -n "$B" ] && echo "$TOPIC/power$T$B"
  set -- $(cat /tmp/km/puce 2>/dev/null); [ -n "$4" ] && [ "$4" != 0 ] && echo "$TOPIC/rssi$T$4"
  echo "$TOPIC/vu$T$(date +%s)"
}
alim_etat() {   # charge et mode économie
  if economie; then E2=ON; else E2=OFF; fi
  echo "$TOPIC/alim$T$ALIM"
  echo "$TOPIC/eco$T$E2"
  echo "$TOPIC/sd_libre$T$(sd_libre)"
}
etat() {   # état publié (retenu) pour Home Assistant
  B=$($C/kmbat 2>/dev/null); BI=$(cat /tmp/km/bootinfo 2>/dev/null)
  {
    [ -n "$B" ] && echo "$TOPIC/power$T$B"
    echo "$TOPIC/vu$T$(date +%s)"
    R_=${BI#*'"rssi":'}; R_=${R_%%[,\}]*}; [ "$R_" != "$BI" ] && [ -n "$R_" ] && echo "$TOPIC/rssi$T$R_"
    echo "$TOPIC/duree$T$DUREE"
    echo "$TOPIC/flux$T$1"
    reglages
    [ -n "$BI" ] && echo "$TOPIC/demarrage$T$BI"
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
    # infos de démarrage données par la puce Wi-Fi ; cause du réveil en bits (relevé dans ppsapp) :
    # 0x02 PIR, 0x01 bouton, 0x20 arrachement, 0x08 à distance (kmcloud)
    echo "$h/sensor/${TOPIC}_reveil/config$T"'{"name":"Cause du réveil","unique_id":"'$TOPIC'_reveil","state_topic":"'$TOPIC'/demarrage","value_template":"{% set r = value_json.reveil | int %}{{ '"'"'mouvement (PIR)'"'"' if r | bitwise_and(2) else '"'"'bouton'"'"' if r | bitwise_and(1) else '"'"'arrachement'"'"' if r | bitwise_and(32) else '"'"'à distance'"'"' if r | bitwise_and(8) else '"'"'code '"'"' ~ r }}","icon":"mdi:alarm",'"$D"'}'
    echo "$h/sensor/${TOPIC}_rssi/config$T"'{"name":"Signal Wi-Fi","unique_id":"'$TOPIC'_rssi","state_topic":"'$TOPIC'/rssi","unit_of_measurement":"dBm","device_class":"signal_strength","state_class":"measurement","entity_category":"diagnostic",'"$D"'}'
    echo "$h/sensor/${TOPIC}_vu/config$T"'{"name":"Dernier contact","unique_id":"'$TOPIC'_vu","state_topic":"'$TOPIC'/vu","value_template":"{{ value | int | timestamp_local }}","device_class":"timestamp","entity_category":"diagnostic","icon":"mdi:clock-check-outline",'"$D"'}'
    echo "$h/sensor/${TOPIC}_batpuce/config$T"'{"name":"Batterie (selon la puce)","unique_id":"'$TOPIC'_batpuce","state_topic":"'$TOPIC'/demarrage","value_template":"{{ value_json.batterie_pct }}","unit_of_measurement":"%","state_class":"measurement","entity_category":"diagnostic","icon":"mdi:battery-outline",'"$D"'}'
    echo "$h/switch/${TOPIC}_pir/config$T"'{"name":"Détection PIR","unique_id":"'$TOPIC'_pir","command_topic":"'$TOPIC'/pir/set","state_topic":"'$TOPIC'/pir","retain":true,"icon":"mdi:motion-sensor",'"$D"'}'
    echo "$h/binary_sensor/${TOPIC}_mouvement/config$T"'{"name":"Mouvement (PIR)","unique_id":"'$TOPIC'_mouvement","state_topic":"'$TOPIC'/mouvement","device_class":"motion",'"$D"'}'
    echo "$h/siren/${TOPIC}_sirene/config$T"'{"name":"Sirène","unique_id":"'$TOPIC'_sirene","command_topic":"'$TOPIC'/sirene/set","state_topic":"'$TOPIC'/sirene","command_template":"{{ value }}","retain":true,"support_duration":false,"support_volume_set":false,'"$D"'}'
    echo "$h/number/${TOPIC}_sirene_duree/config$T"'{"name":"Durée de la sirène","unique_id":"'$TOPIC'_sirene_duree","command_topic":"'$TOPIC'/sirene_duree/set","state_topic":"'$TOPIC'/sirene_duree","min":5,"max":300,"step":5,"unit_of_measurement":"s","mode":"box","retain":true,"entity_category":"config","icon":"mdi:timer-alert-outline",'"$D"'}'
    echo "$h/number/${TOPIC}_sirene_volume/config$T"'{"name":"Volume de la sirène","unique_id":"'$TOPIC'_sirene_volume","command_topic":"'$TOPIC'/sirene_volume/set","state_topic":"'$TOPIC'/sirene_volume","min":10,"max":120,"step":10,"mode":"slider","retain":true,"entity_category":"config","icon":"mdi:volume-high",'"$D"'}'
    echo "$h/select/${TOPIC}_sirene_son/config$T"'{"name":"Son de la sirène","unique_id":"'$TOPIC'_sirene_son","command_topic":"'$TOPIC'/sirene_son/set","state_topic":"'$TOPIC'/sirene_son","options":["police","pompiers","alerte"],"retain":true,"entity_category":"config","icon":"mdi:bullhorn",'"$D"'}'
    echo "$h/camera/$TOPIC/config$T"'{"name":"Photo","unique_id":"'$TOPIC'_photo","topic":"'$TOPIC'/photo",'"$D"'}'
    echo "$h/button/${TOPIC}_photo_btn/config$T"'{"name":"Prendre une photo","unique_id":"'$TOPIC'_snap","command_topic":"'$TOPIC'/snap/set","payload_press":"snap","retain":true,"icon":"mdi:camera",'"$D"'}'
    # mêmes noms et identifiants que km01 : « Infrarouge » (mode) et « Vision nocturne » (état)
    echo "$h/select/${TOPIC}_infrarouge/config$T"'{"name":"Infrarouge","unique_id":"'$TOPIC'_ir_mode","command_topic":"'$TOPIC'/infrarouge/set","state_topic":"'$TOPIC'/infrarouge/mode","options":["auto","marche","arret"],"retain":true,"icon":"mdi:weather-night",'"$D"'}'
    echo "$h/binary_sensor/${TOPIC}_vision_nocturne/config$T"'{"name":"Vision nocturne","unique_id":"'$TOPIC'_vision_nocturne","state_topic":"'$TOPIC'/vision_nocturne","icon":"mdi:eye-circle-outline",'"$D"'}'
    echo "$h/switch/${TOPIC}_led/config$T"'{"name":"LED d'"'"'état","unique_id":"'$TOPIC'_led","command_topic":"'$TOPIC'/led/set","state_topic":"'$TOPIC'/led","retain":true,"entity_category":"config","icon":"mdi:led-on",'"$D"'}'
    echo "$h/event/${TOPIC}_bouton/config$T"'{"name":"Bouton","unique_id":"'$TOPIC'_bouton","state_topic":"'$TOPIC'/bouton","event_types":["appui","reset_court","reset_long","bouton1","bouton2"],"device_class":"button",'"$D"'}'
    echo "$h/binary_sensor/${TOPIC}_arrachement/config$T"'{"name":"Arrachement","unique_id":"'$TOPIC'_arrachement","state_topic":"'$TOPIC'/arrachement","device_class":"tamper",'"$D"'}'
    echo "$h/sensor/${TOPIC}_pir_cnt/config$T"'{"name":"Réveils PIR","unique_id":"'$TOPIC'_pir_cnt","state_topic":"'$TOPIC'/pir_cnt","state_class":"total_increasing","entity_category":"diagnostic","icon":"mdi:counter",'"$D"'}'
    echo "$h/text/${TOPIC}_ntp/config$T"'{"name":"Serveur NTP","unique_id":"'$TOPIC'_ntp","command_topic":"'$TOPIC'/ntp/set","state_topic":"'$TOPIC'/ntp","max":64,"retain":true,"entity_category":"config","icon":"mdi:clock-check-outline",'"$D"'}'
    echo "$h/sensor/${TOPIC}_charge_etat/config$T"'{"name":"Charge","unique_id":"'$TOPIC'_charge_etat","state_topic":"'$TOPIC'/alim","value_template":"{{ {\"0\": \"non\", \"1\": \"en charge\", \"2\": \"chargée\", \"3\": \"en charge\"}.get(value, value) }}","icon":"mdi:battery-charging",'"$D"'}'
    echo "$h/binary_sensor/${TOPIC}_eco/config$T"'{"name":"Mode économie","unique_id":"'$TOPIC'_eco","state_topic":"'$TOPIC'/eco","entity_category":"diagnostic","icon":"mdi:battery-alert-variant-outline",'"$D"'}'
    echo "$h/switch/${TOPIC}_soleil/config$T"'{"name":"Éveil continu au soleil","unique_id":"'$TOPIC'_soleil","command_topic":"'$TOPIC'/soleil/set","state_topic":"'$TOPIC'/soleil","retain":true,"entity_category":"config","icon":"mdi:solar-power-variant",'"$D"'}'
    for n in "bat_eveil:Batterie pour s’éveiller:%:50:100:mdi:battery-arrow-up" "bat_veille:Batterie pour se rendormir:%:20:100:mdi:battery-arrow-down" "soleil_eveil:Soleil pour s’éveiller:°:-10:60:mdi:weather-sunset-up" "soleil_veille:Soleil pour se rendormir:°:-10:60:mdi:weather-sunset-down"; do
      k=${n%%:*}; r=${n#*:}; nom=${r%%:*}; r=${r#*:}; u=${r%%:*}; r=${r#*:}; mn=${r%%:*}; r=${r#*:}; mx=${r%%:*}; ic=${r#*:}
      echo "$h/number/${TOPIC}_$k/config$T"'{"name":"'"$nom"'","unique_id":"'$TOPIC'_'$k'","command_topic":"'$TOPIC'/'$k'/set","state_topic":"'$TOPIC'/'$k'","min":'$mn',"max":'$mx',"step":1,"unit_of_measurement":"'$u'","mode":"box","retain":true,"entity_category":"config","icon":"'$ic'",'"$D"'}'
    done
    echo "$h/switch/${TOPIC}_sd/config$T"'{"name":"Copie des clips sur carte SD","unique_id":"'$TOPIC'_sd","command_topic":"'$TOPIC'/sd/set","state_topic":"'$TOPIC'/sd","retain":true,"entity_category":"config","icon":"mdi:sd",'"$D"'}'
    echo "$h/sensor/${TOPIC}_sd_libre/config$T"'{"name":"Carte SD","unique_id":"'$TOPIC'_sd_libre","state_topic":"'$TOPIC'/sd_libre","unit_of_measurement":"Mo","entity_category":"diagnostic","icon":"mdi:micro-sd",'"$D"'}'
    echo "$h/binary_sensor/${TOPIC}_continu/config$T"'{"name":"Éveil continu actif","unique_id":"'$TOPIC'_continu","state_topic":"'$TOPIC'/continu","icon":"mdi:white-balance-sunny",'"$D"'}'
    echo "$h/switch/${TOPIC}_maint/config$T"'{"name":"Mode maintenance","unique_id":"'$TOPIC'_maint","command_topic":"'$TOPIC'/maint/set","state_topic":"'$TOPIC'/maint","retain":true,"entity_category":"config","icon":"mdi:wrench-clock",'"$D"'}'
  } | pub ha
}
commande() {   # commande <objet> <valeur>
  case "$1" in
    duree) case "$2" in ''|*[!0-9]*) ;; *) [ "$2" -ge 10 ] && [ "$2" -le 600 ] && echo "$2" > $C/duree.n && mv $C/duree.n $C/duree ;; esac ;;
    maint) if [ "$2" = ON ]; then touch $C/maint; else rm -f $C/maint; fi ;;
    osd) if [ "$2" = ON ]; then rm -f $C/sans_osd; else touch $C/sans_osd; fi ;;   # au prochain flux
    pir) if [ "$2" = ON ]; then rm -f $C/sans_pir; else touch $C/sans_pir; fi; pir_puce ;;
    sirene) case "$2" in *'"state":"ON"'*|ON) sirene ON ;; *) sirene OFF ;; esac ;;   # ON/OFF ou JSON de HA
    sirene_duree) case "$2" in ''|*[!0-9]*) ;; *) [ "$2" -ge 5 ] && [ "$2" -le 300 ] && echo "$2" > $C/sirene_duree.n && mv $C/sirene_duree.n $C/sirene_duree ;; esac ;;
    sirene_volume) case "$2" in ''|*[!0-9]*) ;; *) [ "$2" -ge 10 ] && [ "$2" -le 120 ] && echo "$2" > $C/sirene_volume.n && mv $C/sirene_volume.n $C/sirene_volume ;; esac ;;
    sirene_son) case "$2" in police|pompiers|alerte) echo "$2" > $C/sirene_son.n && mv $C/sirene_son.n $C/sirene_son ;; esac ;;
    infrarouge|ir) case "$2" in auto) rm -f $C/ir ;; marche|arret) echo "$2" > $C/ir.n && mv $C/ir.n $C/ir ;; esac; nuit_calcul ;;
    led) if [ "$2" = ON ]; then rm -f $C/sans_led; else touch $C/sans_led; fi; led_etat ;;
    snap) photo_demande ;;
    releve) touch /tmp/km/releve ;;   # ce réveil ne sert qu'au relevé : pas de flux (voir plus bas)
    sd) if [ "$2" = ON ]; then rm -f $C/sans_sd; else touch $C/sans_sd; fi ;;   # au prochain flux
    soleil) if [ "$2" = ON ]; then touch $C/soleil; else rm -f $C/soleil; fi ;;
    bat_eveil|bat_veille|soleil_eveil|soleil_veille)
      V=${2%.*}; case "$V" in ''|-|*[!0-9-]*|?*-*) ;; *) [ "$V" -ge -10 ] && [ "$V" -le 100 ] && echo "$V" > $C/$1.n && mv $C/$1.n $C/$1 ;; esac ;;
    ntp) case "$2" in *[!A-Za-z0-9.:-]*) ;; '') rm -f $C/ntp ;; *) echo "$2" > $C/ntp.n && mv $C/ntp.n $C/ntp ;; esac ;;
    *) log "commande inconnue : $1 $2"; return ;;
  esac
  log "commande : $1 $2"
  duree
  sirene_reglages
  reglages | pub "cmd-$1"
}
sirene() {   # sirene ON|OFF : son en boucle pendant la durée réglée, état publié au début et à la fin
  P=$(pid_de kmson)
  if [ "$1" = ON ]; then
    [ -n "$P" ] && return
    if economie && [ ! -e $C/maint ]; then log "sirène refusée (mode économie)"; echo "$TOPIC/sirene${T}OFF" | pub sirene-off; return; fi
    sirene_reglages
    (
      echo "$TOPIC/sirene${T}ON" | pub sirene-on
      [ -e $C/sans_led ] || leds 0 1   # LED rouge pendant la sirène
      LD_LIBRARY_PATH=/app/lib $C/kmson -v "$SVOL" -d "$SDUREE" "$(sirene_fichier)" >> $L 2>&1
      led_etat
      echo "$TOPIC/sirene${T}OFF" | pub sirene-off
    ) &
  else
    [ -n "$P" ] && kill $P
  fi
}
# Surveillance pendant le réveil. kmhi -d compte les requêtes de la puce dans /tmp/km/rCMD (« nombre
# octet ») et les appuis sur les boutons du T31 dans /tmp/km/boutonN (« nombre durée_ms ») :
#   r05 PIR, toutes les ~3 s tant qu'il voit du mouvement : mouvement ON au premier, OFF après 15 s sans
#       signal ; réveil par le PIR : ON d'emblée ; état aussi dans /tmp/km/mouvement (prolongation du flux)
#   r04 appui sur le bouton de la puce -> événement « appui » ; r1c arrachement (octet = état) ;
#   r01 « reset » de la puce, bouton0 (reset du T31) : voir reset_bouton
# Vision nocturne recalculée chaque minute. Republié toutes les 20 s (sans message, le courtier coupe
# la connexion de kmpub au bout de 45 s).
champ() { set -- $(cat "$1" 2>/dev/null); echo "${1:-0} ${2:-0}"; }   # « nombre valeur », 0 0 si absent
reset_bouton() {   # reset_bouton <durée_ms> : court = maintenance marche/arrêt, ≥ 3 s = réglages d'usine
  if [ "$1" -ge 3000 ]; then
    ev reset_long
    log "réglages d'usine (bouton reset)"
    rm -f $C/duree $C/sans_osd $C/sans_pir $C/sirene_duree $C/sirene_son $C/sirene_volume $C/ir \
      $C/sans_led $C/ntp $C/maint
    duree; sirene_reglages; pir_puce; nuit_calcul
    clignote 1 5
  else
    ev reset_court
    if [ -e $C/maint ]; then rm -f $C/maint; clignote 1 2; else touch $C/maint; clignote 0 2; fi
  fi
  reglages
}
surveille() {
  i=0; while [ $i -lt 6 ] && [ ! -r /tmp/km/bootinfo ]; do sleep 1; i=$((i + 1)); done
  B=$(cat /tmp/km/bootinfo 2>/dev/null); R=${B#*'"reveil":'}; R=${R%%,*}
  case "$R" in ''|*[!0-9]*) R=0 ;; esac
  ETAT=OFF; CALME=99; ARR=OFF
  if [ -z "$DEJA" ]; then   # une seule fois par réveil (la boucle peut être relancée)
    [ $((R & 2)) != 0 ] && { ETAT=ON; CALME=0; log "réveil par le PIR"
      echo $(( $(cat $C/reveils_pir 2>/dev/null || echo 0) + 1 )) > $C/reveils_pir.n && mv $C/reveils_pir.n $C/reveils_pir
      echo "$TOPIC/pir_cnt$T$(cat $C/reveils_pir)"; }
    [ $((R & 1)) != 0 ] && { ev appui; clignote 0 3; }
    [ $((R & 32)) != 0 ] && { ARR=ON; log "réveil par l'arrachement"; }
  fi
  set -- $(champ /tmp/km/r05); DPIR=$1
  set -- $(champ /tmp/km/r04); D04=$1
  set -- $(champ /tmp/km/r01); D01=$1
  set -- $(champ /tmp/km/r1c); D1C=$1
  set -- $(champ /tmp/km/bouton0); DB0=$1
  set -- $(champ /tmp/km/bouton1); DB1=$1
  set -- $(champ /tmp/km/bouton2); DB2=$1
  echo "$TOPIC/arrachement$T$ARR"
  TOUR=0; NUIT=$(etat_nuit)
  while [ ! -e /tmp/km/fin ]; do
    set -- $(champ /tmp/km/r05)
    if [ "$1" != "$DPIR" ]; then DPIR=$1; CALME=0; else CALME=$((CALME + 1)); fi
    A=$ETAT
    if [ $CALME -lt 15 ]; then ETAT=ON; else ETAT=OFF; fi
    [ "$ETAT" != "$A" ] && log "mouvement $ETAT"
    echo $ETAT > /tmp/km/mouvement
    { [ "$ETAT" != "$A" ] || [ $((CALME % 20)) = 0 ] || [ -z "$DEJA" ]; } && { DEJA=1; echo "$TOPIC/mouvement$T$ETAT"; }
    set -- $(champ /tmp/km/r04); [ "$1" != "$D04" ] && { D04=$1; ev appui; clignote 0 3; }
    set -- $(champ /tmp/km/bouton0); [ "$1" != "$DB0" ] && { DB0=$1; reset_bouton "$2"; }
    set -- $(champ /tmp/km/r01); [ "$1" != "$D01" ] && { D01=$1; log "reset de la puce"; reset_bouton 3000; }
    set -- $(champ /tmp/km/bouton1); [ "$1" != "$DB1" ] && { DB1=$1; ev bouton1; }
    set -- $(champ /tmp/km/bouton2); [ "$1" != "$DB2" ] && { DB2=$1; ev bouton2; }
    set -- $(champ /tmp/km/r1c)
    if [ "$1" != "$D1C" ]; then
      D1C=$1; if [ "$2" != 0 ]; then ARR=ON; else ARR=OFF; fi
      log "arrachement $ARR"; echo "$TOPIC/arrachement$T$ARR"
    fi
    photo_envoi
    TOUR=$((TOUR + 1))
    [ $((TOUR % 300)) = 0 ] && releve
    if [ $((TOUR % 60)) = 0 ]; then
      alim_etat
      nuit_calcul; A=$NUIT; NUIT=$(etat_nuit)
      [ "$NUIT" != "$A" ] && { log "infrarouge $NUIT"; echo "$TOPIC/vision_nocturne$T$NUIT"; }
    fi
    sleep 1
  done
}
sd_monter
mkdir -p /tmp/km; rm -f /tmp/km/fin /tmp/km/releve
# cause du réveil (bootinfo de kmhi). 128 seul : réveil de la puce sans détection ni demande, en
# boucle quand la caméra est sur alimentation (charge) : pas de flux, état publié puis veille
i=0; while [ $i -lt 6 ] && [ ! -r /tmp/km/bootinfo ]; do sleep 1; i=$((i + 1)); done
RB=$(cat /tmp/km/bootinfo 2>/dev/null); RB=${RB#*'"reveil":'}; RB=${RB%%,*}; case "$RB" in ''|*[!0-9]*) RB=0 ;; esac
SEUL128=0; [ "$RB" = 128 ] && SEUL128=1
if [ $MQ = 1 ]; then
  ( while [ ! -e /tmp/km/fin ]; do surveille | pub pir; DEJA=1; sleep 2; done ) &
else
  surveille > /dev/null &
fi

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
  ABO=$!   # nom à part : continu_ok écrasait S avec le seuil du soleil ; à 0, « kill 0 » tuait tout le
           # groupe, ce script compris, avant l'ordre de veille (boucles des 21 et 23/12/2026)
  sleep 2          # laisse arriver les commandes retenues (durée, maintenance, relevé) avant le flux
  duree
  [ -e /tmp/km/releve ] || [ $SEUL128 = 1 ] || etat ON
fi

# ---- flux ----------------------------------------------------------------------------------------
E=$E_OSD
# réveil de relevé (commande « releve » de HA, réveil à distance seul) : état publié, pas de flux
if [ "$(cat /tmp/km/mouvement 2>/dev/null)" != ON ] && { [ $SEUL128 = 1 ] || { [ -e /tmp/km/releve ] && [ $((RB & 8)) != 0 ] && [ $((RB & 3)) = 0 ]; }; }; then
  if [ $SEUL128 = 1 ]; then log "réveil 128 seul : pas de flux"; else log "réveil de relevé : pas de flux"; fi   # l'état (batterie, signal, dernier contact) part juste après
  sleep 5
else
  [ -e /tmp/km/releve ] && { rm -f /tmp/km/releve; [ $MQ = 1 ] && etat ON; }   # PIR ou bouton : flux normal
  log "flux $DUREE s vers $URL"
  LD_LIBRARY_PATH=/app/lib $C/kmimp -r "$URL" -t "$DUREE" -s $E -j /tmp/km/photo.jpg $(clip) >> $L 2>&1
  log "fin du flux ($?)"
fi
# mouvement encore vu par le PIR : le flux continue, 30 s de plus à chaque fois, 5 min au plus
EN_PLUS=0
while [ "$(cat /tmp/km/mouvement 2>/dev/null)" = ON ] && [ $EN_PLUS -lt 300 ] && ! economie; do
  log "mouvement : flux prolongé de 30 s"
  LD_LIBRARY_PATH=/app/lib $C/kmimp -r "$URL" -t 30 -s $E -j /tmp/km/photo.jpg $(clip) >> $L 2>&1
  EN_PLUS=$((EN_PLUS + 30))
done
# éveil continu au soleil : flux sans fin tant que les conditions tiennent (relevées chaque minute),
# une photo toutes les 10 min
if continu_ok entree; then
  { [ -e /tmp/km/releve ] || [ $SEUL128 = 1 ]; } && [ $MQ = 1 ] && etat ON   # réveil sans flux : caméra Frigate allumée
  log "éveil continu au soleil (batterie $PCT %, soleil $SOLH°)"
  echo ON > /tmp/km/continu; echo "$TOPIC/continu${T}ON" | pub continu
  N=0
  while continu_ok maintien; do
    # sans carte SD : flux sans fin (-t 0) ; avec : tranches d'un peu moins de 10 min (un clip par
    # tranche), finies juste avant un contrôle, qui relance aussitôt (à 600 s, 1 min de trou à chaque fois)
    if [ -n "$SD" ] && [ ! -e $C/sans_sd ]; then TR=590; else TR=0; fi
    [ -n "$(pid_de kmimp)" ] || LD_LIBRARY_PATH=/app/lib $C/kmimp -r "$URL" -t $TR -s $E -j /tmp/km/photo.jpg $(clip) >> $L 2>&1 &
    sleep 60; N=$((N + 1)); [ $((N % 10)) = 0 ] && touch /tmp/km/photo_demande
  done
  P=$(pid_de kmimp); [ -n "$P" ] && kill $P; sleep 3
  log "fin de l'éveil continu (batterie $PCT %, soleil $SOLH°)"
  echo OFF > /tmp/km/continu; echo "$TOPIC/continu${T}OFF" | pub continu
fi
[ $MQ = 1 ] && etat OFF

# mode maintenance : reste allumée (SSH, tunnel) tant que le fichier « maint » est là, 30 min au plus
# (comme km01 : une maintenance oubliée viderait la batterie) ; la remettre depuis HA pour 30 min de plus
i=0
while [ -e $C/maint ]; do
  sleep 5; i=$((i + 5))
  if [ $i -ge 1800 ]; then
    rm -f $C/maint; log "maintenance arrêtée après 30 min"
    echo "$TOPIC/maint${T}OFF" | pub maint-fin
  fi
done
# sirène en cours : on la laisse finir (5 min au plus)
i=0; while [ -n "$(pid_de kmson)" ] && [ $i -lt 300 ]; do sleep 1; i=$((i + 1)); done

log "veille"
touch /tmp/km/fin   # arrête la surveillance (PIR, boutons)
[ -n "$SD" ] && { sync; umount $SD; }
sleep 2
leds 0 0
[ -n "$ABO" ] && kill $ABO 2>/dev/null
for p in /proc/[0-9]*; do [ "$(cat $p/comm 2>/dev/null)" = kmpub ] && kill ${p#/proc/}; done
sync
# ordre de veille à la puce (commande 03, comme ppsapp) : sans lui, une coupure par simple arrêt du
# battement est prise pour une panne et la puce rallume le SoC ~30 s plus tard, en boucle
kill -USR1 $H
sleep 2
# toujours allumée 2 s après l'ordre : la puce ne l'a pas pris (elle rallumera le SoC, cause 128) ;
# noté dans le journal en flash avec les dernières lignes de kmhi (réponse de la puce)
{ a=; b=; c=; while read -r l; do a=$b; b=$c; c=$l; done < /tmp/kmhi.log
  echo "$(date '+%F %T') toujours allumée 2 s après l'ordre de veille | $a | $b | $c" >> $C/journal; sync; } 2>/dev/null
sleep 3
kill $H
