#!/bin/bash
# Fait charger le firmware Tetris par Linux, sans modifier celui d'origine.
#   preparer (par jouer.sh) : dossier temporaire, oublié au redémarrage
#   installer : /lib/firmware/updates, que le noyau lit avant /lib/firmware
#   retirer   : enlève tout
set -euo pipefail
ICI=$(cd "$(dirname "$0")" && pwd)
PARAM=/sys/module/firmware_class/parameters/path
PILOTE=/sys/bus/usb/drivers/btusb
DOSSIER=/run/tetris-bt
INSTALLE=$DOSSIER/rtl_bt/rtl8761bu_fw.bin
NEUF=$ICI/build/rtl8761bu_fw.bin
ORIG=/lib/firmware/rtl_bt/rtl8761bu_fw.bin
FIXE=/lib/firmware/updates/rtl_bt/rtl8761bu_fw.bin
GARDE=/usr/local/lib/tetris-bt # copies appartenant à root : rien de permanent ne dépend de ce dossier-ci
UNITES=/etc/systemd/system
SHA=1d7a9597349ad89344fa16c1913d3e39e9a12e966e417ca16871bc79bbe59edb

arret() { echo "$1" >&2; exit 1; }
racine() { [ "$(id -u)" = 0 ] || arret "À lancer avec sudo."; }
actuel() { tr -d '\0\n' < "$PARAM"; }

# Interface USB de la clé, par exemple 1-5:1.0
trouver_cle() {
    local i d trouvees=()
    for i in "$PILOTE"/*:1.0; do
        [ -e "$i" ] || continue
        d=$(dirname "$(readlink -f "$i")")
        if [ "$(cat "$d/idProduct")" = 8761 ] && [ "$(cat "$d/manufacturer" 2>/dev/null)" = Realtek ]; then
            trouvees+=("$(basename "$i")")
        fi
    done
    [ ${#trouvees[@]} -gt 0 ] || { echo "Aucune clé RTL8761BU branchée." >&2; return 1; }
    [ ${#trouvees[@]} -eq 1 ] || { echo "Plusieurs clés RTL8761BU : n'en laisse qu'une." >&2; return 1; }
    echo "${trouvees[0]}"
}
hci() { ls "$PILOTE/$1/bluetooth" 2>/dev/null | head -1; }

# Relance le pilote : il remet la puce à zéro (commande 0xfc66) et recharge le
# firmware, comme si on la rebranchait. Réussi quand la clé donne sa version.
recharger() {
    local cle=$1 h i
    echo "Rechargement de la clé (souris et casque Bluetooth coupés quelques secondes)..."
    echo "$cle" > "$PILOTE/unbind"
    sleep 1
    echo "$cle" > "$PILOTE/bind" || return 1
    for i in $(seq 30); do
        sleep 0.5
        h=$(hci "$cle")
        if [ -n "$h" ] && hciconfig "$h" 2>/dev/null | grep -q "UP RUNNING"; then return 0; fi
    done
    return 1
}

activer() {
    local c
    [ -f "$NEUF" ] || arret "Firmware absent : lance d'abord 'make firmware'."
    origine_connue || echo "Realtek a mis à jour son firmware. Le jeu utilise encore l'ancienne base, jusqu'au prochain redémarrage." >&2
    c=$(actuel)
    [ -z "$c" ] || [ "$c" = "$DOSSIER" ] || arret "Un autre dossier de firmware est déjà réglé ($c), j'arrête."
    install -D -m 644 "$NEUF" "$INSTALLE"
    printf %s "$DOSSIER" > "$PARAM"
    [ "$(actuel)" = "$DOSSIER" ] || arret "Le réglage n'a pas été pris en compte."
}

origine_connue() { echo "$SHA  $ORIG" | sha256sum -c --status 2>/dev/null; }

# Notre firmware est-il celui que le noyau lirait maintenant ?
en_place() {
    if [ "$(actuel)" = "$DOSSIER" ]; then cmp -s "$NEUF" "$INSTALLE"
    else [ -z "$(actuel)" ] && cmp -s "$NEUF" "$FIXE"; fi
}
oublier_temporaire() {
    if [ "$(actuel)" = "$DOSSIER" ]; then printf '\0' > "$PARAM"; fi
    rm -rf "$DOSSIER"
    [ "$(actuel)" != "$DOSSIER" ] || arret "Échec : redémarre le PC pour annuler."
}

case "${1:-}" in
jouer) arret "Pour jouer : ./jouer.sh, sans sudo." ;;
pont|preparer)
    racine
    # pont : appelé par jouer.sh ; la sortie standard est réservée aux paquets
    if [ "$1" = pont ]; then exec 3>&1 1>&2; fi
    [ -x "$ICI/tetris" ] || arret "Jeu absent : lance d'abord 'make tetris'."
    cle=$(trouver_cle)
    h=$(hci "$cle")
    if ! en_place || [ -z "$h" ] || ! "$ICI/tetris" --verifier "$h" 2>/dev/null; then
        en_place || activer
        recharger "$cle" || arret "La clé n'est pas revenue : débranche-la, rebranche-la et réessaie."
        h=$(hci "$cle")
        "$ICI/tetris" --verifier "$h" || arret "Débranche la clé, rebranche-la et réessaie."
    fi
    if [ "$1" = preparer ]; then exit 0; fi
    exec 1>&3 3>&-
    exec "$ICI/tetris" --pont "$h"
    ;;
installer)
    racine
    [ -f "$NEUF" ] || arret "Firmware absent : lance d'abord 'make firmware'."
    origine_connue || arret "Realtek a mis à jour son firmware : le jeu doit d'abord être adapté. Rien n'est installé."
    if [ -e "$FIXE" ] && ! cmp -s "$FIXE" "$GARDE/firmware.bin"; then arret "Il y a déjà un autre firmware dans $FIXE, j'arrête."; fi
    install -D -m 755 "$ICI/outils/garde.sh" "$GARDE/garde.sh"
    install -m 644 "$NEUF" "$GARDE/firmware.bin"
    install -D -m 644 "$NEUF" "$FIXE"
    install -m 644 "$ICI/outils/tetris-bt-garde.service" "$ICI/outils/tetris-bt-garde.path" "$UNITES/"
    systemctl daemon-reload
    systemctl enable --quiet --now tetris-bt-garde.path
    systemctl enable --quiet tetris-bt-garde.service
    oublier_temporaire
    echo "Installé : la clé recevra le jeu à chaque démarrage et à chaque branchement."
    cle=$(trouver_cle) || exit 0
    h=$(hci "$cle")
    if [ -z "$h" ] || ! "$ICI/tetris" --verifier "$h" 2>/dev/null; then
        recharger "$cle" || arret "La clé n'est pas revenue : débranche-la et rebranche-la."
        "$ICI/tetris" --verifier "$(hci "$cle")" || arret "Installé, mais le jeu ne répond pas. Pour tout annuler : sudo ./essai.sh retirer"
    fi
    echo "Prêt : ./jouer.sh"
    ;;
retirer)
    racine
    if [ -e "$UNITES/tetris-bt-garde.path" ]; then
        systemctl disable --quiet --now tetris-bt-garde.path tetris-bt-garde.service || true
    fi
    rm -f "$UNITES/tetris-bt-garde.path" "$UNITES/tetris-bt-garde.service"
    systemctl daemon-reload
    if cmp -s "$FIXE" "$GARDE/firmware.bin"; then rm -f "$FIXE"; fi
    rmdir --ignore-fail-on-non-empty -p "$(dirname "$FIXE")" 2>/dev/null || true
    rm -rf "$GARDE"
    oublier_temporaire
    cle=$(trouver_cle) || exit 0
    recharger "$cle" || arret "Réglage retiré, mais la clé n'est pas revenue : débranche-la et rebranche-la."
    echo "Firmware d'origine rechargé."
    ;;
etat)
    if [ -e "$FIXE" ]; then echo "Jeu installé : oui"; else echo "Jeu installé : non"; fi
    [ "$(actuel)" != "$DOSSIER" ] || echo "Chargement temporaire : actif jusqu'au redémarrage"
    if origine_connue; then echo "Fichier Realtek : version connue, intact"; else echo "Fichier Realtek : mis à jour, le jeu est à adapter"; fi
    [ ! -f "$GARDE/ecarte" ] || cat "$GARDE/ecarte"
    cle=$(trouver_cle) && echo "Clé : $cle, $(hci "$cle")"
    ;;
*) echo "Usage : sudo ./essai.sh installer | retirer    (ou : ./essai.sh etat)" >&2; exit 2 ;;
esac
