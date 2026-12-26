#!/bin/bash
# Compila e instala VST3 e AU em ~/Library/Audio/Plug-Ins
set -e
cd "$(dirname "$0")"
command -v cmake >/dev/null || { echo "Falta o CMake. Instale com: brew install cmake"; exit 1; }
xcode-select -p >/dev/null 2>&1 || { echo "Faltam as ferramentas da Apple. Rode: xcode-select --install"; exit 1; }
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCOPIAR_PLUGIN=ON
cmake --build build --config Release --parallel
echo "Pronto. Abra o Ableton e procure por Mare Flanger."
