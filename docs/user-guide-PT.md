# Guia do usuário

Guia prático para gravar, usar e entender os limites do `fdrp2040` como chave
de segurança FIDO2/CTAP2. **Use por sua conta e risco**: o projeto é fornecido
"como está", sem garantia de segurança, confiabilidade ou adequação a um
propósito específico.

## 1. Build e gravação

```bash
make setup
make build
make flash UF2_MOUNT=/media/$USER/RPI-RP2   # placa em modo BOOTSEL
```

Veja [building-PT.md](building-PT.md) para dependências locais, variáveis
CMake e todos os alvos do Make. Após gravar, a placa reenumera como
`fdrp2040 FIDO2 Key` (VID:PID padrão `1209:0001`). No Linux você pode checar:

```bash
lsusb -d 1209:0001
fido2-token -L
DEV="$(fido2-token -L | cut -d: -f1)"
fido2-token -I "$DEV"
```

Saída esperada do `-I`: `caps: 0x05`, versão `FIDO_2_0`, AAGUID de 16 bytes,
`options: rk, up, ...`, `maxmsgsiz: 1200` e `pin protocols: 1`.

## 2. Registrar e entrar em um site

Sirva o site em HTTPS (ou `http://localhost` para testes) e use WebAuthn:

- Escolha **Security key** para credencial não residente, ou um fluxo de
  Passkey para credencial residente/descoberta.
- Use `userVerification: "discouraged"` até definir um PIN e
  `attestation: "none"` (self-attestation não é confiável).
- Quando o navegador pedir, pressione BOOTSEL brevemente; o LED pisca enquanto
  o firmware aguarda presença.
- Se as permissões do Linux impedirem a detecção, configure a regra udev
  descrita na seção de udev de [building-PT.md](building-PT.md), depois
  reconecte a chave e reinicie o navegador. Se `uaccess` não estiver
  disponível, adicione seu usuário ao grupo `plugdev`
  (`sudo usermod -aG plugdev "$USER"`) e faça logout/login.

Veja [ctap-support-PT.md](ctap-support-PT.md) para comandos e limites
suportados, e [demos/conformance.md](../demos/conformance.md) para comandos
libfido2 de PIN, credenciais residentes e reset.

## 3. Usando como chave de backup

O `fdrp2040` é um **autenticador secundário/backup** prático para contas que já
têm outra chave ou fator de recuperação cadastrado. Não substitui uma chave de
hardware certificada em contas de alto valor.

Bons casos de uso:

- Chave sobressalente guardada em casa enquanto a chave comercial fica no
  chaveiro.
- Autenticador reproduzível de teste/desenvolvimento para WebAuthn, CTAP2 e
  ferramentas `fido2-*`.
- Segundo fator em serviços que permitem cadastrar várias chaves de segurança.

Limites para planejar:

- **Flash, não Secure Element:** `master_key`, estado do PIN, AAGUID e
  credenciais residentes ficam na SPI flash externa. Acesso físico permite
  extrair ou reescrever; não deixe a placa em porta USB não confiável.
- **Sem secure boot/atestado confiável:** quem consegue gravar o RP2040 pode
  substituir o firmware; self-attestation packed não prova fabricante/modelo.
- **Credenciais residentes vivem na placa:** placa perdida, resetada ou
  danificada perde suas Passkeys; mantenha outro autenticador cadastrado nas
  contas importantes e mantenha o código/UF2 reproduzível.
- **Limites:** 8 slots residentes, user id 32 bytes, nome/display 16 bytes cada,
  ClientPIN somente protocolo 1, sem gerenciamento de credenciais/large
  blobs/UV biométrico.
- **PIN:** defina um PIN (4..63 bytes) com `fido2-token -S`, altere com `-C`, e
  lembre que 8 tentativas erradas bloqueiam operações de PIN até
  `authenticatorReset` dentro de 10 segundos após o boot. O PIN é armazenado
  como `LEFT(SHA-256(PIN), 16)` sem salt, conforme o protocolo 1.
- **Reset:** desconecte/reconecte e rode `fido2-token -R <dev>` em até 10
  segundos, pressionando BOOTSEL quando o LED piscar. Isso apaga todas as
  credenciais e o estado de PIN.

Modelo de ameaças e detalhes de implementação completos:
[security-notes-PT.md](security-notes-PT.md) e [architecture-PT.md](architecture-PT.md).

## 4. Troubleshooting

| Sintoma | Verifique |
| --- | --- |
| `fido2-token -L` não lista o dispositivo | `lsusb -d 1209:0001`; cabo/porta USB; regra udev |
| Permissão negada ao abrir `/dev/hidrawN` | Configure a regra udev em [building-PT.md](building-PT.md), recarregue/trigger udev, reconecte; verifique `plugdev`/`uaccess` |
| `-I` mostra `caps: 0x01 (wink, nocbor, msg)` | `GetInfo` falhou; verifique AAGUID/flash e regrave o UF2 mais novo |
| Navegador não vê a chave | contexto seguro HTTPS/localhost; navegador reiniciado após regra udev; pressione BOOTSEL quando solicitado |
| LED não pisca no pedido de toque | firmware não respondendo ou build antigo; regrave; teste `demos/ctaphid_ping.sh` |
| Operações de PIN bloqueadas | 8 falhas atingidas; ciclo de energia e rode o reset em até 10 s |
| Reset retorna não permitido | Rode em até 10 segundos após o boot; pressione BOOTSEL quando o LED piscar |
| Build não encontra o Pico SDK | `make setup`, ou exporte um `PICO_SDK_PATH` válido |
| `fido2-token -L -r`/`-I -c`/`-D` falham | gerenciamento de credenciais CTAP 2.1 não é implementado; use asserções |

Para testes brutos de CTAPHID:

```bash
FDRP2040_HID="$DEV" ./demos/ctaphid_ping.sh
```

Para checagens manuais completas de hardware, siga
[demos/conformance.md](../demos/conformance.md) e
[demos/milestone3_ctap2.md](../demos/milestone3_ctap2.md).
