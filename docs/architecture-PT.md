# Arquitetura

`fdrp2040` é um firmware de aplicação única para RP2040 construído com o Pico
SDK. Ele implementa um autenticador FIDO2/CTAP2 sobre USB HID sem alocação
dinâmica nos caminhos de firmware.

## Camadas

```
USB HID (TinyUSB, relatórios IN/OUT de 64 bytes)
        │  enquadramento CTAPHID / canais / keep-alive
        ▼
CTAPHID (fdrp2040/src/ctaphid)
        │  mensagens CTAPHID_CBOR remontadas
        ▼
CTAP2 (fdrp2040/src/ctap2)
        │  comandos: MakeCredential, GetAssertion, GetInfo,
        │            ClientPIN, Reset, GetNextAssertion
        ▼
Credenciais      Crypto HAL         Flash KV          Placa
(cred/*)         (crypto_hal.*)     (flash_kv.*)       (user_presence.*)
        │              │                  │                   │
        └──── micro-ecc + MbedTLS ─────────┴──── região de flash + BOOTSEL/LED
```

As camadas de protocolo chamam apenas para baixo: USB → CTAPHID → CTAP2 →
credenciais, crypto, flash e placa.

## USB e CTAPHID

- Descritores USB: VID/PID padrão `0x1209`/`0x0001`, product string
  `fdrp2040 FIDO2 Key`, serial derivado de `pico_get_unique_board_id_string`.
  A única interface é HID FIDO (Usage Page `0xF1D0`, Usage `0x01`) com
  relatórios interrupt IN e OUT de 64 bytes. CDC e MSC ficam desabilitados.
- O CTAPHID suporta `INIT`, `PING`, `WINK`, `CANCEL`, `KEEPALIVE` e `CBOR`.
  `CTAPHID_MSG` (U2F/CTAP1) não é implementado e retorna ISO7816 `0x6D00`.
- O tamanho máximo de mensagem CTAP remontada é `maxMsgSize = 1200` bytes.
  Frames INIT carregam 57 bytes de payload; frames CONT carregam 59.
- A tabela de canais tem 8 contextos. Quando cheia, um `CTAPHID_INIT` broadcast
  recicla o canal ocioso menos recentemente usado (exceto um em montagem ou com
  keep-alive armado); só se nenhum puder ser reciclado retorna
  `CTAPHID_ERR_CHANNEL_BUSY` (`0x06`).
- Keep-alives são enviados a cada 100 ms enquanto armados, com status `0x01`
  (processando) ou `0x02` (presença necessária). O LED pisca enquanto espera
  presença.

## Comandos CTAP2

- `authenticatorMakeCredential` (`0x01`) cria credenciais não residentes por
  padrão ou residentes quando `options.rk` é true, usando atestação
  self-attestation packed (`alg = -7`).
- `authenticatorGetAssertion` (`0x02`) resolve credenciais por `allowList`
  (primeiro slot residente, depois verificação não residente) ou, sem
  `allowList`, procura credenciais residentes para o `rpId`.
- `authenticatorGetInfo` (`0x04`) informa versão `FIDO_2_0` (U2F não é
  anunciado), AAGUID, options `rk`/`up`/`clientPin`, `maxMsgSize` 1200 e
  `pinUvAuthProtocols` `[1]`.
- `authenticatorClientPIN` (`0x06`) implementa apenas o protocolo 1:
  `getRetries`, `getKeyAgreement`, `setPIN`, `changePIN`, `getPINToken`.
  O segredo compartilhado é `SHA-256(Z)`, onde `Z` é a coordenada x do ECDH
  P-256; os mesmos 32 bytes são usados como `pinAesKey` e `pinHmacKey`.
- `authenticatorReset` (`0x07`) é permitido apenas até 10 segundos após o boot
  e exige presença; formata a região flash KV e regenera master key/AAGUID.
- `authenticatorGetNextAssertion` (`0x08`) continua a enumeração de credenciais
  residentes iniciada pelo GetAssertion quando `numberOfCredentials > 1`. O
  cursor é de curta duração e é limpo por qualquer outro comando CTAP2.

Quando `clientPin` está ativo, MakeCredential e GetAssertion exigem
`pinUvAuthProtocol = 1` e `pinUvAuthParam = LEFT(HMAC-SHA-256(pinUvAuthToken,
clientDataHash), 16)`, e definem o flag UV (`0x04`) no authenticator data.

## Credenciais

### Não residentes

Layout do credential ID (97 bytes):

```
versão 0x01 | rpIdHash[32] | nonce[32] | HMAC-SHA256(master_key, version||rpIdHash||nonce)[32]
```

A chave privada P-256 é derivada de
`HMAC-SHA256(master_key, "cred" || rpIdHash || nonce)` (com sufixo uint32 LE
de contador se o micro-ecc rejeitar o escalar). O registro não grava no flash.

### Residentes (Passkeys)

Oito slots de flash `rk_0`..`rk_7` guardam cada um um registro de 247 bytes:

```
rpIdHash[32] | credId[32] | userIdLen(1)+userId[<=32] |
userNameLen(1)+userName[<=16] | displayNameLen(1)+displayName[<=16] |
publicKey[64] | encPrivSeed[32] | iv[16] | signCount(uint32 LE)
```

A seed privada de 32 bytes é cifrada com AES-256-CBC usando
`HMAC-SHA256(master_key, "rk-wrap")[0..31]` e um IV aleatório por slot. Cada
credencial residente tem seu próprio contador de assinaturas; asserções não
residentes avançam o `sign_count` global.

## Mapa de memória e flash

- **Sem heap**: todos os buffers de protocolo são arrays estáticos ou de
  pilha. Testes host podem usar libc; o firmware em `src/` não chama
  `malloc`/`free`/`new`/`delete`.
- **RAM**: buffers HID do TinyUSB mais buffers estáticos de RX/CBOR do CTAPHID
  (`2 × 1200` bytes), fila de TX (`24 × 64` bytes), tabela de canais, helpers
  de slots residentes e estado da chave/token do PIN. A pilha do firmware é de
  2 KiB.
- **Persistência em flash**: os últimos 64 KiB da SPI flash, começando em
  `PICO_FLASH_SIZE_BYTES - 0x10000` (para uma imagem Pico de 2 MiB, `0x1F0000`):

```
base + 0x0000  página de superbloco (magic, version, generation, CRC32)
base + 0x0100  log append-only de registros protegidos por CRC32
               (até base + 0xFFFF, gerenciado por flash_kv)
```

O `flash_kv` escreve páginas completas de 256 bytes, pula padding `0xff`
apagado entre páginas, compacta quando o espaço acaba e executa erase/program
com interrupções desabilitadas em código residente em SRAM. Chaves duráveis
incluem `master_key`, `aaguid`, `sign_count`, `pin_hash`, `pin_retries` e
`rk_N`.

## Fora de escopo

Sem Secure Element/OTP, sem transportes CDC/MSC, sem tratamento de comandos
U2F/CTAP1 e sem alocação dinâmica ou APIs TLS/heap do MbedTLS.
