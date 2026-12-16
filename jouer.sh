#!/bin/bash
# Ouvre le jeu dans une fenêtre. La fenêtre tourne sans droits ; seul le pont vers la
# clé passe par sudo, qui demande le mot de passe dans ce terminal.
#   ./jouer.sh          sur la clé, firmware chargé si besoin
#   ./jouer.sh --simu   sans la clé, puce simulée sur le PC (record non gardé)
set -euo pipefail
ICI=$(cd "$(dirname "$0")" && pwd)
case "${1:-}" in
--simu) exec python3 "$ICI/pc/fenetre.py" "$ICI/tetris" --pont ;;
"") ;;
*) echo "Usage : ./jouer.sh [--simu]" >&2; exit 2 ;;
esac
[ "$(id -u)" != 0 ] || { echo "À lancer sans sudo : le mot de passe sera demandé." >&2; exit 1; }
sudo "$ICI/essai.sh" preparer
exec python3 "$ICI/pc/fenetre.py" --record "${XDG_DATA_HOME:-$HOME/.local/share}/tetris-bt/record" sudo "$ICI/essai.sh" pont
