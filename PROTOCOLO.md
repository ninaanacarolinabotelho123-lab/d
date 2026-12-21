# Together Play - servidor e protocolo

## Como rodar

```
python3 server.py                       # PS2 em tcp/7070, celular em http/8080, banco togetherplay.db
python3 teste_servidor.py               # teste automatico (29 verificações)
./gerar_certificado.sh 192.168.0.10     # HTTPS de teste (o microfone do celular exige HTTPS)
TP_TLS_CERT=tp-cert.pem TP_TLS_KEY=tp-key.pem python3 server.py
```

Variáveis: `TP_DB`, `TP_TCP_PORT`, `TP_HTTP_PORT`, `TP_TLS_CERT`, `TP_TLS_KEY`. Só biblioteca padrão do Python 3.

## Limites (iguais aos do PS2, por causa dos 32 MB de RAM)

8 servidores por usuário, 8 canais por servidor, 32 membros por servidor, 30 mensagens de histórico por canal.
Limitador: rajada de 6 comandos e 3 por segundo por conexão.

## Protocolo do PS2 (TCP, uma linha por comando, campos separados por TAB)

Textos livres (mensagens, nomes) são higienizados: TAB, quebra de linha e controles viram espaço.

| Cliente envia | Resposta / efeito |
|---|---|
| `HELLO token\|- nome foto dm_priv` | `OK uid token`, depois `SRV`/`CH`/`MEM`/`PRES`/`VOICE` de cada servidor, `PHONE 0\|1`, `READY` |
| `SRV_CREATE nome` | cria servidor + canal `geral` (texto) + `Voz Geral` (voz); `SRV`, `CH`..., `JOINED sid` |
| `SRV_JOIN CODIGO` | entra com o código de 6 letras; `ERR codigo_invalido`, `ja_e_membro`, `servidor_cheio`, `limite_de_servidores` |
| `CH_CREATE sid text\|voice nome` | só o dono; difunde `CH`; `ERR sem_permissao`, `limite_de_canais` |
| `MSG cid texto` | grava e difunde `MSG id cid uid nome foto ts texto` |
| `HIST cid` | `HMSG ...` (até 30) e `HEND cid` |
| `DM uid texto` / `DMHIST uid` | `DMSG id remetente nome foto ts texto destino`; respeita a privacidade (`ERR dm_bloqueada`) |
| `STATUS n texto` | muda presença (0 disponível, 1 ausente, 2 não perturbar, 3 invisível); difunde `PRES` |
| `PAIR CODIGO8` | registra o código do QR do celular; `PAIROK` |
| `VOICE_JOIN cid` / `VOICE_LEAVE` | entra/sai do canal de voz; `PHONE 0` se o celular não estiver ligado |
| `PING t` | `PONG t` (serve para medir o ping) |

Eventos do servidor: `SRV sid nome codigo dono`, `CH sid cid tipo nome`, `MEM sid uid`,
`PRES uid nome foto status texto online`, `VOICE cid uid:falando:mudo,uid:falando:mudo`, `PHONE 0|1`, `ERR motivo`.

## Voz híbrida (PS2 + celular)

1. O PS2 mostra um QR Code com `http(s)://SERVIDOR:8080/v?c=CODIGO8` e manda `PAIR CODIGO8`.
2. O celular abre a página `voz.html` (WebSocket `/ws?c=CODIGO8`). O servidor associa o celular ao usuário do PS2.
3. No PS2, `VOICE_JOIN cid`. O servidor manda `{"t":"join"}` ao celular, que abre o microfone e faz
   chamadas WebRTC (malha ponto a ponto, sinalização `{"t":"signal"}` pelo servidor) com os outros celulares do canal.
4. O celular avisa `{"t":"speaking","v":true}`; o servidor difunde `VOICE ...` e a TV do PS2 mostra quem fala.
   O PS2 não processa nenhum áudio.
5. **A voz pertence ao celular**: se o PS2 desconectar (por exemplo, ao abrir um jogo pelo OPL), a chamada continua.
   Ao voltar, o PS2 reconecta com o mesmo token e vê o estado atual. A voz só cai quando o celular fecha ou o usuário sai.

Mensagens do celular: `speaking`, `mute`, `signal` (`to`, `data`), `leave`.
Mensagens para o celular: `hello`, `join` (`cid`, `channel`, `peers`), `peer_join`, `peer_leave`, `signal` (`from`, `data`), `leave`.

## Segurança

- O protocolo TCP do PS2 **não é criptografado** nesta versão (o token trafega em texto). Use em rede local, VPN
  ou túnel até existir TLS no PS2. Para internet aberta, coloque um proxy TLS na frente e use HTTPS na página do celular.
- Navegadores só liberam o microfone em páginas **HTTPS** (ou localhost). Por isso o servidor aceita certificado.
- Chamadas de voz usam STUN público (`stun.l.google.com`). Para redes muito restritas, adicione um servidor TURN em `voz.html`.
