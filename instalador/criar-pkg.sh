#!/bin/bash
# Uso: criar-pkg.sh <pasta Release dos artefatos> <saida.pkg>
set -euo pipefail
AQUI="$(cd "$(dirname "$0")" && pwd)"
T="$(mktemp -d)"
mkdir -p "$T/raiz/VST3" "$T/raiz/Components"
ditto "$1/VST3/Mare Flanger.vst3" "$T/raiz/VST3/Mare Flanger.vst3"
ditto "$1/AU/Mare Flanger.component" "$T/raiz/Components/Mare Flanger.component"

# Sem isto o macOS pode instalar por cima de outra copia (em Downloads, por exemplo)
# ou pular a instalacao quando a versao for a mesma.
pkgbuild --analyze --root "$T/raiz" "$T/c.plist"
i=0
while /usr/libexec/PlistBuddy -c "Print :$i" "$T/c.plist" >/dev/null 2>&1; do
    plutil -replace "$i.BundleIsRelocatable" -bool NO "$T/c.plist"
    plutil -replace "$i.BundleIsVersionChecked" -bool NO "$T/c.plist"
    i=$((i + 1))
done
test "$i" -ge 2

pkgbuild --root "$T/raiz" --component-plist "$T/c.plist" --install-location /Library/Audio/Plug-Ins \
    --identifier com.georgefaria.mareflanger.pkg --version "${VERSAO:-0.1.0}" "$T/componente.pkg"
productbuild --distribution "$AQUI/distribution.xml" --package-path "$T" "$2"
