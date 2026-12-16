#!/bin/bash
# Fabrique build/dongletris_VERSION_amd64.deb. Sans code de Realtek : le paquet ne contient
# que notre image, assemblée avec le firmware du PC au moment de l'installation.
set -euo pipefail
umask 022
cd "$(dirname "$0")/.."
ID=io.github.clem_pnt.dongletris
V=$(sed -n 's/^VERSION, .* = \([0-9]*\), .*/\1/p' pc/fenetre.py)
R=build/paquet L=build/paquet/usr/lib/dongletris
rm -rf "$R"
install -D -t "$L" essai.sh tetris
strip "$L/tetris"
install -D -t "$L/pc" pc/accueil.py
install -m 644 -t "$L/pc" pc/fenetre.py
install -D -t "$L/outils" outils/garde.sh
install -m 644 -t "$L/outils" outils/construire.py outils/tetris-bt-garde.service outils/tetris-bt-garde.path
install -D -m 644 -t "$L/build" build/image.bin
mkdir "$L/droits"
for a in installer preparer pont; do
    printf '#!/bin/sh\n# Lancé par pkexec ; les arguments reçus sont ignorés.\nexec /usr/lib/dongletris/essai.sh %s\n' $a > "$L/droits/$a"
done
chmod 755 "$L"/droits/*
install -D -m 644 paquet/jeu.desktop "$R/usr/share/applications/$ID.desktop"
install -D -m 644 paquet/icone.svg "$R/usr/share/icons/hicolor/scalable/apps/$ID.svg"
install -D -m 644 paquet/jeu.policy "$R/usr/share/polkit-1/actions/$ID.policy"
install -D -m 644 LICENSE "$R/usr/share/doc/dongletris/copyright"
mkdir "$R/DEBIAN"
cat > "$R/DEBIAN/control" <<F
Package: dongletris
Version: $V
Architecture: amd64
Maintainer: Clem-pnt <pinot_cl@aragonite.fr>
Installed-Size: $(du -sk "$R/usr" | cut -f1)
Depends: libc6 (>= 2.34), python3, python3-gi, python3-cairo, gir1.2-gtk-4.0, pkexec, zstd, xz-utils, linux-firmware | firmware-realtek
Recommends: pulseaudio-utils, fonts-cantarell
Section: games
Priority: optional
Homepage: https://github.com/clem-pnt/dongletris
Description: Jeu de blocs qui tourne dans une clé Bluetooth RTL8761BU
 Le jeu s'exécute dans la puce de la clé ; le PC affiche et joue les sons.
 La clé garde ses fonctions Bluetooth. Rien n'y est chargé avant l'accord
 donné au premier lancement.
F
cat > "$R/DEBIAN/prerm" <<'F'
#!/bin/sh
# Désinstallation : la clé retrouve le firmware de Realtek.
[ "$1" != remove ] || /usr/lib/dongletris/essai.sh retirer || true
F
cat > "$R/DEBIAN/postrm" <<'F'
#!/bin/sh
[ "$1" != purge ] || rm -f /var/log/dongletris.log
F
chmod 755 "$R/DEBIAN/prerm" "$R/DEBIAN/postrm"
dpkg-deb --root-owner-group --build "$R" "build/dongletris_${V}_amd64.deb"
