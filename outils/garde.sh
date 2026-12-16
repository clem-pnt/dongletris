#!/bin/sh
# Lancé par systemd au démarrage et quand le firmware Realtek change. Si Realtek a sorti
# une autre version, le nôtre s'efface : Linux chargera la nouvelle la prochaine fois.
# Installé dans /usr/local/lib/tetris-bt ; ne supprime que notre propre fichier.
RACINE=${TB_RACINE:-} # pour les tests
SHA=1d7a9597349ad89344fa16c1913d3e39e9a12e966e417ca16871bc79bbe59edb
ORIG=$RACINE/lib/firmware/rtl_bt/rtl8761bu_fw.bin
FIXE=$RACINE/lib/firmware/updates/rtl_bt/rtl8761bu_fw.bin
ICI=$RACINE/usr/local/lib/tetris-bt
# selon la distribution, le fichier est compressé ou non ; absent : paquet en cours de remplacement
if [ -f "$ORIG" ]; then lu=$(sha256sum < "$ORIG")
elif [ -f "$ORIG.zst" ]; then lu=$(zstd -dcq "$ORIG.zst" | sha256sum)
elif [ -f "$ORIG.xz" ]; then lu=$(xz -dc "$ORIG.xz" | sha256sum)
else exit 0; fi
[ "${lu%% *}" = "$SHA" ] && exit 0
cmp -s "$FIXE" "$ICI/firmware.bin" || exit 0
rm -f "$FIXE"
echo "Le $(date +%F), Realtek a mis à jour son firmware : Dongletris a été retiré du démarrage." | tee "$ICI/ecarte"
