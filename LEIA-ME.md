# Marè

Flanger VST3 e AU para Mac, inspirado no comportamento dos flangers analógicos com chip BBD dos anos 70.

## Compilar no Mac

1. Instale as ferramentas da Apple: `xcode-select --install`
2. Instale o CMake: `brew install cmake`
3. No Terminal, dentro desta pasta: `bash compilar-mac.sh`

O script baixa o JUCE, compila e instala em `~/Library/Audio/Plug-Ins`. Depois, no Ableton, ative VST3 ou Audio Units em Settings > Plug-Ins e faça o rescan.

## Compilar pelo GitHub

1. Crie um repositório e suba o conteúdo desta pasta, incluindo a pasta oculta `.github`.
2. Na aba Actions, abra a execução e baixe `Instalar-Mare`.
3. Abra o `Instalar Mare.pkg` e siga os passos. Ele instala VST3 e AU em `~/Library/Audio/Plug-Ins`.
4. O instalador não é notarizado pela Apple. Se o Mac bloquear, vá em Ajustes do Sistema > Privacidade e Segurança e clique em Abrir Mesmo Assim.

## Controles

- **Rate**: velocidade da varredura
- **Range**: distância entre o delay mínimo e o máximo. Em Filter Matrix, escolhe o delay fixo
- **Color**: realimentação
- **Tone**: corte de agudos do caminho com delay
- **Mix**: 50 % dá os cortes mais fundos com Color baixo. Com Color alto, os picos crescem e os cortes ficam mais rasos
- **Sync BPM**: trava a varredura na posição da música (divisões pensadas para 4/4)

A onda no meio do pedal mostra um ciclo inteiro da varredura: a altura é o tempo de delay e a bolinha é a posição atual. Com Sync, os números marcam os compassos.

## Onde mexer no som

As constantes ficam no topo de `Source/FlangerDSP.h`. A faixa de delay vem de uma medição publicada em fórum. Cortes de filtro, curva do LFO e limite do Color são estimativas para ajustar de ouvido.

## Licença

Código sob AGPLv3 (veja `LICENSE`). O JUCE também é usado sob a AGPLv3. As fontes Shrikhand e Archivo usam a SIL Open Font License (veja `Fontes`).
