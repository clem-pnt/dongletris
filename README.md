# Dongletris

Un jeu de blocs qui tourne sur une clé Bluetooth Realtek RTL8761BU : règles, hasard, rythme,
menu, pause, dessin, animations et lecture de la souris Bluetooth. Le PC sert de carte
graphique : il exécute les ordres de dessin de la puce et transmet les clics qu'il reçoit.

![Le jeu](docs/jeu.png)

## Avant d'essayer

- Seulement pour une clé **RTL8761BU** avec le firmware Linux 0xdfc6d922 (mai 2023). Le
  projet a été fait et essayé sur une seule clé, avec une seule souris : la lecture
  directe de la souris dépend du format de ses messages.
- Le jeu remplace le firmware en mémoire vive ; débrancher la clé suffit à l'effacer,
  sauf après `installer`, qui se défait par `retirer`. À tes risques malgré tout.
- Aucun code de Realtek ici : le firmware est fabriqué chez toi à partir du fichier
  fourni par ta distribution. **Ne publie pas `build/` ni `rom/`**, qui en contiennent.

### Avec le paquet (Ubuntu, Pop!_OS, Debian, PC 64 bits)

Télécharge le `.deb` depuis la [page des versions](https://github.com/clem-pnt/dongletris/releases), puis :

    sudo apt install ./dongletris_16_amd64.deb

Puis l'icône du jeu. Au premier lancement, il demande l'accord et le mot de passe pour
s'installer sur la clé ; ensuite, plus de mot de passe. `sudo apt remove dongletris`
remet le firmware d'origine. Sans clé, « Jouer sans la clé » simule la puce.

### Depuis les sources

Il faut Linux, gcc, `gcc-mipsel-linux-gnu`, Python 3 avec GTK 4 et pycairo.

    make tetris && ./jouer.sh --simu   # sans la clé
    make firmware && ./jouer.sh        # sur la clé
    make paquet                        # build/dongletris_16_amd64.deb

## Fichiers

- `puce/` : tout le programme, sans libc ni allocation
- `pc/` : la fenêtre et le pont vers la clé (ou vers une puce simulée)
- `paquet/` : de quoi faire le `.deb` ; `pc/accueil.py` est ce que lance l'icône
- `./jouer.sh` pour jouer (`--simu` sans la clé) ; `make test` pour les tests

## État

- [x] Version 1 sur la vraie clé (2026-12-16) : règles sur la puce, horloge et graine sur le PC
- [x] Version 2 construite et testée en émulation : horloge et graine sur la puce
- [x] Version 2 sur la vraie clé (2026-12-16), souris et casque connectés en même temps
- [x] Version 3 construite et testée en émulation : fantôme, record
- [x] Version 3 sur la vraie clé (2026-12-16)
- [x] Version 4 construite et testée en émulation : la puce lit elle-même la souris Bluetooth
- [x] Version 4 sur la vraie clé (2026-12-16) : stable, mais souris non reconnue (mauvais format de rapport)
- [x] Version 5 : format corrigé d'après une vraie capture, rejouée en émulation
- [x] Version 5 sur la vraie clé (2026-12-16) : la puce lit la souris, 0 clic passé par le PC en pleine partie
- [x] Version 6 construite et testée en émulation : menu, pause et écran sur la puce
- [x] Version 6 sur la vraie clé (2026-12-16) : 52 actions de souris, 147 paquets d'écran, aucun perdu
- [x] Version 7 : blocs en relief, fantôme tramé, éclair des lignes, cadre coloré selon le niveau
- [x] Version 8 : panneaux, barre de progression, colonnes alternées, tas éteint en pause ou perdu
- [x] Version 9 : menu centré, changements d'écran allégés ; fenêtre haute définition (`pc/fenetre.py`)
- [x] Version 9 sur la vraie clé (2026-12-16)
- [x] Version 10 : la puce dirige le dessin (couleurs, motifs, mise en page, animations) ; plus de version terminal
- [x] Version 10 sur la vraie clé (2026-12-16) : 174 actions de souris, 1103 paquets d'écran
- [x] Version 11 : record gardé par le PC et rendu à la clé ; installation permanente
- [x] Version 11 sur la vraie clé (2026-12-16)
- [x] Version 12 : combos, quadruples à la suite, sons
- [x] Version 13 : musique ; essayée sur la vraie clé (2026-12-16)
- [x] Version 14 : même jeu, 2 Ko de moins
- [x] Version 14 essayée sur la vraie clé (2026-12-17)
- [x] Version 15 : le jeu s'appelle Dongletris ; paquet `.deb`
- [x] Version 15 essayée sur la vraie clé, installée par le paquet (2026-12-17)
- [x] Version 16 : hasard matériel, record annoncé par Bluetooth
- [x] Version 16 essayée sur la vraie clé, annonce vue par un téléphone (2026-12-17)

## Souris lue par la puce

Les paquets Low Energy déchiffrés attendent dans une liste (tête 0x80124c84) avant de
partir vers le PC. Message 406 à la tâche 3, puis, si le bit 0x10000 du réglage
0x80120154 est mis, 1109 à la tâche 4. On remplace ces deux tâches dans la table
0x8012ae8c, relue à chaque message. Seules les notifications ATT de 7 octets sont lues (boutons, X et Y sur 16 bits, molette, 0 ; vérifié par `outils/capture.py`).
Tant que le jeu tient la souris, menu compris, clics et molette sont effacés du rapport.

La souris est rendue au PC : depuis le menu, par un clic droit en pause, quand la
fenêtre n'est plus devant ou que le curseur en sort (reprise à son retour), à la fermeture, et toute seule si le PC ne donne plus signe
de vie pendant 3 s (`P_PRESENT` toutes les secondes). Un clic dans la fenêtre la reprend.

## Écran

La puce envoie des ordres de dessin (`puce/ecran.h`) pour une surface de 240 x 176
unités, que le PC agrandit : rectangles arrondis, contours, textes, et motifs qu'elle
définit une fois (bloc, fantôme, éclat) puis pose en 5 octets. Deux niveaux :

- le dessin de fond, dont elle ne renvoie que les objets et les cases changés ;
- le calque (pièce, fantôme, éclats, pause), remplacé d'un coup, 50 fois par seconde
  au plus et seulement pendant une animation. Il tient toujours dans un paquet.

Les paquets (240 octets au plus, toutes les 20 ms) sont numérotés : s'il en manque un,
ou si la fenêtre change de taille, le PC redemande tout. Il ne montre un écran neuf
qu'une fois complet.

## Place dans la puce

Compilation d'un bloc (`puce/tout.c`), options de vitesse coupées (`COMPACT` dans le
Makefile), textes désignés par un numéro, et objets du dessin sans code de comparaison :
chacun est écrit en brouillon, et n'est envoyé que si l'empreinte de ses octets a changé.
La mémoire du jeu est mise à zéro par `installer()`, sauf la section `.garde`.

## Son et bonus

La puce envoie ses notes (`O_SON` : timbre, durée, force, notes) ; `Synthe`, dans
`pc/fenetre.py`, les joue par `pacat` (paquet pulseaudio-utils ; sans lui, jeu muet).
Musique : « Korobeïniki », air populaire russe. La puce garde la partition (un octet par
note) et envoie une mesure à la fois (`O_MUSIQUE`, mélodie et basse) ; un minuteur
appelle la suivante, plus vite à chaque niveau.
Combo : 50 points x niveau par pièce d'affilée qui complète des lignes, à partir de la
deuxième. Quadruple sur quadruple, sans autre ligne entre les deux : 1800 au lieu de 1200.

## Hasard et annonce

À chaque coup, le tirage des pièces est brassé avec le générateur de hasard matériel de la
puce (registre 0xb6001084 : 5, lu en 0xb6001086 et 0xb6001088, comme la commande LE Rand de
la ROM) et avec l'instant d'arrivée de chaque message radio de la souris.

« Annonce radio » (éteinte par défaut) diffuse « Pseudo record N » : tout appareil Bluetooth
à portée peut le lire. Le pseudo, trois syllabes, est calculé par la puce à partir de son
adresse Bluetooth (0x80120470). Elle décide du nom et du moment (`O_ANNONCE`) ; la fenêtre
le confie à BlueZ, qui gère déjà la radio de la clé. Tout s'arrête avec la fenêtre.

## Fenêtre

`pc/fenetre.py` (GTK 4, cairo) tourne sans droits et lance `tetris --pont` (par sudo),
qui relaie les octets entre elle et la clé. Elle ne choisit que la police
et la façon de jouer les notes.
Pas de `DrawingArea` : il faudrait le module python3-gi-cairo.

## Installation permanente et mises à jour

`installer` copie notre firmware dans `/lib/firmware/updates`, lu par le noyau avant
`/lib/firmware` : le fichier de Realtek n'est pas modifié. `outils/garde.sh` (systemd,
au démarrage et quand ce fichier change) retire le nôtre si Realtek sort une autre
version : la clé reçoit alors la nouvelle, et `jouer.sh` ne charge l'ancienne base avec
le jeu que jusqu'au redémarrage suivant. Nos adresses ne valent que pour une version
précise : l'adaptation se fait à la main, puis `installer` à nouveau.
Vérifié le 2026-12-16 : 0xdfc6d922 (2023-05-03) est la dernière du dépôt linux-firmware.

Le paquet ne contient que notre image : `essai.sh` l'assemble avec le firmware Realtek du
PC (`/var/lib/tetris-bt`). Les trois commandes de `droits/` sont les seules lancées en
root, par pkexec (`paquet/jeu.policy`) ; seule `installer` demande le mot de passe.

Record : `~/.local/share/tetris-bt/record`, rendu à la clé à l'ouverture (`P_RECORD`).

## Firmware (rtl8761bu_fw.bin, version 0xdfc6d922)

sha256 `1d7a9597349ad89344fa16c1913d3e39e9a12e966e417ca16871bc79bbe59edb`

Format : `Realtech`, version u32, nombre de correctifs u16, puis tableaux
d'identifiants (u16), de longueurs (u16) et de positions (u32).
Correctif utilisé : identifiant 2, position 0x3780, 30204 octets.

- Chargé en RAM à 0x8010a000, fin à 0x801115fc. Code MIPS16e petit-boutiste.
- DarkFirmware y ajoute 520 octets, jusqu'à 0x80111804.
- Aucune adresse citée par le correctif entre 0x80111602 et 0x80113ff0, soit
  environ 10 Ko libres ; la version 16 va jusqu'à 0x80113940, limite 0x80113f00. Rien au-delà de 0x80114000.
- Le code Realtek borne lui-même la zone correctif + config à 0x80113fff.
- La config doit rester à 0x801115fc (adresse fixe dans le code Realtek), et le
  noyau écrase les 4 derniers octets du correctif par la version.
- N'utiliser que le MIPS16 de base (`-mips2`) : Realtek n'emploie jamais
  save/restore/jrc/jalrc/zeb, et jalrc est signalé comme non fonctionnel.
- Notre image commence à 0x80111610 ; détour en 0x8010e306.
- Commande : opcode 0xFE22 avec 1 octet d'opération, puis fin de commande normale
  avec le statut « inconnue ». L'écran part dans des événements 0xFF (la ROM en
  envoie jusqu'à 248 octets par le même chemin).
- Le chargeur de la puce ne teste que « bloc 0 » et « dernier bloc » : pas de
  limite à 128 blocs.

Fonctions de ROM utilisées (bit 0 à 1 = MIPS16) :

| Adresse | Rôle |
|---|---|
| 0x8001d071 | envoyer un événement (code, données, taille) |
| 0x80009b1d | créer un minuteur (périodique, &numéro, rappel, arg, 0) |
| 0x80009a6d | démarrer (numéro, ms), pas de 10 ms |
| 0x80009a31 | arrêter (numéro) |
| 0x800096ad | lire le compteur d'horloge 32 bits |
| 0x80009104 / 0x80009120 | couper / rétablir les interruptions (MIPS32) |


`make firmware` n'installe rien. `make emule` exécute les vraies fonctions de ROM
depuis rom/mem.bin, image mémoire tirée de la base Ghidra de DarkFirmware. C'est
du code Realtek : ne pas la publier.

Les adresses des fonctions de la ROM viennent de
https://github.com/darkmentorllc/DarkFirmware_real_i (dépôt sans licence :
ne pas copier son code ici, écrire notre propre crochet).

## Essai sur la vraie clé

    ./jouer.sh                  # fenêtre ; charge le firmware si besoin
    sudo ./essai.sh installer   # la clé reçoit le jeu à chaque démarrage ou branchement
    sudo ./essai.sh retirer     # enlève tout, remet le firmware d'origine
    ./essai.sh etat

Pas besoin de débrancher la clé : relancer le pilote btusb suffit, btrtl remet alors
la puce sur son code de ROM (commande 0xfc66) avant de recharger le firmware.

Le fichier de /lib/firmware n'est jamais modifié : le noyau lit le nôtre dans
/run/tetris-bt, oublié au redémarrage. Toute clé RTL8761BU branchée pendant que
c'est activé reçoit le firmware du jeu.

## Licence

Voir `LICENSE`. Sans lien avec Realtek ni The Tetris Company.
