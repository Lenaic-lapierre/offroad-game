#!/bin/sh
# Refabrique Content/Styles a partir de make_styles.py, dans la copie de travail, puis recupere le resultat.
#   sh Tools/make-styles.sh            les deux styles
#   sh Tools/make-styles.sh cartoon    un seul
#   sh Tools/make-styles.sh bouffee    seulement la poussiere et les fumees
#   sh Tools/make-styles.sh sol        seulement le sol, des deux styles
#   sh Tools/make-styles.sh herbe      seulement l'herbe et les fleurs, des deux styles
#   sh Tools/make-styles.sh brume      seulement la brume
#   sh Tools/make-styles.sh nuit       seulement les ciels et les objets (lune, etoiles, lampes)
#   sh Tools/make-styles.sh voiture    seulement la peinture, les matieres et les vitres de la jeep
#   sh Tools/make-styles.sh piece      seulement les pieces mecaniques
cd "$(dirname "$0")/.." || exit 1
root="$PWD"; copy="Saved/CopieEssai"; mkdir -p "$copy/Content" Content/Styles
[ $# -gt 0 ] && export OFFROAD_STYLES="$*"
log="$copy/Saved/styles.log"
"$(sh Tools/moteur.sh)/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$(cygpath -w "$root/$copy")\\Offroad.uproject" \
	-run=pythonscript "-script=$(cygpath -m "$root")/Tools/make_styles.py" -EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities \
	-unattended -nosplash -nullrhi "-abslog=$(cygpath -w "$root/$log")" > /dev/null 2>&1
grep -aE "MATERIAU OK|Places possibles|LogPython: Error|Fatal|\[SM6\]|error X|error:|Failed to compile" "$log" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-260 | sort -u | head -50
grep -aq "STYLES FINIS" "$log" || { echo "STYLES : ECHEC"; exit 1; }
cp -r "$copy"/Content/Styles/. Content/Styles/
[ -d "$copy/Content/Decor" ] && cp -r "$copy"/Content/Decor/. Content/Decor/
exit 0
