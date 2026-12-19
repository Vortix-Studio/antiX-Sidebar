#!/bin/bash
# patch-it-po.sh — correzioni puntuali a TUTTI i file .po in po/
set -e
PO_DIR="${1:-po}"

[ -d "$PO_DIR" ] || { echo "Cartella non trovata: $PO_DIR"; exit 1; }

shopt -s nullglob
PO_FILES=("$PO_DIR"/*.po)
[ ${#PO_FILES[@]} -gt 0 ] || { echo "Nessun .po in $PO_DIR"; exit 1; }

remove_entry() {
    # $1 = percorso file, $2 = msgid da rimuovere
    python3 - "$1" "$2" <<'EOF'
import sys, re
path, msgid = sys.argv[1], sys.argv[2]
text = open(path, encoding='utf-8').read()
pattern = re.compile(
    r'(?:#[^\n]*\n)*msgid "' + re.escape(msgid) + r'"\nmsgstr "[^"]*"\n')
new, n = pattern.subn('', text)
open(path, 'w', encoding='utf-8').write(new)
print(f"    {'rimossa' if n else 'NON trovata'}: {msgid}")
EOF
}

for PO in "${PO_FILES[@]}"; do
    echo ">> $(basename "$PO")"
    cp "$PO" "$PO.bak"

    echo "   Aggiungo 'Meteo' se assente"
    grep -q 'msgid "Meteo"' "$PO" || sed -i '/^msgid "Change Location"/i\
msgid "Meteo"\
msgstr "Meteo"\
' "$PO"

    echo "   Rimuovo voci mai usate (bottoni senza _() nel codice)"
    for m in '_Cancel' '_OK' '_Apply' '_Open'; do
        remove_entry "$PO" "$m"
    done

    echo "   Compilazione di test"
    if msgfmt -c -o /dev/null "$PO"; then
        echo "     OK (backup in $PO.bak)"
    else
        echo "     ERRORE: ripristino dal backup"
        cp "$PO.bak" "$PO"
    fi
done

echo
echo "Verifica manuale consigliata:"
echo "  grep -rn '\"Location\"' src/   (prima di rimuovere 'Location' dai .po)"
