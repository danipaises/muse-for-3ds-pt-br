# Instalação do Países Muse Charm 3DS

O pacote inclui o CIA, o 3DSX, o SMDH, o assistente de pareamento e as licenças.
Use um console com Luma3DS e FBI ou Homebrew Launcher.

## FBI

1. Extraia `PaisesMuseCharm3DS.zip` e copie `PaisesMuseCharm3DS.cia` para o
   cartão SD, por exemplo em `/cias/`.
2. No 3DS, abra **FBI → SD**, navegue até o CIA e escolha **Install CIA**.
3. Volte ao menu HOME e abra **Países Muse Charm 3DS**. O identificador CIA
   `000400000FC2D700` é distinto do título original.
4. Conecte o 3DS ao Wi-Fi e use [Parear com Muse](../SIGN-IN.md).

## Homebrew Launcher

1. Copie a pasta `3ds/PaisesMuseCharm3DS` do ZIP para `/3ds/` no cartão.
   Mantenha os arquivos `.3dsx` e `.smdh` juntos.
2. Abra o Homebrew Launcher e selecione **Países Muse Charm 3DS**.
3. Siga o [guia de pareamento](../SIGN-IN.md). A pasta de preferências do
   aplicativo é `/paises-muse/` na raiz do SD, separada do executável.

## Escolher o mascote

Use **Y → Mascote** e pressione **A** ou use **←/→** para escolher **Padrão**,
**Cartola pixelada**, **Conta Muse** ou **Cartão SD**. A escolha fica salva no
console. A Cartola pixelada usa o personagem da imagem fornecida pelo dono
do fork. No repouso, exibe a arte original. Durante o áudio, o chapéu pula
e os óculos se movem conforme o nível da voz.

### Personalizar o avatar do cartão SD

1. Com o console desligado, copie `personal.png` ou `personal.jpg` para
   `/paises-muse/`. Crie a pasta se necessário. O limite é 512 KiB e 16 a
   512 pixels por lado. Um PNG quadrado de 256×256 com fundo transparente
   funciona bem. Quando os dois arquivos são válidos, o PNG tem prioridade.
2. Abra o app e escolha **Y → Mascote → Cartão SD**. Use **Sincronizar avatar**
   para reler a imagem quando já estiver usando o cartão.
3. Escolha **Nome do assistente** e **Fundo** nas configurações. Selecione
   **Conta Muse** para voltar a encontrar o avatar sincronizado.

## Compilar no Ubuntu 24.04

Com Docker configurado e o repositório em um caminho sem espaços:

```sh
docker run --rm --network none -u "$(id -u):$(id -g)" \
  -v "$PWD:/src" -w /src \
  devkitpro/devkitarm@sha256:116afba8df8453961de2936ffab20dd441edf4d682856c1ec8b0e53d7ed0bbf5 \
  bash build.sh -j4
sudo apt install curl unzip zip
bash tools/package.sh
(cd dist && sha256sum -c SHA256SUMS)
```

Se devkitPro, devkitARM, libctru e citro2d já estiverem instalados, execute
`bash build.sh -j4` sem o contêiner. O empacotamento cria os três binários
de instalação e o ZIP em `dist/`.

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install ziglang==0.15.2 pillow cryptography
python tests/run.py .
bash tests/transfer.sh
bash tools/ui_preview/build.sh
```

## GitHub Actions e versões

A aba **Actions → Build and test → Run workflow** permite executar o build
na branch de desenvolvimento quando o workflow está disponível na branch
padrão. Um push na branch também executa a compilação e os testes. O artefato
**PaisesMuseCharm3DS** inclui o ZIP, os três arquivos e os hashes.

Após validar a conta e o hardware, use o ZIP e o `SHA256SUMS` do build
correspondente como anexos de uma futura GitHub Release. Antes da validação
mantenha os pacotes como artefatos de CI ou, se necessário, pré-lançamento.

## Voz e limites desta versão

- O teste de ponta a ponta deve confirmar se o Muse entrega a voz configurada
  para a conta, em português, e se o DSP consegue tocá-la sem interrupções.
  A animação acompanha o volume de cada bloco MP3. A imagem do avatar é um
  retrato animado, sem dados de fonemas para movimento de boca.
- As gravações usando os botões são limitadas a 30 s. O modo Contínuo usa
  estimativa de nível do microfone em meia-duplex. O limiar e o efeito
  do ruído precisam de validação no console.
- O [eSpeak NG](https://github.com/espeak-ng/espeak-ng/blob/master/docs/languages.md)
  oferece português brasileiro e é o candidato para síntese local leve.
  O [Piper](https://github.com/OHF-Voice/piper1-gpl) exige um runtime e modelos
  neurais. Nenhum dos dois está integrado ou medido no Old 3DS. O fallback
  prático desta versão são legendas e histórico.
- O cliente mantém o loop cooperativo do projeto original. Alguns passos
  herdados de rede ainda podem interromper o desenho por breves períodos.
- O cache de avatar local é separado das credenciais. As credenciais salvas
  exigem proteção física do SD. A compilação ARMv6K não comprova execução
  satisfatória nos seis modelos da família.
