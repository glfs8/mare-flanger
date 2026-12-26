# Marè

Flanger VST3 e AU para Mac, inspirado no comportamento dos flangers analógicos com chip BBD dos anos 70.

## Compilar no Mac

1. Instale as ferramentas da Apple: `xcode-select --install`
2. Instale o CMake: `brew install cmake`
3. No Terminal, dentro desta pasta: `bash compilar-mac.sh`

O script baixa o JUCE, compila e instala em `~/Library/Audio/Plug-Ins`. Depois, no Ableton, ative VST3 ou Audio Units em Settings > Plug-Ins e faça o rescan.

## Compilar pelo GitHub

1. Crie um repositório e suba o conteúdo desta pasta, incluindo a pasta oculta `.github`.
2. Na aba Actions, abra a execução e baixe `Install-Mare`.
3. Abra o `Install Mare.pkg` e siga os passos. Ele instala VST3 e AU em `~/Library/Audio/Plug-Ins`.
4. O instalador não é notarizado pela Apple. Se o Mac bloquear, vá em Ajustes do Sistema > Privacidade e Segurança e clique em Abrir Mesmo Assim.

## Controles

O valor de cada knob e os nomes Matrix, Sync e Bars só aparecem enquanto você mexe no controle.

- **Rate**: velocidade da varredura
- **Range**: distância entre o delay mínimo e o máximo. Em Filter Matrix, escolhe o delay fixo
- **Color**: realimentação
- **Tone**: corte de agudos do caminho com delay
- **Mix**: 50 % dá os cortes mais fundos com Color baixo. Com Color alto, os picos crescem e os cortes ficam mais rasos
- **Sync BPM**: trava a varredura na posição da música (divisões pensadas para 4/4)

O mar no meio do pedal mostra um ciclo inteiro da varredura: a altura é o tempo de delay e o barco é a posição atual. Com Sync, os números marcam os compassos.

## Presets

A plaquinha no topo mostra o preset atual. As setas passam pro anterior e pro próximo, e clicar no nome abre o menu. Um ponto vermelho avisa que você mexeu e ainda não salvou.

No menu, clicar num nome já carrega, e ele fica aberto pra comparar. **Save** regrava o seu preset atual, **Save as** cria um novo, **Delete** pede confirmação e manda pro Lixo, e **Folder** abre a pasta dos arquivos (`~/Library/Audio/Presets/George Faria/Mare`). Pra levar presets pra outro computador, copie os arquivos `.mare`.

Presets guardam só o som: paleta e bypass ficam como estão.

## Visual

Acima do logo tem três trocas. Clique passa pra próxima opção, botão direito abre a lista.

- **Paleta** (Mint, Mustard, Peach, Sky, White): só aparência, fica salva no projeto.
- **Tensão**: 10.45 V é a varredura calculada do esquema; 10.31 V é a medida num pedal real, que chega um pouco mais no agudo.
- **Mono, Stereo, Ping**: no Stereo a direita anda um quarto de ciclo na frente. No Ping os lados vão em sentidos opostos e a realimentação cruza. Os barcos mostram cada lado.

Tensão e modo mexem no som e podem ser automatizados.

As peças da massinha foram renderizadas em 3D no Blender e ficam juntas em `Arte/massinha.bin`.

## De onde vem o som

O motor em `Source/FlangerDSP.h` foi calculado a partir dos valores de componentes do circuito do Deluxe com chip SAD1024: ênfase e de-ênfase de agudos, realimentação tirada depois da soma, curva da varredura e faixa de delay. O clock foi ajustado numa medição publicada em fórum. A quantidade máxima de Color depende de um trimpot no pedal real, então `kLoopMax` é escolha nossa.

Mix em 50% e Tone em 18 kHz é como o pedal soa. Os dois controles são extras do plugin.

## Licença

Código sob AGPLv3 (veja `LICENSE`). O JUCE também é usado sob a AGPLv3. A fonte Margarine usa a SIL Open Font License (veja `Arte`).
