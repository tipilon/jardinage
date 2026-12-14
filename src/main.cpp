// Une mesure aux 5 min, journal en flash (LittleFS), heure prise sur Internet (NTP),
// page web (include/page.h) qui lit le journal par /journal/AAAA-MM.bin,
// avis « sol trop sec » sur le cellulaire par ntfy.sh (même méthode que moulé).
// Capteur d'humidité capacitif v2.0 (HW-390) sur GPIO34 (ADC1 : lisible quand le Wi-Fi marche).
// Journal : un fichier par mois (UTC), /AAAA-MM.bin, fait d'enregistrements de 6 octets :
// heure UTC en secondes (uint32) puis tension du capteur en mV (uint16), petit-boutiste.
// On garde le mois courant et les 12 précédents.
#include <Arduino.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include <vector>
#include "page.h"
#include "secrets.h"

const char *NOM_RESEAU = "jardin";      // page : http://jardin.local/ (mDNS)
const uint8_t PIN_HUMIDITE = 34;
const uint8_t PIN_DEL = 2;               // DEL : clignote sans Wi-Fi, allumée quand le Wi-Fi est relié
const int NB_LECTURES = 16;              // moyenne pour lisser la mesure
const uint32_t PERIODE_S = 5 * 60;       // une mesure aux 5 min
const time_t HEURE_VALIDE = 1700000000;  // avant : horloge pas encore réglée par NTP
const uint16_t AIR_MV = 2908;            // 0 % : capteur dans l'air (étalonnage provisoire)
const uint16_t EAU_MV = 1283;            // 100 % : capteur dans l'eau (étalonnage provisoire)
const int HYSTERESE = 5;                 // « de nouveau humide » à seuil + 5 points : évite le va-et-vient

uint32_t dernierCreneau = 0;
WebServer serveur(80);
Preferences prefs;

// Réglages modifiables sur la page, gardés en flash (NVS).
uint8_t seuil;     // % sous lequel le sol est trop sec
uint16_t rappelH;  // heures entre deux rappels tant que c'est sec ; 0 = aucun rappel

bool sec = false;       // un avis « trop sec » a été envoyé et le sol n'est pas redevenu humide
time_t dernierAvis = 0;

uint16_t lireHumiditeMv() {
  uint32_t somme = 0;
  for (int i = 0; i < NB_LECTURES; i++) {
    somme += analogReadMilliVolts(PIN_HUMIDITE);
  }
  return somme / NB_LECTURES;
}

int enPct(uint16_t mv) {
  return constrain(lround((AIR_MV - mv) * 100.0 / (AIR_MV - EAU_MV)), 0, 100);
}

void listerJournal() {
  File dossier = LittleFS.open("/");
  for (File f = dossier.openNextFile(); f; f = dossier.openNextFile()) {
    Serial.printf("journal : %s, %u mesures\n", f.name(), f.size() / 6);
  }
}

// Efface les mois de plus d'un an. Les noms AAAA-MM.bin se trient dans l'ordre des dates.
void effacerVieuxFichiers(const tm &t) {
  char limite[16];
  snprintf(limite, sizeof limite, "%04d-%02d.bin", t.tm_year + 1900 - 1, t.tm_mon + 1);
  std::vector<String> aEffacer;
  File dossier = LittleFS.open("/");
  for (File f = dossier.openNextFile(); f; f = dossier.openNextFile()) {
    if (strcmp(f.name(), limite) < 0) aEffacer.push_back(f.name());
  }
  dossier.close();
  for (const String &nom : aEffacer) {
    LittleFS.remove("/" + nom);
    Serial.printf("efface (plus d'un an) : %s\n", nom.c_str());
  }
}

void enregistrer(time_t maintenant, uint16_t mv) {
  tm t;
  gmtime_r(&maintenant, &t);
  char nom[16];
  snprintf(nom, sizeof nom, "/%04d-%02d.bin", t.tm_year + 1900, t.tm_mon + 1);
  if (!LittleFS.exists(nom)) effacerVieuxFichiers(t);  // nouveau mois

  File f = LittleFS.open(nom, FILE_APPEND);
  if (!f) {
    Serial.printf("ERREUR : impossible d'ouvrir %s\n", nom);
    return;
  }
  uint32_t s = maintenant;
  f.write((const uint8_t *)&s, 4);
  f.write((const uint8_t *)&mv, 2);
  f.close();
  Serial.printf("%04d-%02d-%02d %02d:%02d UTC  %u mV  %d %%  -> %s\n", t.tm_year + 1900,
                t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, mv, enPct(mv), nom);
}

// Envoie un avis à ntfy.sh/<NTFY_TOPIC>. Titre sans accents : ntfy accepte l'UTF-8 dans les
// en-têtes, « but not every library […] does » (docs.ntfy.sh/publish) ; le message, lui, est en UTF-8.
bool avertir(const char *titre, const char *priorite, const char *tags, const String &message) {
  WiFiClientSecure client;
  client.setInsecure();  // comme moulé : pas de vérification du certificat
  HTTPClient http;
  if (!http.begin(client, String("https://ntfy.sh/") + NTFY_TOPIC)) return false;
  http.addHeader("Content-Type", "text/plain; charset=utf-8");
  http.addHeader("Title", titre);
  http.addHeader("Priority", priorite);
  http.addHeader("Tags", tags);
  int code = http.POST(message);
  http.end();
  Serial.printf("ntfy : %s -> HTTP %d\n", titre, code);
  return code == 200;
}

// L'état ne change que si l'avis est parti : sinon, nouvel essai à la mesure suivante.
void verifierSecheresse(time_t maintenant, int pct) {
  String detail = "Humidité du sol : " + String(pct) + " % (seuil " + String(seuil) + " %).";
  if (!sec && pct < seuil) {
    if (avertir("Jardin : sol trop sec", "high", "warning,seedling", detail + " Il faut arroser.")) {
      sec = true;
      dernierAvis = maintenant;
    }
  } else if (sec && pct >= seuil + HYSTERESE) {
    if (avertir("Jardin : sol de nouveau humide", "default", "droplet", detail)) sec = false;
  } else if (sec && rappelH > 0 && maintenant - dernierAvis >= rappelH * 3600L) {
    if (avertir("Jardin : rappel, sol trop sec", "high", "warning,seedling", detail + " Il faut arroser.")) {
      dernierAvis = maintenant;
    }
  }
}

void envoyerReglages() {
  char json[96];
  snprintf(json, sizeof json, "{\"seuil\":%u,\"rappel_h\":%u,\"air_mv\":%u,\"eau_mv\":%u}", seuil,
           rappelH, AIR_MV, EAU_MV);
  serveur.send(200, "application/json", json);
}

void enregistrerReglages() {
  long s = serveur.arg("seuil").toInt(), r = serveur.arg("rappel_h").toInt();
  if (!serveur.hasArg("seuil") || !serveur.hasArg("rappel_h") || s < 1 || s > 99 || r < 0 || r > 168) {
    serveur.send(400, "text/plain; charset=utf-8", "seuil : 1 à 99 % ; rappel : 0 à 168 h");
    return;
  }
  seuil = s;
  rappelH = r;
  prefs.putUChar("seuil", seuil);
  prefs.putUShort("rappel_h", rappelH);
  Serial.printf("reglages : seuil %u %%, rappel %u h\n", seuil, rappelH);
  envoyerReglages();
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_DEL, OUTPUT);
  if (!LittleFS.begin(true)) {  // true : formate la partition si elle est vide ou illisible
    Serial.println("ERREUR : LittleFS");
  }
  listerJournal();
  prefs.begin("jardin");
  seuil = prefs.getUChar("seuil", 30);         // valeur de départ provisoire
  rappelH = prefs.getUShort("rappel_h", 24);
  Serial.printf("reglages : seuil %u %%, rappel %u h\n", seuil, rappelH);
  Serial.printf("Wi-Fi : connexion a %s...\n", WIFI_SSID);
  WiFi.setHostname(NOM_RESEAU);          // avant WiFi.begin() : le nom est appliqué au démarrage du Wi-Fi
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);  // se reconnecte seul ensuite

  serveur.on("/", [] { serveur.send_P(200, "text/html; charset=utf-8", PAGE); });
  serveur.on("/reglages", HTTP_GET, envoyerReglages);
  serveur.on("/reglages", HTTP_POST, enregistrerReglages);
  serveur.serveStatic("/journal/", LittleFS, "/", "no-store");  // fichiers du journal, bruts
}

void loop() {
  serveur.handleClient();  // attend 1 ms quand il n'y a pas de client
  digitalWrite(PIN_DEL, WiFi.status() == WL_CONNECTED || millis() / 500 % 2);  // sinon 0,5 s allumée, 0,5 s éteinte

  static bool reseauDemarre = false;
  if (!reseauDemarre && WiFi.status() == WL_CONNECTED) {
    Serial.printf("Wi-Fi connecte, page : http://%s.local/ ou http://%s/\n", NOM_RESEAU,
                  WiFi.localIP().toString().c_str());
    configTime(0, 0, "pool.ntp.org");  // UTC ; l'heure locale est affichée par le navigateur
    serveur.begin();
    if (MDNS.begin(NOM_RESEAU)) MDNS.addService("http", "tcp", 80);  // annonce le nom sur le réseau local
    reseauDemarre = true;
  }

  time_t maintenant = time(nullptr);
  if (maintenant < HEURE_VALIDE) return;  // pas encore d'heure : rien à enregistrer

  uint32_t creneau = maintenant / PERIODE_S;  // créneaux alignés sur :00, :05, :10...
  if (creneau != dernierCreneau) {
    dernierCreneau = creneau;
    uint16_t mv = lireHumiditeMv();
    enregistrer(maintenant, mv);
    verifierSecheresse(maintenant, enPct(mv));
  }
}
