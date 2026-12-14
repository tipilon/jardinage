# Jardinage

Contrôleur de jardinage autonome pour une amie : humidité du sol, avertissement quand c'est trop sec,
journal des mesures et petit graphique sur une page web servie par l'ESP32.

## Matériel

- ESP32-DevKitC (ESP32-D0WD-V3, flash 4 Mo)
- Capteur d'humidité capacitif v2.0 (HW-390) : GND, 3V3, GPIO34
- Voyant Wi-Fi sur GPIO2 : clignote sans Wi-Fi, reste allumé quand le Wi-Fi est relié
  (la DEL de GPIO2 est sur la copie de DevKitC utilisée ; la DevKitC officielle n'en a pas)

## Fonctionnement

- Une mesure aux 5 min, gardée un an dans la flash (un fichier par mois)
- Heure par Internet (NTP) sur le Wi-Fi de la maison ; alimentation sur prise
- Page web : humidité en %, courbe des 7 derniers jours, courbe d'une journée au choix,
  tableau par jour, réglages (seuil « trop sec », fréquence des rappels)
- Avis sur le cellulaire par ntfy.sh : sol trop sec, rappels, sol de nouveau humide

## Mise en route

1. Copier `include/secrets.exemple.h` en `include/secrets.h` et y mettre le Wi-Fi et un nom de
   sujet ntfy aléatoire (il agit comme un mot de passe).
2. `pio run -t upload`. La page est à **http://jardin.local/** (ou à l'adresse IP affichée par
   `pio device monitor` au démarrage).
3. Dans l'appli ntfy du cellulaire, s'abonner au sujet (serveur ntfy.sh).

État, sources et points à définir : voir CLAUDE.md.
