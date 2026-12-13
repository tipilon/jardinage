// Page web servie par l'ESP32 : humidité actuelle (%), courbe des 7 derniers jours avec le seuil,
// courbe d'une journée choisie, tableau par jour, réglages (seuil « trop sec », fréquence des rappels).
// Lit /reglages (JSON) et les fichiers du journal (/journal/AAAA-MM.bin, enregistrements de 6 octets) ;
// calcule tout dans le navigateur ; les heures s'affichent à l'heure locale du téléphone.
#pragma once

const char PAGE[] = R"rawliteral(<!DOCTYPE html>
<html lang="fr-CA">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Humidité du sol</title>
<style>
:root {
  color-scheme: light;
  --page: #f9f9f9; --surface: #ffffff; --encre: #191919; --encre-2: #666666;
  --grille: #e7e7e7; --axe: #c2c2c2; --bord: rgba(11,11,11,0.10); --serie: #257de0;
  --alerte: #f18a59;
}
@media (prefers-color-scheme: dark) {
  :root {
    color-scheme: dark;
    --page: #0b0b0b; --surface: #191919; --encre: #efefef; --encre-2: #9c9c9c;
    --grille: #303030; --axe: #474747; --bord: rgba(255,255,255,0.10); --serie: #338ced;
  }
}
body { margin: 0; background: var(--page); color: var(--encre);
       font: 16px system-ui, -apple-system, "Segoe UI", sans-serif; }
main { max-width: 640px; margin: 0 auto; padding: 16px; }
.carte { background: var(--surface); border: 1px solid var(--bord); border-radius: 12px;
         padding: 16px; margin-bottom: 16px; }
h1, h2 { font-size: 16px; font-weight: 600; margin: 0 0 8px; }
.heros { font-size: 64px; font-weight: 600; line-height: 1.1; }
.etat { display: flex; align-items: center; gap: 6px; margin: 4px 0 0; font-weight: 600; }
.etat[hidden] { display: none; }  /* sinon display: flex l'emporte sur l'attribut hidden */
.second { color: var(--encre-2); font-size: 14px; margin: 4px 0 0; }
.graphique { position: relative; }
.courbe { display: block; width: 100%; height: 220px; touch-action: pan-y; }
svg text { fill: var(--encre-2); font-size: 11px; font-variant-numeric: tabular-nums; }
.bulle { position: absolute; pointer-events: none; display: none; background: var(--surface);
         border: 1px solid var(--bord); border-radius: 8px; padding: 6px 8px; font-size: 13px;
         box-shadow: 0 2px 8px rgba(0,0,0,0.15); white-space: nowrap; }
.bulle strong { display: block; font-size: 15px; }
.bulle span { color: var(--encre-2); }
summary { cursor: pointer; font-weight: 600; }
table { border-collapse: collapse; width: 100%; margin-top: 8px; font-size: 14px; }
th, td { text-align: right; padding: 4px 8px; border-bottom: 1px solid var(--grille);
         font-variant-numeric: tabular-nums; }
th:first-child, td:first-child { text-align: left; }
th { color: var(--encre-2); font-weight: 400; }
label { display: block; margin-top: 12px; font-size: 14px; }
input { display: block; margin-top: 4px; width: 6em; font: inherit; padding: 6px 8px;
        border: 1px solid var(--axe); border-radius: 6px; background: var(--surface); color: var(--encre); }
#date { width: auto; margin: 0; }
button { margin-top: 12px; font: inherit; font-weight: 600; padding: 8px 16px; border: 0;
         border-radius: 6px; background: var(--serie); color: #ffffff; cursor: pointer; }
</style>
</head>
<body>
<main>
  <div class="carte">
    <h1>Humidité du sol</h1>
    <div class="heros" id="pct">--</div>
    <p class="etat" id="etat" hidden>
      <svg width="16" height="16" viewBox="0 0 16 16" aria-hidden="true">
        <path d="M8 1 15 14H1Z" fill="var(--alerte)"/><path d="M8 6v4M8 11.5v1" stroke="#0b0b0b" stroke-width="1.6"/>
      </svg>
      Trop sec : il faut arroser
    </p>
    <p class="second" id="quand">Chargement…</p>
  </div>
  <div class="carte">
    <h2>7 derniers jours</h2>
    <div class="graphique">
      <svg id="g" class="courbe" role="img" aria-label="Humidité du sol, 7 derniers jours"></svg>
      <div class="bulle" id="bulle"><strong></strong><span></span></div>
    </div>
  </div>
  <div class="carte">
    <h2>Une journée</h2>
    <input type="date" id="date" aria-label="Journée à afficher">
    <p class="second" id="jourInfo"></p>
    <div class="graphique">
      <svg id="g2" class="courbe" role="img" aria-label="Humidité du sol, journée choisie"></svg>
      <div class="bulle" id="bulle2"><strong></strong><span></span></div>
    </div>
  </div>
  <div class="carte">
    <details>
      <summary>Tableau par jour</summary>
      <table>
        <thead><tr><th>Jour</th><th>Min.</th><th>Max.</th><th>Dernière</th></tr></thead>
        <tbody id="tableau"></tbody>
      </table>
    </details>
  </div>
  <div class="carte">
    <details>
      <summary>Réglages</summary>
      <form id="form">
        <label>Seuil « trop sec » (%)
          <input type="number" name="seuil" min="1" max="99" required></label>
        <label>Rappel tant que le sol reste sec : toutes les … heures (0 = aucun rappel)
          <input type="number" name="rappel_h" min="0" max="168" required></label>
        <button>Enregistrer</button>
        <p class="second" id="msg"></p>
      </form>
    </details>
  </div>
  <p class="second">0 % = capteur dans l'air, 100 % = capteur dans l'eau (étalonnage provisoire).</p>
</main>
<script>
const TROU_S = 15 * 60;  // écart plus grand entre deux mesures : courbe interrompue
const NS = "http://www.w3.org/2000/svg";
const form = document.getElementById("form");
const champDate = document.getElementById("date");
let reglages = null, points = [], debut = 0, fin = 0;      // 7 derniers jours
let jourPts = [], jourDebut = 0, jourFin = 0;               // journée choisie
const mois = new Map();                                     // fichiers déjà lus pendant la visite

const pct = mv => Math.max(0, Math.min(100,
  Math.round((reglages.air_mv - mv) / (reglages.air_mv - reglages.eau_mv) * 100)));
const txtPct = p => p + " %";
const jour = t => new Date(t * 1000).toLocaleDateString("fr-CA", { weekday: "short", day: "numeric" });
const heure = t => new Date(t * 1000).toLocaleTimeString("fr-CA", { hour: "2-digit", minute: "2-digit" });
const moisUTC = t => new Date(t * 1000).toISOString().slice(0, 7);
const isoLocal = d => d.getFullYear() + "-" + String(d.getMonth() + 1).padStart(2, "0") + "-" +
                      String(d.getDate()).padStart(2, "0");

async function lireMois(nom) {
  const r = await fetch("/journal/" + nom + ".bin", { cache: "no-store" });
  if (!r.ok) return [];
  const v = new DataView(await r.arrayBuffer());
  const pts = [];
  for (let i = 0; i + 6 <= v.byteLength; i += 6) {
    pts.push({ t: v.getUint32(i, true), p: pct(v.getUint16(i + 4, true)) });
  }
  return pts;
}

// Mesures de a (inclus) à b (exclu) ; une période d'au plus un mois touche deux fichiers au plus.
async function lirePeriode(a, b) {
  let pts = [];
  for (const nom of new Set([moisUTC(a), moisUTC(b)])) {
    if (!mois.has(nom)) mois.set(nom, lireMois(nom));
    pts = pts.concat(await mois.get(nom));
  }
  return pts.filter(m => m.t >= a && m.t < b);
}

async function charger() {
  reglages = await (await fetch("/reglages", { cache: "no-store" })).json();
  form.seuil.value = reglages.seuil;
  form.rappel_h.value = reglages.rappel_h;
  fin = Date.now() / 1000;
  debut = fin - 7 * 86400;
  points = await lirePeriode(debut, fin);
  afficherHeros();
  remplirTableau();
  const auj = new Date();
  champDate.max = isoLocal(auj);
  champDate.min = isoLocal(new Date(auj.getFullYear() - 1, auj.getMonth(), 1));  // journal : un an
  champDate.value = champDate.max;
  await chargerJour();
  dessiner("g", "bulle", points, debut, fin, reperesJours);
}

async function chargerJour() {
  const [an, mo, jr] = champDate.value.split("-").map(Number);
  if (!an) return;  // champ vidé
  jourDebut = new Date(an, mo - 1, jr) / 1000;      // minuit local
  jourFin = new Date(an, mo - 1, jr + 1) / 1000;    // minuit suivant (23 ou 25 h aux changements d'heure)
  jourPts = await lirePeriode(jourDebut, jourFin);
  const ps = jourPts.map(m => m.p);
  document.getElementById("jourInfo").textContent = ps.length
    ? "Min. " + txtPct(Math.min(...ps)) + " · max. " + txtPct(Math.max(...ps))
    : "Aucune mesure ce jour-là.";
  dessiner("g2", "bulle2", jourPts, jourDebut, jourFin, reperesHeures);
}

function toutDessiner() {
  dessiner("g", "bulle", points, debut, fin, reperesJours);
  dessiner("g2", "bulle2", jourPts, jourDebut, jourFin, reperesHeures);
}

// Repères sous les graphiques. 7 jours : un par minuit ; sur un écran étroit, le jour de la semaine seulement.
function reperesJours(a, b, W) {
  const format = W / 7 >= 60 ? { weekday: "short", day: "numeric" } : { weekday: "short" };
  const r = [], d = new Date(a * 1000);
  for (d.setHours(24, 0, 0, 0); d / 1000 < b; d.setDate(d.getDate() + 1)) {
    r.push({ t: d / 1000, txt: d.toLocaleDateString("fr-CA", format) });
  }
  return r;
}

// Une journée : toutes les 3 h, ou 6 h sur un écran étroit.
function reperesHeures(a, b, W) {
  const r = [];
  for (let h = 0; h < 24; h += W >= 400 ? 3 : 6) {
    const d = new Date(a * 1000);
    d.setHours(h, 0, 0, 0);
    r.push({ t: d / 1000, txt: h + " h" });
  }
  return r;
}

function afficherHeros() {
  const d = points[points.length - 1];
  document.getElementById("pct").textContent = d ? txtPct(d.p) : "--";
  document.getElementById("etat").hidden = !(d && d.p < reglages.seuil);
  document.getElementById("quand").textContent = d
    ? "Dernière mesure : " + jour(d.t) + ", " + heure(d.t)
    : "Aucune mesure dans les 7 derniers jours.";
}

function el(nom, attrs, parent) {
  const e = document.createElementNS(NS, nom);
  for (const k in attrs) e.setAttribute(k, attrs[k]);
  parent.appendChild(e);
  return e;
}

// Dessine une courbe de debut à fin (s) ; reperes(debut, fin, W) donne les repères de l'axe du temps.
function dessiner(idSvg, idBulle, points, debut, fin, reperes) {
  const svg = document.getElementById(idSvg);
  svg.replaceChildren();
  const L = 40, R = 8, T = 8, B = 24;
  const taille = svg.getBoundingClientRect();
  const W = taille.width - L - R, H = taille.height - T - B;
  const x = t => L + (t - debut) / (fin - debut) * W;
  const y = p => T + (100 - p) / 100 * H;

  for (const p of [0, 25, 50, 75, 100]) {
    el("line", { x1: L, x2: L + W, y1: y(p), y2: y(p), stroke: p ? "var(--grille)" : "var(--axe)" }, svg);
    el("text", { x: L - 6, y: y(p) + 4, "text-anchor": "end" }, svg).textContent = txtPct(p);
  }
  for (const r of reperes(debut, fin, W)) {
    el("line", { x1: x(r.t), x2: x(r.t), y1: T + H, y2: T + H + 4, stroke: "var(--axe)" }, svg);
    const txt = el("text", { x: x(r.t) + 4, y: T + H + 16 }, svg);
    txt.textContent = r.txt;
    if (x(r.t) + 4 + txt.getComputedTextLength() > L + W + R) txt.remove();  // dépasserait à droite
  }

  // Seuil « trop sec ».
  el("line", { x1: L, x2: L + W, y1: y(reglages.seuil), y2: y(reglages.seuil),
               stroke: "var(--alerte)", "stroke-width": 1.5 }, svg);
  el("text", { x: L + 4, y: y(reglages.seuil) - 4 }, svg).textContent = "seuil " + txtPct(reglages.seuil);

  // Courbe, interrompue aux trous (coupure de courant ou de Wi-Fi).
  let d = "";
  points.forEach((m, i) => {
    const neuf = i === 0 || m.t - points[i - 1].t > TROU_S;
    d += (neuf ? "M" : "L") + x(m.t).toFixed(1) + " " + y(m.p).toFixed(1) + " ";
    const seul = neuf && (i === points.length - 1 || points[i + 1].t - m.t > TROU_S);
    if (seul) d += "l0.01 0 ";  // point isolé : visible grâce au bout arrondi
  });
  el("path", { d, fill: "none", stroke: "var(--serie)", "stroke-width": 2,
               "stroke-linejoin": "round", "stroke-linecap": "round" }, svg);

  const der = points[points.length - 1];
  if (der) el("circle", { cx: x(der.t), cy: y(der.p), r: 4, fill: "var(--serie)",
                          stroke: "var(--surface)", "stroke-width": 2 }, svg);

  // Survol : la ligne verticale se place sur la mesure la plus proche.
  const croix = el("line", { y1: T, y2: T + H, stroke: "var(--axe)", visibility: "hidden" }, svg);
  const point = el("circle", { r: 4, fill: "var(--serie)", stroke: "var(--surface)",
                               "stroke-width": 2, visibility: "hidden" }, svg);
  const bulle = document.getElementById(idBulle);
  svg.onpointermove = ev => {
    if (!points.length) return;
    const r = svg.getBoundingClientRect();
    const t = debut + (ev.clientX - r.left - L) / W * (fin - debut);
    let m = points[0];
    for (const q of points) if (Math.abs(q.t - t) < Math.abs(m.t - t)) m = q;
    croix.setAttribute("x1", x(m.t)); croix.setAttribute("x2", x(m.t));
    point.setAttribute("cx", x(m.t)); point.setAttribute("cy", y(m.p));
    croix.setAttribute("visibility", "visible"); point.setAttribute("visibility", "visible");
    bulle.querySelector("strong").textContent = txtPct(m.p);
    bulle.querySelector("span").textContent = jour(m.t) + ", " + heure(m.t);
    bulle.style.display = "block";
    const bx = Math.min(Math.max(x(m.t) - bulle.offsetWidth / 2, 0), r.width - bulle.offsetWidth);
    bulle.style.left = bx + "px";
    bulle.style.top = Math.max(y(m.p) - bulle.offsetHeight - 12, 0) + "px";
  };
  svg.onpointerleave = () => {
    croix.setAttribute("visibility", "hidden"); point.setAttribute("visibility", "hidden");
    bulle.style.display = "none";
  };
}

function remplirTableau() {
  const jours = new Map();
  for (const m of points) {
    const cle = new Date(m.t * 1000).toDateString();
    const j = jours.get(cle) || { t: m.t, min: 100, max: 0 };
    j.min = Math.min(j.min, m.p); j.max = Math.max(j.max, m.p); j.der = m.p;
    jours.set(cle, j);
  }
  const corps = document.getElementById("tableau");
  corps.replaceChildren();
  for (const j of [...jours.values()].reverse()) {
    const tr = corps.insertRow();
    for (const v of [jour(j.t), txtPct(j.min), txtPct(j.max), txtPct(j.der)]) tr.insertCell().textContent = v;
  }
}

form.onsubmit = async ev => {
  ev.preventDefault();
  const msg = document.getElementById("msg");
  const r = await fetch("/reglages", { method: "POST", body: new URLSearchParams(new FormData(form)) });
  if (r.ok) {
    reglages = await r.json();
    msg.textContent = "Enregistré.";
    afficherHeros();
    toutDessiner();
  } else {
    msg.textContent = "Erreur : " + await r.text();
  }
};

champDate.onchange = chargerJour;
window.onresize = toutDessiner;
charger();
</script>
</body>
</html>
)rawliteral";
