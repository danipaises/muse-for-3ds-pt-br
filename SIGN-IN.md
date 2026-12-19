# Parear com o Muse

O fluxo preferencial usa o [Muse Gadget SDK para Linux](https://github.com/meta/muse-gadget-sdk/tree/main/linux)
e a aprovação no app Muse. O assistente Linux faz somente a configuração inicial.
A conexão subsequente deve ocorrer pelo Wi-Fi do 3DS, conforme permitido para
a conta e o dispositivo. Esse fluxo ainda precisa de teste com conta real no 3DS.

## Antes de começar

- Use sua própria conta e um [token pessoal do SDK](https://gadgets.muse.ai/settings/sdk-tokens).
  Consulte os [termos do SDK](https://gadgets.muse.ai/sdk-terms).
- Use um computador Ubuntu 24.04 com um adaptador Bluetooth LE compatível
  com anúncio periférico e um celular com o app Muse.
- Coloque o 3DS e o computador na mesma rede privada. Redes de convidados
  podem bloquear a conexão direta.
- Execute os comandos da pasta do projeto ou do ZIP extraído.

```sh
sudo apt install bluez python3-gi python3-dbus python3-venv git
python3 -m venv --system-site-packages .venv
. .venv/bin/activate
python -m pip install 'musegadget @ git+https://github.com/facebookincubator/muse-gadget-sdk.git@b1446e29ebde92876158fcbe3690ad198cb9daff#subdirectory=linux'
python tools/companion.py pair
```

1. Digite o token somente no prompt oculto do assistente.
2. No app Muse, abra **Configurações → Dispositivos → Modo de desenvolvedor** e
   habilite aparelhos da comunidade, se a conta oferecer essa opção.
3. Em **Adicionar dispositivo**, escolha o nome exato mostrado no terminal.
   Aprove o aparelho e siga os passos de Wi-Fi mostrados pelo app.
4. No 3DS, escolha **Parear com Muse**. Informe ao assistente o conteúdo do QR
   ou o IP e as duas partes da chave exibidos pelo console.
5. Compare os seis dígitos nos dois aparelhos. Se coincidirem, pressione **A**
   para salvar o pareamento e conectar.
6. Ao confirmar que entrou, feche o assistente e reinicie o aplicativo no 3DS
   para testar o uso independente pelo Wi-Fi do console.

A transferência local exige confirmação no 3DS e usa criptografia autenticada
do projeto original. As credenciais persistentes ficam **em texto simples no
SD** em `paises-muse/device.json`. Mantenha o cartão, as cópias e os códigos
sob seu controle. A renovação usa a rotina existente do Gadget SDK no
reconectar. Se o pareamento for recusado, verifique as permissões da conta no
app Muse.

Para desconectar, use **Y → Desconectar conta** e confirme. Isso remove os
arquivos locais de sessão e o cache do avatar da conta. Para revogar o
dispositivo também no serviço, remova-o em **Configurações → Dispositivos**
no app Muse. A remoção de arquivos no SD não garante apagamento físico.

As telas de sessão pela rede e arquivo SD foram herdadas do projeto original.
A opção de sessão de uso único não salva o cookie no cartão. Use o
pareamento pelo app Muse para o fluxo principal.
