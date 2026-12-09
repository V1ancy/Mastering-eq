# Mastering EQ

EQ musical à crans, deux canaux (L/R ou M/S), inspiré des EQ de mastering hardware.
Cinq bandes par canal : Low (shelf ou coupe-bas résonant via Filter), Bottom, Middle, Top (cloches à Q proportionnel au gain,
bouton Narrow), High (shelf ou coupe-haut résonant via Filter). Gain de 0 à 15 dB sur 23 crans (0,5 dB jusqu'à 7 dB, puis 1 dB),
bouton Cut par bande, fréquences sur 11 positions.
Topologie : les bandes en boost sont additionnées en parallèle (comme les passe-bandes actifs en parallèle du museq :
deux boosts qui se chevauchent s'additionnent en amplitude), les bandes en Cut et les filtres passent en série,
en miroir exact du boost.
Warm (interrupteur) : caractère d'EQ passif façon Manley Massive Passive. Étage de sortie suréchantillonné x4 :
lampe (courbe asymétrique, H2 puis H3 quand on pousse) suivie d'une limitation de slew légère (atteinte vers 8 kHz à +18 dBu).
Saturation d'inductance sur les boosts des bandes Low et Bottom (flux intégré, courbe sinus avec biais de magnétisation,
d'après Airwindows Coils/Coils2, licence MIT) : propre sur les petits boosts, du poids sur les gros boosts de grave.
Les shelves Low et High gagnent une légère bosse au-dessus du coude (environ 0,25 dB à 6 dB de boost), miroir exact en Cut.
Le tout reste calibré par CAL (0 dBu) avec la LED de chauffe.
Éteint et réglages au neutre, la sortie est identique au bit près. Gain match, Output, Link, bypass par bande, solo, A/B.

Les filtres sont calculés par appariement de magnitude sur les prototypes analogiques : les courbes gardent leur forme
jusqu'à Nyquist, sans écrasement dans l'aigu (shelf jusqu'à 35 kHz).

## Compiler
Chaque push lance GitHub Actions : Windows et macOS (universel) en VST3, validés par pluginval (niveau 10).
Les fichiers sont dans l'onglet Actions > le dernier build > Artifacts.

En local : `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`

## Installer
Windows : copier `Mastering EQ.vst3` dans `C:\Program Files\Common Files\VST3`.
macOS : copier le `.vst3` dans `~/Library/Audio/Plug-Ins/VST3`, puis (plugin non signé) :
`xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Mastering\ EQ.vst3`

## Tests du moteur
`c++ -O2 -std=c++17 -ISource tests/engine_test.cpp -o engine_test && ./engine_test`

## Police
Inter (The Inter Project Authors), licence SIL Open Font License 1.1 : voir `Resources/fonts/OFL.txt`.
