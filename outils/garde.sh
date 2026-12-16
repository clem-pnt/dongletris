#!/bin/sh
# Lancé par systemd au démarrage et quand le firmware Realtek change. Si Realtek a sorti
# une autre version, le nôtre s'efface : Linux chargera la nouvelle la prochaine fois.
# Installé dans /usr/local/lib/tetris-bt ; ne supprime que notre propre fichier.
RACINE=${TB_RACINE:-} # pour les tests
SHA=1d7a9597349ad89344fa16c1913d3e39e9a12e966e417ca16871bc79bbe59edb
ORIG=$RACINE/lib/firmware/rtl_bt/rtl8761bu_fw.bin
FIXE=$RACINE/lib/firmware/updates/rtl_bt/rtl8761bu_fw.bin
ICI=$RACINE/usr/local/lib/tetris-bt
[ -f "$ORIG" ] || exit 0 # paquet en cours de remplacement
echo "$SHA  $ORIG" | sha256sum -c --status && exit 0
cmp -s "$FIXE" "$ICI/firmware.bin" || exit 0
rm -f "$FIXE"
echo "Le $(date +%F), Realtek a mis à jour son firmware : Tetris a été retiré du démarrage." | tee "$ICI/ecarte"
