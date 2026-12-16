# kmcloud

Cloud local pour les caméras JUAN/EseeCloud sur batterie (testé sur deux caméras du même
boîtier, KM01 et KM02 : SoC Anyka AK3918, puce Wi-Fi AIC8800M40B). Il remplace les serveurs dvr163 pour la puce Wi-Fi, qui garde une
connexion pendant que le reste de la caméra dort, et rallume la caméra sur demande.

- **Annuaire** (HTTP, port 80) : `POST /address/deviceV3` → adresse du serveur de maintien.
- **Maintien** (WebSocket, port 19000) : trames ARQ `AB BC CD DE` + 7 × u32 ; ouverture, identification,
  maintien toutes les 60 s, réveil (`0x12d` puis `0x00e`), état de la caméra (`0x259`).
- **Home Assistant** (MQTT, découverte) : bouton « Réveiller », liaison de veille, état ; une commande
  de HA pour une caméra endormie (`<appareil>/+/set`) la réveille.
- **Contrôle** : `POST /reveil/<id>`, `GET /etat`, réservés au préfixe `--controle`.
- **Caméras Meari/CloudEdge** (KM03 : SoC Ingenic T31, puce Wi-Fi Hi3861L) : la puce demande l'adresse
  de son serveur en UDP (port 9263, `--port-meari-conf`, `{"action":"conf"}`) ; kmcloud lui donne la
  sienne, puis elle garde une connexion TCP (port 18675, `--port-meari`). Trames `e6 … 9d` à charge
  JSON : maintien `{"uuid":…}` ou vide, accusé dans les deux cas (sans accusé, la puce ferme au bout de
  trois maintiens et rallume la caméra), réveil `{"attach":{"awaken_type":1}}`. L'id de la puce est son
  `uuid` (`--appareil=<uuid>=km03`) ; une puce qui n'envoie que des maintiens vides est reconnue à son
  adresse (`--meari-adresse=<uuid>=<ip>`). Le routeur renvoie vers kmcloud ces deux ports venant de la caméra.

La vidéo ne passe pas par kmcloud : la caméra pousse elle-même son flux RTSP vers go2rtc (Frigate).
Sa page web de réglage et son SSH de secours passent par un tunnel inversé standard (dropbear) vers un
serveur SSH, pas par ici.

La puce garde pour elle tout le trafic qui vient de l'adresse de son serveur de maintien : kmcloud doit
avoir une adresse à lui (seconde adresse de l'hôte, par exemple), et le DNS de la caméra doit renvoyer
`*.dvr163.com` vers cette adresse.
Firmware de la caméra : [km01-firmware](https://github.com/jonathan-gtd/km01-firmware) (kmpower : séquence
d'appairage de la puce, `cloud.conf`).

Lancement : `python kmcloud.py --ip=<adresse dédiée> --mqtt-hote=<courtier> --appareil=<id de la puce>=km01`
(une option `--appareil` par caméra ; mot de passe MQTT dans `KMCLOUD_MQTT_MDP`), ou l'image Docker
(`Dockerfile`). L'id de la puce : les chiffres qui suivent `B1E1` dans son n° de série (`JAB1E1…`,
`cloud.conf` du firmware), 13 ou 10 selon la caméra.

Licence : GPL-2.0-or-later.
