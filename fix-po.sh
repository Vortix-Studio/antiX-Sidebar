#!/bin/bash
# fix-po.sh — rigenera il catalogo e aggiorna tutte le traduzioni
set -e

DOMAIN="antix-sidebar"
PO_DIR="po"                      # cartella dove vive it.po (modifica se diversa)
IT_PO="$PO_DIR/it.po"
POT="$PO_DIR/$DOMAIN.pot"

# Sorgenti: aggiungi qui eventuali altre directory (es. sidebar.cpp, audio...)
SOURCES=$(find src -name '*.cpp' -o -name '*.h' -o -name '*.hpp')

# 1. Estrai tutte le stringhe traducibili (la macro _() e gettext)
xgettext --from-code=UTF-8 \
         -C --keyword=_ --keyword=i18n \
         -d "$DOMAIN" \
         --package-name="$DOMAIN" \
         --msgid-bugs-address="diego@example.com" \
         -o "$POT" $SOURCES

# 2. Merge: le traduzioni esistenti vengono mantenute,
#    le nuove marcate fuzzy, le rimosse marcate obsolete
msgmerge --update --backup=none "$IT_PO" "$POT"

# 3. Pulizia delle voci obsolete (#~ ) — commentale se vuoi tenerle
msgattrib --no-obsolete -o "$IT_PO" "$IT_PO"

# 4. Controllo sintattico e riepilogo
msgfmt -c --statistics -o /dev/null "$IT_PO" || true

echo
echo "Fatto. Controlla le voci marcate '#, fuzzy' in $IT_PO:"
grep -n -B1 'msgid' "$IT_PO" | grep -A1 fuzzy || echo "  (nessuna fuzzy)"
