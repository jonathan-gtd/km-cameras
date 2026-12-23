# km03 : maintien de connexion et réveil par le cloud Meari

Relevé sur une capture du trafic de km03 faite sur le routeur pendant une session de l'appli CloudEdge
(`captures/km03/km03-cloudedge-20261215.pcap`, hors dépôt : elle contient des jetons du cloud).

## Rôles

- La puce Wi-Fi (HiSilicon Hi3861L, reliée au T31 en SDIO par `pps_devlink.ko`) garde **seule** une
  connexion TCP ouverte vers le serveur de maintien Meari (`8.211.15.111:18675` dans la capture),
  pendant que le Linux du T31 est éteint.
- Pour réveiller la caméra, le serveur envoie une trame « réveil » sur cette connexion. La puce allume
  alors le T31, et `ppsapp` ouvre ses propres connexions (`:18665`, API HTTPS `openapi-euce.mearicloud.com`).
- La vidéo de l'appli passe ensuite **en local**, en UDP direct entre la caméra et le téléphone (P2P Meari).

## Format des trames (port 18675)

```
e6 | sens | b1/b2 | commande | d1 e6 | longueur (16 bits LE) | charge utile JSON | somme | 9d
```

| Octets | Valeur |
|---|---|
| 0 | `e6` |
| 1 | `a2` venant de la caméra, `a5` venant du serveur |
| 2 | `b1` ou `b2` (rôle exact inconnu) |
| 3 | `d0` maintien, `d1` réveil |
| 4–5 | `d1 e6` |
| 6–7 | longueur de la charge utile, petit-boutiste |
| 8… | charge utile JSON (peut être vide) |
| avant-dernier | somme des octets de la charge utile, modulo 256 |
| dernier | `9d` |

Exemples :

- maintien, caméra → serveur : `e6 a2 b1 d0 d1 e6 1b 00` `{"uuid":"<16 hex>"}` `06 9d` ;
- accusé, serveur → caméra : `e6 a5 b2 d0 d1 e6 00 00 00 9d` ;
- réveil, serveur → caméra :
  `{"sid":"…","local":{"ip":["…","192.168.2.22"],"port":16685},"attach":{"awaken_type":1}}`
  (adresse locale du téléphone pour le P2P), puis `{"attach":{"awaken_type":1}}` seul ; la caméra
  répond par une trame de maintien.

Une trame vide `e6 a2 b1 d0 d1 e6 00 00 00 9d` (maintien sans uuid) arrive juste après la connexion,
puis toutes les 30 s tant que la caméra ne s'est pas présentée. Elle doit être accusée : sans accusé, la
puce ferme la liaison après trois maintiens et se reconnecte, et kmcloud ne la connaît plus (réveil
impossible). Le serveur Meari n'en reçoit pas
dans les captures avec `ppsapp` (hypothèse non vérifiée : `ppsapp` redonne l'uuid à la puce avant chaque
veille ; sans lui, la puce finit par n'envoyer que des maintiens vides). kmcloud 2.4.1 les accuse et reconnaît la puce à son adresse
(`--meari-adresse=<uuid>=192.168.2.37`).
Le réveil vers kmcloud est validé (15/12/2026) : `POST /reveil/<uuid>`, puce réveillée en ~1 s,
elle répond `e6 a2 b2 d1` `{"uuid":…}`.

## Configuration (UDP 9263)

Sans serveur de maintien joignable, la puce résout `euce.mearicloud.com` et demande la configuration en
UDP vers le port 9263 (toutes les ~5 min, une fois par seconde pendant l'essai) ; elle ne réessaie pas le
TCP tant qu'elle n'a pas de réponse. Même cadre que plus haut, octets 1–4 = `a2 b1 c7 d3` (demande) et
`a3 b2 c7 d3` (réponse) :

- demande : `{"action":"conf","uuid":"<16 hex>","ver":721}` ;
- réponse : `{"contact":{"ip":"8.211.4.217","port":18675},"host":"natsvreuce16.mearicloud.com",
  "dns":{"ip":"8.211.4.217","port":18671},"dnssvr":{"ip":"47.91.73.19","port":9265},
  "dnssvr_host":"euce.mearicloud.com"}`. `contact` est le serveur de maintien.

kmcloud répond lui-même (`MeariConf`, `--port-meari-conf`, défaut 9263) avec sa propre adresse. Le routeur
renvoie vers 192.168.2.39 le TCP 18675 et l'UDP 9263 venant de la MAC de km03
(`/etc/nftables.d/21-km03-maintien-meari.nft`).

## Netlink entre ppsapp et la puce

`ppsapp` parle à `pps_devlink.ko` en netlink **protocole 28** (pid 1100). Le module renvoie la réponse au
dernier émetteur : pour interroger la puce soi-même (`km03/src/kmhi.c`), geler `ppsapp` (`kill -STOP`)
le temps de la commande — moins de 15 s, sinon le chien de garde redémarre la caméra.

- cadre externe : `55 type seq16 compteur16 long16`, type `06` requête synchrone / `07` réponse,
  `01`/`02` asynchrone, `04` battement de la puce chaque seconde ;
- cadre interne : `55 seq8 cmd 00 | 00 00 long 00 | données`, long = 8 + données.

Commandes relevées dans `ppsapp` (`hal/pps_hi3861l_api.c`) : `03` veille (`{param, 0, plan_diff}`),
`08` redémarrage, `16` PIR, `1a` intervalle d'alarme, `24` infos de démarrage (décodées dans `km03-video.md`), `28`/`29` lire/écrire le
serveur Meari (écrire est accepté mais sans effet visible), `2b` appareil en ligne, `31` cadence du maintien.

## Garder le T31 allumé sans ppsapp

La puce coupe l'alimentation du T31 environ 10 s après la dernière trame `55 04` **venant du T31** : c'est
au T31 d'envoyer ce battement, chaque seconde (8 octets `55 04 00 00 00 00 00 00`). La puce n'en envoie
pas de son côté une fois `ppsapp` arrêté. `kmhi -d -w` (démon) le fait. Il nourrit aussi `/dev/watchdog`
(écrire `k`), envoie la commande `02` (état : batterie, Wi-Fi) toutes les 9 s et répond aux requêtes
`55 01 … cmd 05` de la puce. Essai du 15/12 : `ppsapp` tué à 6,7 s, caméra toujours allumée à 114 s.

## Mise en veille

Commande `03`, données `{param u32, 0, plan_diff u32}`. `ppsapp` l'envoie avec `param = 1` après
`sync`, `pps_sd_deinit` et l'arrêt du flux, puis attend 10 s (appel à `0x42b6b4` dans ppsapp).
`kill -USR1` sur `kmhi -d` l'envoie avec `{1, 0, 0}` : la caméra s'éteint dans la seconde et kmcloud la
voit en veille (`etat 3`) ; le réveil par kmcloud marche ensuite (vérifié le 16/12/2026, réveil en 2 s).

**L'ordre de veille est indispensable.** Arrêter seulement le battement coupe bien l'alimentation, mais
la puce prend cela pour une panne et rallume le T31 une trentaine de secondes plus tard : relevé le
16/12/2026, km03 rallumée toutes les 100 s (60 s de flux à chaque fois), sans aucune demande de
kmcloud. Avec l'ordre de veille en fin de `local.sh`, plus aucun réveil spontané ce jour-là.

**Boucles des 21 et 23/12/2026 : l'ordre ne partait plus.** `local.sh` gardait dans `S` le PID de l'abonnement
MQTT, et `continu_ok` y écrivait le seuil du soleil. Avec `soleil_eveil` à 0 et le soleil qui remonte (dès le
milieu de la nuit solaire, vers 1 h), la fin du script faisait `kill 0` : tout le groupe de processus mourait,
`local.sh` et `kmhi` compris, avant l'ordre de veille. Signature : connexions MQTT et SSH fermées à la même
milliseconde, rallumage du T31 ~32 s plus tard avec la cause du réveil précédent (8 ou 128), et jamais la note
« toujours allumée 2 s après l'ordre ». Corrigé en séparant les deux variables (`ABO`, `SEUIL`).
Essais du 23/12 : ordre envoyé à la main, 10 veilles sur 10 tenues, en trame de type 01 comme 06 (le type ne
compte pas) ; script corrigé, 3 sur 3. N'explique pas les réveils où la puce redémarre (`horloge_puce` ≈ 9 s).

## À trouver

- La valeur de `plan_diff` qui veut dire « pas de réveil programmé ».
- (Vidéo : faite sans `ppsapp`, voir `km03-video.md`.)
