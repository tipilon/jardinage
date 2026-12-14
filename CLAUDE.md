# CLAUDE.md — Projet jardinage (contrôleur pour une amie)

Projet démarré le 4 déc. 2026. Langue : français québécois.
Façon de travailler : celle du CLAUDE.md parent (Projets) : une étape à la fois,
vérifier les sources avant d'affirmer un fait technique, marquer toute hypothèse comme telle.

## But

Contrôleur de jardinage pour **une amie** de Marc (ci-dessous « l'utilisatrice »). Elle **n'a pas Home Assistant** :
l'appareil doit fonctionner seul.

Minimum demandé par Marc (4 déc. 2026) :
1. mesurer l'humidité du sol ;
2. avertir quand le sol est trop sec ;
3. garder un journal des mesures ;
4. si possible, afficher un petit graphique sur une page web servie par l'ESP32.

## Décisions

- ESP32 + PlatformIO (C++), comme moule et inverter-lora.
- Pas de Home Assistant.
- Carte : **ESP32-DevKitC** (choix de Marc, 13 déc.), `board = esp32dev`.
- Choix de Marc, 13 déc. : **Wi-Fi de l'utilisatrice** (heure par NTP), **alimentation sur prise / adaptateur
  USB** (toujours allumé), **une mesure aux 5 min**, **historique d'un an**.
- Page web (choix de Marc, 13 déc.) : humidité **en %** ; graphique sur **7 jours** seulement.
- Avertissement (choix de Marc, 13 déc.) : **notification sur le cellulaire par ntfy.sh, comme moulé** ;
  l'utilisatrice a un **iPhone** ; **seuil et fréquence des rappels réglables sur la page**.

## Matériel (vérifié le 13 déc. 2026)

- Lu sur la carte avec `esptool.py v4.11.0 --port COM8 flash_id` : **ESP32-D0WD-V3, rév. 3.1**,
  Wi-Fi + BT, double cœur 240 MHz, quartz 40 MHz, **flash 4 Mo** (fabricant 0x85, device 0x2016),
  tension flash 3,3 V. Concorde avec `esp32dev.json` de PlatformIO
  (espressif32 6.13.0 : flash 4 Mo, 240 MHz, mode DIO).
- Pont USB-série **CH340** (VID:PID 1A86:7523) → **COM8** sur le PC de Marc.
- Attention : **COM4** (303A:1001, USB natif Espressif, donc puce S3/C3/C6) est une autre carte,
  peut-être en service. Ne pas y téléverser ; le port est fixé dans `platformio.ini`.
- La carte contenait un ancien micrologiciel ESPHome (vu sur la sortie série) ; **écrasé le 13 déc.**
  avec l'accord de Marc.
- Capteur (photo de Marc, 13 déc.) : **Capacitive Soil Moisture Sensor v2.0, HW-390** (PCB daté 20190515).
  Connecteur 3 fils : **GND noir, VCC rouge, AOUT jaune**. Puce U1 à 8 pattes et U2 à 3 pattes :
  inscriptions illisibles sur la photo. La ligne blanche sur le PCB sépare la sonde de l'électronique.

## ADC de l'ESP32 (vérifié dans le code installé, Arduino-ESP32 2.0.17 / ESP-IDF 4.4)

Fichiers dans `~/.platformio/packages/framework-arduinoespressif32/` :
- `tools/sdk/esp32/include/driver/include/driver/adc.h` l. 365 : sur ESP32, si le Wi-Fi est démarré,
  `adc2_get_raw()` « will always fail with ESP_ERR_TIMEOUT » → **capteur sur l'ADC1 seulement**.
- `tools/sdk/esp32/include/soc/esp32/include/soc/adc_channel.h` : ADC1 = GPIO36, 37, 38, 39, 32, 33,
  **34 (ADC1_CHANNEL_6)**, 35.
- `cores/esp32/esp32-hal-adc.c` : atténuation par défaut 11 dB (`__analogAttenuation = 3`) ;
  `analogReadMilliVolts()` convertit avec `esp_adc_cal_characterize()` (étalonnage eFuse ;
  esptool indique « VRef calibration in efuse » pour cette puce).

## Câblage (choisi le 13 déc.)

- Capteur : noir → **GND**, rouge → **3V3**, jaune → **GPIO34**.
- Position sur une DevKitC V4 officielle (guide Espressif, connecteur J2, 19 broches) :
  **3V3 = broche 1**, **IO34 = broche 5**, **GND = broche 14** (aussi GND sur J3, broches 1 et 7).
  https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html
  La carte de Marc a un CH340 (probablement un clone) : se fier à la sérigraphie.
  Les 3 broches ne se suivent pas : le boîtier Dupont 3 contacts ne s'enfiche pas d'un bloc.
- Pourquoi 3V3 et non 5 V : la sortie AOUT est produite par le module à partir de sa propre
  alimentation, donc à 3,3 V elle ne peut pas dépasser 3,3 V (raisonnement, pas de schéma vérifié).
  À 5 V, ça dépendrait du régulateur U2, non identifié.
- **Hypothèse** : le module fonctionne à 3,3 V. Si la lecture ne change pas entre l'air et l'eau,
  lire l'inscription de U1 et U2 et vérifier leurs fiches techniques.
- **Longueur du fil capteur–ESP32** (question de Marc, 13 déc.) : aucune limite publiée (capteur générique,
  sans fiche officielle). Le fil ne porte que l'alimentation et une tension qui varie lentement ; la mesure
  se fait sur la sonde. Chute de tension négligeable (en supposant ≤ 10 mA : 10 m de 24 AWG ≈ 8 mV,
  constante, effacée par l'étalonnage). La vraie limite : les parasites. Estimation non testée : fils
  ordinaires jusqu'à 2–3 m ; au-delà, câble Ethernet (signal torsadé avec un GND), ou ESP32 près du
  capteur avec une rallonge USB. → Tester avec le câble final (stabilité des mV, air / eau) et refaire
  l'étalonnage avec lui.

## Voyant Wi-Fi (ajouté le 13 déc., demande de Marc)

- DEL sur **GPIO2** : clignote (0,5 s allumée, 0,5 s éteinte) quand le Wi-Fi n'est pas relié, reste allumée
  quand il l'est (`WiFi.status() == WL_CONNECTED`, mis à jour à chaque tour de `loop()`).
- La DevKitC V4 officielle n'a qu'une « 5V Power On LED », aucune DEL programmable (guide Espressif,
  « Functional Description », lien ci-dessus). La carte de Marc (une copie, avec CH340) en a une sur GPIO2,
  allumée à l'état haut : vérifié le 13 déc. (bouton EN → clignote pendant la connexion, puis reste allumée).
- Dans un boîtier, une DEL externe (avec une résistance d'environ 220 Ω) serait plus visible.

## Étalonnage (capteur à 3V3, GPIO34, moyenne de 16 lectures)

- 13 déc., **dans l'air : 2838–2840 mV** (6 lectures en 12 s). Broche en l'air avant câblage : ~220 mV.
- 13 déc., **dans l'eau (jusqu'à la ligne blanche) : 1281–1285 mV**, plateau atteint après ~1 min.
  Descente observée : 2288 mV à la première lecture, environ −45 à −60 mV aux 2 s, puis ralentissement
  vers 1300 mV. Cause non vérifiée. Le module fonctionne donc à 3,3 V (hypothèse confirmée).
- 13 déc., programme de l'étape 3 (**Wi-Fi actif**), capteur sorti de l'eau puis à l'air :
  2456 mV à 23:08 UTC (encore mouillé), **2908 mV** à 23:10 UTC, soit ~70 mV au-dessus de l'air
  mesuré sans Wi-Fi. Cause non vérifiée (hypothèses : Wi-Fi actif, main près du capteur à la 1re
  mesure). → Refaire air / eau avec le programme final avant de fixer l'échelle.
- 13 déc., **Wi-Fi actif, dans l'eau, 23:40–23:50 UTC : 1262–1291 mV** (7 lectures, moyenne ~1280) :
  créneaux 1269, 1262 ; démarrages 1273, 1281, 1289, 1291, 1286 (les lectures juste après un
  démarrage semblent un peu plus hautes ; cause non vérifiée, peut-être le Wi-Fi qui se connecte).
- 13 déc., **Wi-Fi actif, dans l'air, 23:10–23:35 UTC : 2867–2908 mV** (journal).
- **Décision (recommandée à Marc le 13 déc.)** : garder AIR_MV = 2908 et EAU_MV = 1283. Les deux tombent
  dans les intervalles mesurés avec le Wi-Fi ; les changer déplacerait l'échelle de moins de 2 %.
  Variation observée ±15 mV ≈ ±1 % de l'échelle. Reste : choisir le seuil dans de la vraie terre.
- Écart air → eau : ~1555 mV. Ce sont les extrêmes ; le seuil « trop sec » se choisira dans la terre réelle
  (terre sèche, puis juste après arrosage).

## Journal (étape 3, `src/main.cpp`)

- Mesure aux créneaux de 5 min alignés sur l'heure UTC (:00, :05…), plus une au démarrage.
  Rien n'est enregistré tant que l'heure n'est pas réglée par NTP (`pool.ntp.org`, lancé à la
  première connexion Wi-Fi).
- Fichiers LittleFS `/AAAA-MM.bin` (mois UTC), enregistrements de 6 octets : heure UTC en s (uint32)
  puis mV bruts (uint16), petit-boutiste. On stocke les mV bruts : l'étalonnage pourra changer.
  Au premier enregistrement d'un nouveau mois, on efface les mois de plus d'un an (13 fichiers gardés).
- Place : 13 × 31 × 288 × 6 o ≈ 700 Ko. Partition de données `spiffs` = 0x160000 (1,375 Mo) dans
  `tools/partitions/default.csv`, table choisie par défaut (`tools/platformio-build.py`, la carte
  `esp32dev` n'en impose pas). `LittleFS.begin()` utilise l'étiquette `spiffs` par défaut (`LittleFS.h`).
- **Coupure de courant** : la flash garde les fichiers. LittleFS (Arduino : `esp_littlefs`, voir
  `LittleFS.cpp`) est fait pour les coupures : « if power is lost the filesystem will fall back to the
  last known good state » ; les écritures sont validées au `close()`
  (https://github.com/littlefs-project/littlefs, README). Le code ferme le fichier après chaque mesure :
  une coupure fait perdre au pire la mesure en cours. Ce qui se perd vraiment : l'heure. Au retour du
  courant, aucune mesure tant que Wi-Fi + NTP ne l'ont pas rendue → trou dans le journal.
- **Testé le 13 déc.** : journal conservé après redémarrages et après une vraie coupure (USB débranché
  ~10 s) : 4 mesures avant, 5 au démarrage suivant ; reconnexion Wi-Fi et reprise des mesures seules.
- Téléverser un nouveau programme n'efface pas le journal : l'envoi écrit à 0x8000, 0xe000, 0x10000…
  (sortie de `pio run -t upload`), loin de la partition de données à 0x290000. Seuls un effacement
  complet (`pio run -t erase`) ou un changement de table de partitions l'effaceraient.
- Vérifié dans le code : `WiFiSTA.cpp` `_autoReconnect = true` ; NTP refait toutes les 3 h
  (`CONFIG_LWIP_SNTP_UPDATE_DELAY 10800000`, sdkconfig.h) ; `File::name()` rend le nom sans chemin ;
  `File::size()` fait un `stat()` du chemin (pas fiable sur un fichier ouvert en écriture).

## Page web (étape 4, `include/page.h`)

- `WebServer` intégré (port 80), démarré à la première connexion Wi-Fi. `/` = la page ;
  `/journal/AAAA-MM.bin` = fichiers du journal bruts (`serveStatic`, `Cache-Control: no-store`,
  `application/octet-stream` par défaut ; mois absent → 404). Testé avec curl le 13 déc.
- Tout le calcul est dans le navigateur : % = (AIR_MV − mV) / (AIR_MV − EAU_MV), borné 0–100,
  avec **AIR_MV = 2908, EAU_MV = 1283** (provisoire, constantes en tête du script de la page).
  Heures à l'heure locale du téléphone. Courbe interrompue si > 15 min entre deux mesures.
- Contenu : grand chiffre (dernière mesure), courbe 7 jours avec survol (ligne verticale + bulle),
  tableau par jour (min / max / dernière), thème clair et sombre (palette de référence du skill dataviz).
- Rendu vérifié le 13 déc. par captures Chrome sans fenêtre (cadres de 360, 390 et 900 px, clair et
  sombre, survol simulé). Le script de validation des couleurs n'a pas été lancé (Node absent du PC).
- Ajout du 13 déc. (demande de Marc) : carte **« Une journée »** avec sélecteur de date (min. = 1er du
  mois il y a un an, max. = aujourd'hui) → courbe de minuit à minuit, heure locale, repères aux 3 h
  (6 h si étroit), « Min. · max. » ou « Aucune mesure ce jour-là ». Même fonction `dessiner()` que
  la courbe 7 jours ; fichiers mensuels gardés en mémoire pendant la visite. Testé par captures
  (aujourd'hui, jour vide, 375 et 560 px). Page : 13,9 Ko ; programme : 77,5 % de app0.
- Adresse de la page : **http://jardin.local/** (mDNS, `ESPmDNS`, service http/tcp/80, lancé à la
  première connexion), ou l'adresse IP affichée sur le port série au démarrage. Même nom pour le DHCP
  (`WiFi.setHostname()`, à appeler avant `WiFi.begin()` : le nom est appliqué par `WiFi.mode()`,
  `WiFiGeneric.cpp`). Testé le 13 déc. depuis le PC Windows de Marc : curl HTTP 200 et ping OK par le
  nom. iPhone : Bonjour = mDNS, à confirmer chez l'utilisatrice. Android : non vérifié.
  Moulé fait pareil (`moule-esp32.local`, par ArduinoOTA).
- Depuis l'étape 5 : l'étalonnage (`AIR_MV`, `EAU_MV`) est dans `main.cpp` et la page le lit par
  `GET /reglages` → `{"seuil","rappel_h","air_mv","eau_mv"}`. `POST /reglages` (formulaire
  `seuil` 1–99, `rappel_h` 0–168) → sauvegarde en NVS (`Preferences`, espace « jardin »), sinon 400.
  Pas de mot de passe : toute personne sur le Wi-Fi de l'utilisatrice peut changer les réglages.

## Avis « trop sec » (étape 5)

- Même méthode que moulé (`moule/src/notifier.cpp`) : POST HTTPS sur `https://ntfy.sh/<NTFY_TOPIC>`,
  `WiFiClientSecure` + `setInsecure()` (pas de vérification du certificat), en-têtes `Title`,
  `Priority`, `Tags`. Sujet aléatoire dans `secrets.h` (généré le 13 déc.).
- Logique, à chaque mesure : % < seuil → « Jardin : sol trop sec » (priorité high) ; % ≥ seuil + 5
  → « Jardin : sol de nouveau humide » (default) ; toujours sec et `rappel_h` écoulées depuis le
  dernier avis → « Jardin : rappel, sol trop sec ». L'état ne change que si ntfy répond 200 (sinon
  nouvel essai à la mesure suivante). L'état n'est pas gardé : après un redémarrage, un sol sec
  redonne un avis. Valeurs de départ : seuil 30 %, rappel 24 h (provisoires).
- Docs ntfy (https://docs.ntfy.sh/publish/ et /faq/, lues le 13 déc.) : « the topic is essentially a
  password » ; sujet `[-_A-Za-z0-9]`, 64 caractères max ; priorités min / low / default / high /
  urgent ; « ntfy supports UTF-8 in HTTP headers, but not every library […] does » → titres sans
  accents, accents dans le message ; limites : rafale de 60 requêtes puis 1 aux 10 s (FAQ) ;
  messages gardés 12 h ; appli iOS « very bare bones and quite frankly a little buggy » (FAQ).
- Testé le 13 déc. : ntfy répond HTTP 200 ; message relu par `GET https://ntfy.sh/<sujet>/json?poll=1` :
  titre, priorité 4, étiquettes et accents corrects. Réception sur iPhone **pas encore testée**.
- Testé le 13 déc. : capteur mis dans l'eau → « sol de nouveau humide » envoyé à 23:40:02 UTC (relu sur ntfy).
- 13 déc. : Marc confirme que les avis arrivent sur son cellulaire. Reste à tester sur l'iPhone de l'utilisatrice.

## À définir

- Nombre de capteurs (pots, plates-bandes, zones).
- **Avertissement « trop sec »** : sur la page web seulement, voyant ou buzzer sur l'appareil,
  ou notification sur le téléphone de l'utilisatrice (demande un service externe, à choisir).
- Intérieur (pots) ou extérieur (potager) : boîtier, étanchéité. Le Wi-Fi de l'utilisatrice doit s'y rendre.
- **Seuil « trop sec »** : à choisir dans la terre réelle ; réglable par l'utilisatrice ou fixe ?
- Changer le Wi-Fi sans reflasher (pour l'installation chez l'utilisatrice) : pour l'instant, il est dans
  `secrets.h`, à la compilation.

## Plan (provisoire)

1. ~~Inventaire → choisir la carte et le capteur, puis écrire `platformio.ini`.~~ Fait le 13 déc.
2. ~~Lire le capteur sur le port série ; étalonner sec / mouillé.~~ Fait (à refaire avec le Wi-Fi actif).
3. ~~Journal des mesures en mémoire flash, avec l'heure.~~ Fait, coupure de courant testée.
4. ~~Page web : valeur actuelle, graphique.~~ Fait le 13 déc. Le seuil viendra avec l'étape 5.
5. ~~Avertissement « trop sec ».~~ Fait le 13 déc. ; reste à tester la réception sur iPhone.
6. Installation chez l'utilisatrice (Wi-Fi, boîtier, alimentation).

Secrets (Wi-Fi de l'utilisatrice, etc.) : dans `include/secrets.h`, exclu de Git.
