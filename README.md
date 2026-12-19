# Países Muse Charm 3DS

Cliente homebrew do **Muse da Meta** para a família Nintendo 3DS. O modo Charm foi
projetado para usar o microfone e os alto-falantes do console. Segure **L ou R**,
fale em português brasileiro e solte para enviar. O aplicativo solicita uma
resposta de voz do Muse e tenta reproduzir o MP3 automaticamente.

**Versão de desenvolvimento.** A compilação e os testes de host exercitam o
cliente sem conta real. Use o checklist de console abaixo antes de publicar uma
versão estável.

- [Instalação, ferramentas e modos](docs/INSTALACAO.md)
- [Pareamento oficial com o app Muse pelo assistente Linux](SIGN-IN.md)
- [Código original Muse for 3DS, por Bryan Hull](https://github.com/bryanhull/muse-for-3ds)
- [Licença MIT e créditos](LICENSE) e [componentes de terceiros](THIRD_PARTY.md)

## Controles

| Controle | Ação |
| --- | --- |
| L / R | Segure para gravar. Solte para enviar. O botão **Segure para falar** também aceita toque. |
| A | No Charm, inicia ou envia uma gravação manual. No Contínuo, ativa ou encerra a escuta. No modo Conversa, abre o teclado. Durante uma resposta de voz, interrompe a reprodução ou cancela a espera. |
| B | Descarta a gravação, interrompe a resposta ou volta. No modo Conversa em repouso, abre a seleção de conversas. |
| X | Reconecta ao Muse. |
| Y | Abre as configurações. |
| SELECT / ZL | Alterna a orientação ou a rotação por movimento. |
| START | Sai. |

O modo **Charm** é o padrão. O modo **Conversa** mantém histórico e texto
opcional. O **Contínuo** precisa ser ativado com **A** a cada sessão. Envia após
uma pausa na voz, espera o áudio terminar e então abre a próxima janela de
escuta. Uma janela sem fala por 8 segundos pausa o modo. Cancelar, suspender,
perder a conexão ou falhar na reprodução desativa a escuta automática.

## Avatar e áudio

O cliente consulta o avatar da conta ao conectar e a cada dez minutos. Use
**Y → Sincronizar avatar** para atualizar manualmente. Para usar uma imagem
própria, siga o [guia de mascotes e cartão SD](docs/INSTALACAO.md#escolher-o-mascote).
Em **Y → Mascote**, escolha **Padrão**, **Cartola pixelada**, **Conta Muse**
ou **Cartão SD**. A cartola e os óculos da imagem fornecida se movem
separadamente com a amplitude da resposta. Nome, idioma, fundo, volume,
legendas e botões de voz também são ajustados em **Y**.

As mensagens de voz usam o transporte existente de WAV e pedem resposta curta
em PT-BR. O download da voz usa a rota documentada pelo
[SDK do Muse](https://github.com/meta/muse-gadget-sdk/blob/main/linux/src/musegadget/link_client.py).
O arquivo é mantido na memória, até 512 KiB, e decodificado em pequenos blocos
para o DSP. Se o Muse não entregar áudio, a resposta escrita continua disponível
nas legendas ou no histórico. A leitura manual em inglês do projeto original
continua acessível no leitor do modo Conversa.

## Validação no console

1. Pareie uma conta elegível e confirme que a conexão funciona após desligar o computador.
2. Importe um PNG e um JPEG, troque para o avatar da conta e confira a rotação.
3. Pergunte algo em PT-BR. Verifique transcrição, idioma, voz, volume e interrupção.
4. Cancele uma gravação com B e confirme que nada foi enviado. Repita em modo Contínuo.
5. Suspenda e acorde o 3DS, desligue e religue o Wi-Fi e confira a mesma conversa.
6. Repita os testes em um Old 3DS ou 2DS. Confira a voz durante uma resposta longa.
7. Instale o CIA e confirme que ele aparece ao lado do app original no menu HOME.
8. Desconecte a conta pelo menu e confirme que os dados locais foram removidos.

## Development

The fork retains the original project history and license. The development branch
is `codex/muse-charm-pt-br`. See the
[Portuguese installation and build guide](docs/INSTALACAO.md) for host tests,
preview, CIA tooling and experimental limitations.
