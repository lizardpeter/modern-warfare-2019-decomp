#!/bin/bash
# Patch an installed Ghidra's PDB feature: DefaultCompositeMember.removeUnnecessaryPadding delegates to
# PaddingRemoval, which gives the same result in linear time (see PaddingRemoval.java; Ghidra's own version never
# finished on the Xbox One MW2019 PDB). Fetches the one source file of the tag, applies DefaultCompositeMember.patch,
# compiles both classes against the installation and updates PDB.jar. Run TestPaddingRemoval.java afterwards.
#   tools/ghidra/patches/apply.sh /opt/ghidra Ghidra_12.1.4_build
set -euo pipefail
ghidra=$1 tag=$2
here=$(cd "$(dirname "$0")" && pwd)
pkg=Ghidra/Features/PDB/src/main/java/ghidra/app/util/bin/format/pdb
src=$(mktemp -d)
curl -sSfL "https://raw.githubusercontent.com/NationalSecurityAgency/ghidra/$tag/$pkg/DefaultCompositeMember.java" \
  --create-dirs -o "$src/$pkg/DefaultCompositeMember.java"
(cd "$src" && patch -p1 --no-backup-if-mismatch < "$here/DefaultCompositeMember.patch")
cp "$here/PaddingRemoval.java" "$src/$pkg/"
cp=$(find "$ghidra/Ghidra" -name '*.jar' | tr '\n' ':')
mkdir -p "$src/classes"
javac -nowarn -proc:none -cp "$cp" -d "$src/classes" "$src/$pkg/DefaultCompositeMember.java" "$src/$pkg/PaddingRemoval.java"
jar=$(find "$ghidra/Ghidra/Features/PDB" -name PDB.jar)
jar uf "$jar" -C "$src/classes" .
echo "patched $jar: $(cd "$src/classes" && find . -name '*.class' | wc -l) classes"
