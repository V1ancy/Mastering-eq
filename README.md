# DVIANCE EQ

EQ musical à crans, deux canaux (L/R ou M/S), inspiré des EQ de mastering hardware.
Cinq bandes par canal : Low (shelf ou coupe-bas résonant), Bottom, Middle, Top (cloches à Q proportionnel au gain,
bouton Narrow), High (shelf ou coupe-haut résonant). Gain sur 23 crans fins autour de 0, fréquences sur 11 positions.
Warm (interrupteur) : étage de sortie suréchantillonné x4, limitation de slew et harmoniques classe A.
Éteint et réglages au neutre, la sortie est identique au bit près. Gain match, Output, Mix, Link, bypass par bande, solo, A/B.

Les filtres sont calculés par appariement de magnitude sur les prototypes analogiques : les courbes gardent leur forme
jusqu'à Nyquist, sans écrasement dans l'aigu (shelf jusqu'à 35 kHz).

## Compiler
Chaque push lance GitHub Actions : Windows et macOS (universel) en VST3, validés par pluginval (niveau 10).
Les fichiers sont dans l'onglet Actions > le dernier build > Artifacts.

En local : `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`

## Installer
Windows : copier `DVIANCE EQ.vst3` dans `C:\Program Files\Common Files\VST3`.
macOS : copier le `.vst3` dans `~/Library/Audio/Plug-Ins/VST3`, puis (plugin non signé) :
`xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/DVIANCE\ EQ.vst3`

## Tests du moteur
`c++ -O2 -std=c++17 -ISource tests/engine_test.cpp -o engine_test && ./engine_test`

## Police
Inter (The Inter Project Authors), licence SIL Open Font License 1.1 : voir `Resources/fonts/OFL.txt`.
