# Lazer FM dans DEEP ΔΙΑΣΤΗΜΑ 0.11.0

## Première écoute hors antenne

Choisir **Preset → Lazer FM**, puis **Expert → Limiteur → Lazer FM**.
Le dosage initial de 65 % mélange linéairement le signal traité et le signal direct.
Les deux gardent la même latence. Le limiteur reste en aval, avec 3 ms
d’anticipation et une consigne de −2 dBTP. La largeur reste à 100 %.
Le compresseur trois bandes, Auto Gain, Restore, la coloration et le renfort
de présence restent à zéro ou désactivés dans ce preset.

Pour isoler l’effet, charger Lazer FM dans A, copier A vers B et ramener
uniquement le dosage Lazer FM de B à 0 %. Conserver le même limiteur.
Comparer un passage calme, une entrée de grave et un passage dense à niveau perçu
égal, en compensant le niveau à l'écoute après le plug-in. Vérifier la stabilité
de la voix au centre, l’attaque du grave, les sifflantes et le retour en mono.
Si le grave perd son attaque, essayer 35 à 45 %. Le bouton DYNAMICS suspend aussi
Lazer FM. Le bypass général contourne toute la chaîne en conservant la latence.

Dans la régie web, charger un preset prépare les réglages localement.
Pour comparer les deux réglages hors antenne, appliquer chaque variante à la station
et attendre la confirmation du moteur. Seule la mémorisation au démarrage
rend les réglages actifs persistants après un redémarrage.

## Du rack au DSP

Le [catalogue CRL FM-4](https://steampoweredradio.com/pdf/crl/catalogs/CRL%20FM-4%20Stereo%20Processing%20System%20Catalog%20Circa%201983.pdf#page=4)
décrit quatre appareils. Le [manuel SEP-400A, chapitre IV](https://www.torridheatstudios.com/Documents/CRL/CRL%20SEP400/SEP400A%20Manual.pdf#page=28)
détaille le traitement, le schéma fonctionnel (p. 31 du PDF) et les deux
feuilles du circuit (p. 32–33). Le choix de 700 Hz suit le manuel, sections
3 et 4. Le catalogue du système indique 800 Hz. La révision utilisée à Toulouse
et les réglages d'antenne restent inconnus.

| Étage | Fonction retenue | Choix numérique RDU |
|---|---|---|
| SPP-800 | Régulation de niveau sur deux bandes à 400 Hz | Gain de 0,60 à 1,30 par bande. Retour vers l'unité sur les passages faibles. |
| Paire de SEP-400A | Quatre voies parallèles, contrôle de dynamique, sommation | Séparations à 100, 700 et 5 000 Hz. Même gain gauche et droite dans chaque bande. Le gain des quatre compresseurs se fige sous le seuil de détection. |
| Section PEP des SEP | Compression large bande après sommation | Réduction maximale proche de 6 dB, attaque de 0,8 ms et retour de 90 ms. |
| SMP-800 | Contrôle des crêtes de sortie | Limiteur existant de DEEP avec estimation ×4. Aucun écrêtage FM, préaccentuation d'émission ou filtre final à 15 kHz ajouté. |

Les détecteurs, seuils et temps sont des choix de conception pour le prototype.
Aucune mesure du matériel de Lazer ne permet d'étalonner son comportement exact.
Les contrôles de l'onglet Dynamique règlent toujours le compresseur trois bandes
qui suit Lazer FM. Laisser ce dernier compresseur à zéro pour la comparaison.

## Mesures historiques de la version 0.10.0

Le test Lazer utilise des signaux synthétiques. À 48 kHz, sur une sinusoïde
de 60 Hz en régime établi, le dosage de 65 % donne +1,41 dB à 0,05 de crête
et −4,15 dB à 0,80 de crête, avant limiteur. Le test à 18 kHz vérifie
que la bande au-dessus de 15 kHz reste présente.

Essai local sur 12 secondes de bruit rose stéréo à 48 kHz avec trois niveaux et
des impulsions à 1,20. Mesures de crête par FFmpeg avec ebur128, avant et après
un encodage AAC à 192 kbit/s suivi du décodage.

| Consigne | PCM | AAC décodé |
|---|---|---|
| −1,5 dBTP | −1,6 dBTP | −0,9 dBTP |
| −2,0 dBTP | −2,1 dBTP | −1,4 dBTP |

Le second réglage garde davantage de marge dans cet essai. Les crêtes après
encodage dépendent du programme et du codec. Vérifier le fichier décodé
avec les réglages réels avant tout usage. Écoute comparative et contrôle des flux Linux
à refaire sur la version actuelle. Aucun serveur ni flux de diffusion utilisé.
