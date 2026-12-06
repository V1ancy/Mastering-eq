import os, sys
from manlib import Manual

m = Manual("Mastering EQ", "0.1.1",
           "EQ de mastering musical à crans, deux canaux, inspiré de l'Elysia museq.",
           "VST3 (Windows, macOS).", accent="#2f5d46", header="#e3ece6")

m.h1("1. À quoi sert Mastering EQ")
m.p("Mastering EQ est un égaliseur pensé pour le mastering et les bus : transparent au neutre, musical quand on l'utilise, "
    "et volontairement simple. Les fréquences et les gains sont crantés, comme sur un EQ hardware : on choisit parmi des "
    "valeurs utiles plutôt que de chercher au dixième de dB, et un réglage se rappelle facilement.")
m.p("Il reprend l'ethos du museq : les bandes en boost sont additionnées en parallèle, comme des passe-bandes actifs. Deux "
    "boosts qui se chevauchent s'additionnent donc en amplitude, ce qui donne des courbes larges et naturelles. Les bandes "
    "en Cut et les filtres passent en série, en miroir exact du boost. Les cloches se resserrent quand le gain monte (Q "
    "proportionnel au gain), comme sur les EQ de mastering analogiques.")
m.note("Warm éteint et tous les réglages au neutre, la sortie est identique au bit près à l'entrée. Les filtres gardent "
       "leur forme jusqu'à la fréquence de Nyquist, sans écrasement dans l'aigu : un shelf peut agir jusqu'à 35 kHz.")

m.install("Mastering EQ")

m.h1("3. L'interface")
m.p("La façade présente <b>deux canaux côte à côte</b>, gauche et droite, ou Mid et Side en mode M/S. Chaque canal a cinq "
    "bandes, du grave à l'aigu : <b>Low</b>, <b>Bottom</b>, <b>Middle</b>, <b>Top</b> et <b>High</b>. En haut de la façade, "
    "trois barres règlent le <b>Tilt</b>, le coupe-bas infrasonique <b>Sub</b> et le coupe-haut ultrasonique <b>Ultra</b>. "
    "La section de sortie réunit Warm, sa calibration, Output, Mix et Gain match ; la barre d'outils, les presets, le "
    "comparateur A/B, Link, M/S, Bypass et Tips.")
m.p("Survolez un réglage pour afficher son aide. Un double-clic sur un potard le ramène à sa valeur de départ.")

m.h1("4. Les bandes")
m.p("Chaque bande a un potard de <b>gain</b>, un sélecteur de <b>fréquence</b> à 11 positions, un bouton <b>Cut</b>, un "
    "bouton propre à la bande (<b>Narrow</b> ou <b>Filter</b>) et un bouton <b>In</b> qui la met en service ou hors "
    "service.")
m.p("Le <b>gain</b> va de 0 à 15 dB sur 23 crans : par pas de 0,5 dB jusqu'à 7 dB, puis de 1 dB. Par défaut, une bande "
    "amplifie. Le bouton <b>Cut</b> la fait atténuer à la place, en miroir exact : le même cran donne la même courbe, "
    "inversée.")
m.table([
    ["Bande", "Type", "Fréquences (11 crans)", "Défaut"],
    ["Low", "Shelf grave, ou coupe-bas résonant (Filter)", "12, 20, 30, 40, 50, 60, 80, 100, 120, 150, 200 Hz", "60 Hz"],
    ["Bottom", "Cloche", "20, 30, 40, 60, 80, 100, 150, 200, 250, 300, 400 Hz", "100 Hz"],
    ["Middle", "Cloche", "150, 200, 300, 400, 500, 700 Hz, 1, 1,5, 2, 2,5, 3,5 kHz", "1 kHz"],
    ["Top", "Cloche", "700 Hz, 1, 1,5, 2, 3, 4, 5, 7, 10, 12, 16 kHz", "5 kHz"],
    ["High", "Shelf aigu, ou coupe-haut résonant (Filter)", "2, 3, 5, 7, 10, 12, 14, 16, 20, 25, 35 kHz", "14 kHz"],
], [20, 48, 80, 22])
m.p("<b>Narrow</b> (Bottom, Middle, Top) resserre la cloche, pour une correction ciblée plutôt qu'une couleur large.")
m.p("<b>Filter</b> (Low et High) transforme le shelf en filtre coupe-bas (Low) ou coupe-haut (High) résonant. Le potard de "
    "gain règle alors la résonance du filtre au lieu d'un gain.")

m.h1("5. Tilt, Sub et Ultra")
m.p("<b>Tilt</b> incline tout le spectre : à droite plus clair, à gauche plus chaud, de −6 à +6 dB par pas de 0,5 dB. "
    "Sa pente est linéaire, sur l'idée du Gyraf G23-S : au lieu de deux shelfs autour d'un pivot, la pente reste presque "
    "constante en dB par octave entre 100 Hz et 8 kHz, et il n'y a pas de pivot à choisir. À +6, la pente vaut environ "
    "1 dB par octave, centrée vers 900 Hz. La courbe revient à plat sous 40 Hz et au-dessus de 16 kHz : le sub et "
    "l'extrême aigu ne sont ni creusés ni gonflés. Le Tilt passe par le moteur, donc Warm s'y applique aussi.")
m.p("<b>Sub</b> est un coupe-bas infrasonique placé en tout début de chaîne : Off, ou de 8 à 30 Hz (point à −3 dB), pente "
    "fixe de 24 dB par octave, sans latence. Il retire l'inaudible qui mange la marge du limiteur. L'option <b>phase "
    "mixte</b> du Sub annule la rotation de phase du coupe-bas au-dessus de 50 Hz : le grave d'une 808 reste calé sur ses "
    "harmoniques. Elle ajoute environ 85 ms de latence, compensée par le DAW.")
m.p("<b>Ultra</b> est un coupe-haut ultrasonique placé en fin d'EQ, avant le Warm : Off, ou de 16 à 30 kHz, 24 dB par "
    "octave. Il garde le contenu inaudible hors de l'étage Warm et du limiteur placé après l'EQ. Les réglages au-delà de "
    "ce que permet la fréquence d'échantillonnage restent inactifs.")

m.h1("6. Warm")
m.p("<b>Warm</b> est un interrupteur qui active un étage de sortie coloré : limitation de slew et harmoniques de type "
    "classe A, suréchantillonné quatre fois. Éteint, le trajet reste parfaitement neutre.")
m.p("La <b>LED de chauffe</b> indique combien l'étage travaille : vert, c'est la zone idéale ; jaune, il travaille ; rouge, "
    "c'est trop. La <b>calibration</b> fixe le niveau numérique qui correspond à 0 dBu analogique : −12, −15, −18 (par "
    "défaut), −21 ou −24 dBFS. Plus la valeur est basse, plus l'étage chauffe à niveau égal ; le volume, lui, ne change "
    "pas. Elle se règle une fois, selon le niveau habituel de vos mixs, et n'est pas modifiée par les presets.")

m.h1("7. Canaux, sortie et comparaison")
m.p("<b>Link</b> (actif par défaut) fait partager les mêmes réglages aux deux canaux. Désactivez-le pour régler gauche et "
    "droite séparément. <b>M/S</b> fait traiter le Mid par le canal gauche et le Side par le canal droit : utile pour "
    "éclaircir le Side sans toucher à la voix, ou resserrer le grave du Side.")
m.p("<b>Output</b> règle le niveau de sortie, de −12 à +12 dB par pas de 0,5 dB. <b>Mix</b> dose le signal égalisé et le "
    "signal d'origine. <b>Gain match</b> compense lentement la différence de niveau, pour comparer à volume égal.")
m.p("<b>Solo</b> fait entendre une seule bande, pour repérer ce qu'elle touche. <b>A et B</b> sont deux mémoires pour "
    "comparer des réglages, et le bouton de copie recopie la mémoire active dans l'autre. <b>Bypass</b> contourne tout le "
    "plugin, y compris la correction Sub mixed phase (le retard reste compensé), avec un fondu court et sans clic. "
    "Passer de L/R à M/S en lecture se fait aussi sous un fondu de 5 ms, sans clic.")
m.p("Les <b>presets</b> sont des points de départ : Neutre, Air de mastering, Bus doux, Voix présente, Grave tenu, "
    "Coupe-bas propre et Creuser la boue. Un preset remet d'abord tout au neutre, sauf Tips, Bypass, la calibration Warm "
    "et l'option de phase mixte du Sub.")

m.h1("8. Valeurs par défaut")
m.table([
    ["Réglage", "Plage", "Défaut"],
    ["Gain (par bande)", "0 à 15 dB, 23 crans", "0 dB"],
    ["Fréquence (par bande)", "11 crans", "Voir chapitre 4"],
    ["Cut, Narrow, Filter", "Off / On", "Off"],
    ["In (par bande)", "Off / On", "On"],
    ["Tilt", "−6 à +6 dB, pas de 0,5 dB", "0 dB"],
    ["Sub", "Off, 8 à 30 Hz", "Off"],
    ["Ultra", "Off, 16 à 30 kHz", "Off"],
    ["Warm", "Off / On", "Off"],
    ["Calibration Warm", "−12 à −24 dBFS pour 0 dBu", "−18 dBFS"],
    ["Link", "Off / On", "On"],
    ["M/S", "Off / On", "Off"],
    ["Output", "−12 à +12 dB", "0 dB"],
    ["Mix", "0 à 100 %", "100 %"],
    ["Gain match", "Off / On", "Off"],
], [55, 75, 40])

m.h1("9. Méthodes de travail")
m.h2("De l'air sur un master")
m.p("High en shelf vers 20 kHz, +1 à +1,5 dB. Gardez un œil sur la LED si Warm est actif. Le preset Air de mastering en "
    "donne un exemple.")
m.h2("Creuser la boue")
m.p("Bottom en Cut et Narrow vers 250 Hz, −1 à −2 dB, éventuellement Middle en Cut vers 400 Hz. Comparez avec A/B et "
    "Gain match.")
m.h2("Nettoyer le bas")
m.p("Sub à 20 ou 25 Hz sur le master. Si le kick ou la 808 perd son impact, essayez l'option de phase mixte.")
m.space(16)
m.sm("Mastering EQ 0.1.1 — Dietcoke audio. Police Inter (SIL Open Font License). Construit avec JUCE.")
m.build(sys.argv[1])
