import os, sys
from manlib import Manual

m = Manual("Mastering EQ", "0.5.0",
           "EQ de mastering musical à crans, deux canaux, inspiré de l'Elysia museq.",
           "VST3 (Windows, macOS).", accent="#2f5d46", header="#e3ece6")
HERE = os.path.dirname(os.path.abspath(__file__))

m.h1("1. À quoi sert Mastering EQ")
m.p("Mastering EQ est un égaliseur pensé pour le mastering et les bus : transparent au neutre, musical quand on l'utilise, "
    "et volontairement simple. Les fréquences et les gains sont crantés, comme sur un EQ hardware : on choisit parmi des "
    "valeurs utiles plutôt que de chercher au dixième de dB, et un réglage se rappelle facilement.")
m.p("Il reprend l'ethos du museq : les bandes en boost sont additionnées en parallèle, comme des passe-bandes actifs. Deux "
    "boosts qui se chevauchent s'additionnent donc en amplitude, ce qui donne des courbes larges et naturelles. Les bandes "
    "en Cut passent en série.")
m.p("En boost, les cloches gardent leur largeur à tous les gains, comme sur le museq : un gros boost reste ouvert et ne traîne "
    "pas derrière la musique. En Cut, elles se resserrent quand le gain monte (Q proportionnel), pour retirer une zone sans "
    "vider ce qui l'entoure.")
m.note("Warm éteint et tous les réglages au neutre, la sortie est identique au bit près à l'entrée. Les courbes suivent "
       "leur modèle analogique à moins de 0,05 dB jusqu'à 20 kHz, même à 44,1 kHz, et un shelf peut agir jusqu'à 35 kHz.")
m.p("Tourner vite un potard, automatiser un réglage ou enclencher Warm, Solo ou Bypass ne produit pas de clic : chaque "
    "changement passe par un fondu très court. Le traitement se fait en 64 bits si le DAW le propose.")

m.install("Mastering EQ")

m.h1("3. L'interface")
m.image(os.path.join(HERE, "facade.jpg"), 1985, 660,
        "La façade, avec Warm et Gain match allumés. Middle est en Cut : son témoin et son repère de gain sont rouges. High est en cloche.")
m.space(6)
m.p("La façade présente <b>deux canaux côte à côte</b>, L et R, ou Mid et Side en mode M/S. Chaque canal a cinq bandes, du "
    "grave à l'aigu : <b>low</b>, <b>bottom</b>, <b>middle</b>, <b>top</b> et <b>high</b>. En haut, trois barres règlent le "
    "coupe-bas <b>sub</b>, le <b>tilt</b> et le coupe-haut <b>ultra</b>. Au centre se trouvent la sortie, M/S, Link, Gain "
    "match et Warm. La rangée du haut réunit la comparaison A/B, les presets, l'aide et le Bypass.")
m.table([
    ["Sur la façade", "Fonction"],
    ["Bouton à gauche du nom", "In : met la bande en service (allumé) ou hors service"],
    ["Casque", "Solo : écoute seule la zone de la bande"],
    ["Pente ou cloche (low et high)", "Forme de la bande : shelf ou cloche ; le dessin montre la forme en cours"],
    ["Pic (bottom, middle, top)", "Narrow : cloche plus serrée"],
    ["Signe moins", "Cut : la bande atténue au lieu d'amplifier"],
    ["φ, à droite de sub", "Phase mixte du coupe-bas sub"],
    ["Maillon", "Link : les deux canaux partagent leurs réglages"],
    ["|=|", "Gain match ; allumé, il affiche la correction appliquée"],
    ["a, b, a → b", "Deux mémoires de réglages, et la copie de l'une vers l'autre"],
], [55, 115])
m.p("Survolez un réglage pour afficher son aide en haut de la façade ; le bouton <b>tips</b> la masque. Un double-clic sur un "
    "potard le ramène à sa valeur de départ.")

m.h1("4. Les bandes")
m.p("Chaque bande a un potard de <b>gain</b>, un sélecteur de <b>fréquence</b> à 11 positions, un bouton <b>Cut</b>, un "
    "bouton propre à la bande (<b>Narrow</b>, ou <b>shelf / cloche</b>) et un bouton <b>In</b> qui la met en service ou hors "
    "service.")
m.p("Le <b>gain</b> va de 0 à 15 dB sur 23 crans : par pas de 0,5 dB jusqu'à 7 dB, puis de 1 dB. Par défaut, une bande "
    "amplifie. Le bouton <b>Cut</b> la fait atténuer à la place, du même nombre de dB. Sur les shelves, c'est la courbe "
    "inverse exacte ; sur les cloches, le Cut est plus serré que le boost.")
m.table([
    ["Bande", "Type", "Fréquences (11 crans)", "Défaut"],
    ["Low", "Shelf grave ou cloche", "12, 20, 30, 40, 50, 60, 80, 100, 120, 150, 200 Hz", "60 Hz"],
    ["Bottom", "Cloche", "20, 30, 40, 60, 80, 100, 150, 200, 250, 300, 400 Hz", "100 Hz"],
    ["Middle", "Cloche", "150, 200, 300, 400, 500, 700 Hz, 1, 1,5, 2, 2,5, 3,5 kHz", "1 kHz"],
    ["Top", "Cloche", "700 Hz, 1, 1,5, 2, 3, 4, 5, 7, 10, 12, 16 kHz", "5 kHz"],
    ["High", "Shelf aigu ou cloche", "2, 3, 5, 7, 10, 12, 14, 16, 20, 25, 35 kHz", "14 kHz"],
], [20, 48, 80, 22])
m.p("<b>Narrow</b> (Bottom, Middle, Top) resserre la cloche, pour une correction ciblée plutôt qu'une couleur large. Il est volontairement plus "
    "serré que celui du museq : environ 0,6 octave en boost, jusqu'à 0,4 en Cut.")
m.p("<b>Shelf ou cloche</b> (Low et High) : en shelf, la bande monte ou baisse tout ce qui est sous sa fréquence (Low) ou au-dessus "
    "(High). En cloche, elle agit autour de sa fréquence, avec la même largeur que les autres cloches larges, et le son revient à "
    "son niveau d'origine de chaque côté. Pour couper les extrêmes, utilisez Sub et Ultra. Un projet d'avant la 0.5 qui utilisait "
    "l'ancien mode Filter s'ouvre avec cette bande éteinte ; Sub ou Ultra prend le relais si la même fréquence y existe.")

m.h1("5. Tilt, Sub et Ultra")
m.p("<b>Tilt</b> incline tout le spectre : à droite plus clair, à gauche plus chaud, de −6 à +6 dB par pas de 0,5 dB. "
    "Sa pente est linéaire, sur l'idée du Gyraf G23-S : au lieu de deux shelfs autour d'un pivot, la pente reste presque "
    "constante en dB par octave entre 100 Hz et 8 kHz, et il n'y a pas de pivot à choisir. À +6, la pente vaut environ "
    "1 dB par octave, centrée vers 900 Hz. La courbe revient à plat sous 40 Hz et au-dessus de 16 kHz : le sub et "
    "l'extrême aigu ne sont ni creusés ni gonflés. Le Tilt passe par le moteur, donc Warm s'y applique aussi.")
m.p("<b>Sub</b> est un coupe-bas infrasonique placé en tout début de chaîne : Off, ou de 8 à 30 Hz (point à −3 dB), pente "
    "fixe de 24 dB par octave. Il retire l'inaudible qui mange la marge du limiteur. Le bouton <b>φ</b> "
    "active la phase mixte : elle annule la rotation de phase du coupe-bas au-dessus de 50 Hz environ, donc le grave d'une 808 "
    "reste calé sur ses harmoniques. En dessous, le filtre garde sa phase naturelle, pour ne pas créer de pré-écho avant le "
    "kick. Cette option ajoute environ 85 ms de latence, compensée par le DAW.")
m.p("<b>Ultra</b> est un coupe-haut ultrasonique placé en fin d'EQ, avant le Warm. La barre part de la droite : off, puis de 30 à 16 kHz en allant vers la gauche, 24 dB par "
    "octave. Il garde le contenu inaudible hors de l'étage Warm et du limiteur placé après l'EQ. Les réglages au-delà de "
    "ce que permet la fréquence d'échantillonnage restent inactifs.")

m.h1("6. Warm")
m.p("<b>Warm</b> donne à l'EQ le caractère d'un appareil analogique. Éteint, le trajet reste parfaitement neutre. Allumé, il "
    "réunit deux inspirations : la <b>couleur</b> du Manley Massive Passive et l'<b>aigu arrondi</b> du mode Warm de l'Elysia "
    "museq. Le réglage a été comparé à des enregistrements des deux machines.")
m.p("La <b>couleur</b> vient d'un étage façon transformateur et lampe, avec une dominante d'harmonique 3 et un peu "
    "d'harmonique 2 ; elle reste présente dans les passages calmes. S'y ajoute une saturation d'inductance, seulement sur ce "
    "que Low et Bottom amplifient : un petit boost reste propre, un gros boost prend un peu de poids. L'<b>arrondi</b> vient "
    "d'une limitation de slew : plus l'aigu est fort, plus il est adouci.")
m.p("Avec Warm, les shelves gagnent une légère bosse près du coude. Middle, Top et High ont aussi d'infimes écarts entre "
    "gauche et droite, comme sur une vraie machine. Ces écarts sont fixes : deux exports donnent le même résultat. Low et "
    "Bottom restent identiques des deux côtés, pour garder le grave au centre.")
m.h2("La calibration (cal)")
m.p("Le menu <b>cal</b>, sous le bouton, dose le mélange. Il fixe le niveau numérique qui vaut 0 dBu analogique.")
m.table([
    ["cal", "Couleur", "Aigu"],
    ["−12 dBFS", "Très légère : presque transparent", "Intact"],
    ["−15 dBFS", "Légère", "Intact"],
    ["−18 dBFS (défaut)", "Pleine, façon Massive Passive", "Intact"],
    ["−21 dBFS", "Deux tiers", "Début d'arrondi : environ −0,3 dB à 10 kHz"],
    ["−24 dBFS", "Un tiers", "Arrondi du museq : environ −0,9 dB à 10 kHz, davantage sur les passages forts"],
], [36, 62, 72])
m.p("À −21 et −24, le son est un peu plus sombre : activez Gain match pour comparer à volume égal. La calibration n'est pas "
    "modifiée par les presets.")
m.p("La <b>barre de chauffe</b> montre combien l'étage travaille. Pleine, elle indique le haut de la zone idéale ; rouge, "
    "c'est trop.")
m.note("L'EQ a une latence fixe de 76 échantillons, soit 1,7 ms à 44,1 kHz, que Warm soit allumé ou non. Le DAW la compense, "
       "et allumer Warm ne décale jamais le son. L'aigu garde aussi son calage dans le temps.")

m.h1("7. Canaux, sortie et comparaison")
m.p("<b>Link</b> (actif par défaut) fait partager les mêmes réglages aux deux canaux. Désactivez-le pour régler gauche et "
    "droite séparément. <b>M/S</b> fait traiter le Mid par le canal gauche et le Side par le canal droit : utile pour "
    "éclaircir le Side sans toucher à la voix, ou resserrer le grave du Side.")
m.p("<b>Output</b> règle le niveau de sortie, de −12 à +12 dB par pas de 0,5 dB. <b>Gain match</b> compare la sonie avant et "
    "après l'EQ, avec la même pondération que les LUFS, et compense la différence en douceur. Un boost de grave ou d'air se juge "
    "donc à volume égal. Après un changement, laissez-lui quelques secondes pour se stabiliser.")
m.p("<b>Solo</b> fait entendre une seule bande, pour repérer ce qu'elle touche. Si les canaux sont "
    "déliés, chacun s'écoute à sa propre fréquence. <b>A et B</b> sont deux mémoires pour "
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
    ["Cut, Narrow, Cloche, Warm, M/S, Gain match, φ", "Off / On", "Off"],
    ["In (par bande)", "Off / On", "On"],
    ["Tilt", "−6 à +6 dB, pas de 0,5 dB", "0 dB"],
    ["Sub", "Off, 8 à 30 Hz", "Off"],
    ["Ultra", "Off, 16 à 30 kHz", "Off"],
    ["Calibration Warm", "−12 à −24 dBFS pour 0 dBu", "−18 dBFS"],
    ["Link", "Off / On", "On"],
    ["Output", "−12 à +12 dB", "0 dB"],
], [55, 75, 40])

m.h1("9. Méthodes de travail")
m.h2("De l'air sur un master")
m.p("High en shelf vers 20 kHz, +1 à +1,5 dB. Gardez un œil sur la barre de chauffe si Warm est actif. Le preset Air de mastering en "
    "donne un exemple.")
m.h2("Creuser la boue")
m.p("Bottom en Cut et Narrow vers 250 Hz, −1 à −2 dB, éventuellement Middle en Cut vers 400 Hz. Comparez avec A/B et "
    "Gain match.")
m.h2("Nettoyer le bas")
m.p("Sub à 20 ou 25 Hz sur le master. Si le kick ou la 808 perd son impact, essayez l'option de phase mixte.")
m.h2("Choisir la couleur du Warm")
m.p("Allumez Gain match, puis écoutez le même passage fort à −18 et à −24. Restez à −18 si le morceau demande de la matière "
    "sans perdre d'air ; allez vers −24 si les cymbales ou les voix sont dures. −21 est un bon compromis.")
m.h2("Garder une 808 nette")
m.p("Avec Warm, préférez un petit boost sur Low ou Bottom : l'inductance colore surtout les gros. Pour encore plus de netteté, "
    "passez cal à −12 ou −15.")
m.space(4)
m.sm("Mastering EQ 0.5.0 — Dietcoke audio. Police Outfit (SIL Open Font License). Construit avec JUCE. Elysia, museq, Manley "
     "et Massive Passive sont des marques de leurs propriétaires, sans affiliation.")
m.build(sys.argv[1])
