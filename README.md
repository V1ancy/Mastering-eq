# Mastering EQ

EQ musical à crans, deux canaux (L/R ou M/S), inspiré des EQ de mastering hardware.
Cinq bandes par canal : Low (shelf ou coupe-bas résonant via Filter), Bottom, Middle, Top (cloches à largeur fixe en boost comme
sur le museq, à Q proportionnel au gain en Cut ; bouton Narrow), High (shelf ou coupe-haut résonant via Filter). Gain de 0 à 15 dB sur 23 crans (0,5 dB jusqu'à 7 dB, puis 1 dB),
bouton Cut par bande, fréquences sur 11 positions.
Topologie : les bandes en boost sont additionnées en parallèle (comme les passe-bandes actifs en parallèle du museq :
deux boosts qui se chevauchent s'additionnent en amplitude), les bandes en Cut et les filtres passent en série,
les shelves en miroir exact du boost.
Warm (interrupteur) : caractère d'EQ passif façon Manley Massive Passive. Étage de sortie suréchantillonné x4 :
noyau et lampe (H3 devant H2 comme sur les enregistrements de la vraie machine, environ 0,075 % à +4 dBu, couleur qui tient dans les
passages calmes, grande réserve, légère mémoire après un passage fort) suivie d'une limitation de slew.
CAL dose les deux : à -18, slew très léger (17 kHz à 0 dBFS) ; à -24, slew calé sur le mode Warm du museq (courbes du manuel
Elysia p. 13 : limite 8,5 kHz à +18 dBu, légère pente fixe, -3 dB à 21 kHz). Entre les deux, noyau, lampe et
inductance se dosent (deux tiers à -21, un tiers à -24) : -18 = Massive Passive, -24 = arrondi du museq avec une touche de Massive.
Saturation d'inductance sur les boosts des bandes Low et Bottom (flux intégré, courbe sinus avec biais de magnétisation,
d'après Airwindows Coils/Coils2, licence MIT) : propre sur les petits boosts, du poids sur les gros boosts de grave.
Les shelves Low et High gagnent une légère bosse au-dessus du coude (environ 0,25 dB à 6 dB de boost), miroir exact en Cut.
Tolérances de composants entre gauche et droite (fixes, 1 à 2 % en fréquence et 0,1 dB au plus) sur Middle, Top et High ;
Low et Bottom restent identiques pour garder le grave centré.
Le tout reste calibré par CAL (0 dBu) avec la barre de chauffe.
Suréchantillonnage à phase linéaire : l'aigu garde son calage dans le temps. Latence fixe de 76 échantillons (1,7 ms à 44,1 kHz), Warm allumé ou non,
compensée par l'hôte. Éteint et réglages au neutre, la sortie est identique au bit près. Gain match, Output, Link, bypass par bande, solo, A/B.

Les filtres sont calculés par appariement de magnitude sur les prototypes analogiques : les courbes gardent leur forme
jusqu'à Nyquist, sans écrasement dans l'aigu (shelf jusqu'à 35 kHz). Près de Nyquist, une bande utilise deux sections
ajustées ensemble : moins de 0,05 dB d'écart avec l'analogique sur toutes les positions, à 44,1 / 48 / 96 kHz.
Les changements de réglage (potards tournés vite, automation, Warm, Solo, Bypass) passent par des fondus de 20 ms, sans clic.
Gain match compare la sonie avant et après l'EQ (pondération K, ITU-R BS.1770), pas le niveau RMS brut.
Traitement 64 bits de bout en bout si l'hôte le propose (seul le FIR du Sub mixed phase reste en 32 bits).

## Télécharger

Dernière version vérifiée (liens fixes) : [MasteringEQ Windows](https://github.com/V1ancy/Mastering-eq/releases/latest/download/MasteringEQ-Windows.zip), [MasteringEQ Mac](https://github.com/V1ancy/Mastering-eq/releases/latest/download/MasteringEQ-Mac.zip), [manuel](https://github.com/V1ancy/Mastering-eq/releases/latest/download/MasteringEQ_Manuel.pdf).

## Compiler
Chaque push lance GitHub Actions : Windows et macOS (universel) en VST3, validés par pluginval (niveau 10).
Les fichiers sont dans l'onglet Actions > le dernier build > Artifacts.

En local : `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`

## Installer
Windows : copier `Mastering EQ.vst3` dans `C:\Program Files\Common Files\VST3`.
macOS : copier le `.vst3` dans `~/Library/Audio/Plug-Ins/VST3`, puis (plugin non signé) :
`xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Mastering\ EQ.vst3`

## Tests du moteur
`c++ -O2 -std=c++17 -ISource tests/engine_test.cpp -o engine_test -pthread && ./engine_test`

## Police
Outfit (The Outfit Project Authors), licence SIL Open Font License 1.1 : voir `Resources/fonts/OFL.txt`.
