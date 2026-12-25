# Suporte CTAP

O firmware implementa FIDO2/CTAP2 (`FIDO_2_0`) sobre CTAPHID USB HID.
U2F/CTAP1 não é implementado. Esta página lista comandos e limites suportados;
as especificações numeradas em `specs/` são normativas.

## Comandos CTAPHID (relatórios HID IN/OUT de 64 bytes)

| Comando | Código | Suporte | Notas |
| --- | --- | --- | --- |
| `CTAPHID_PING` | `0x01` | Suportado | Ecoa o payload completo, fragmentado entre INIT/CONT |
| `CTAPHID_MSG` | `0x03` | Não implementado | Retorna ISO7816 `0x6D00` (INS não suportado) |
| `CTAPHID_INIT` | `0x06` | Suportado | Aloca um CID e retorna protocolo/versão/capacidades |
| `CTAPHID_WINK` | `0x08` | Suportado | Pisca o LED (250 ms), resposta de sucesso vazia |
| `CTAPHID_CBOR` | `0x10` | Suportado | Remonta e despacha mensagens CBOR do CTAP2 |
| `CTAPHID_CANCEL` | `0x11` | Suportado | Resposta de sucesso vazia quando ocioso |
| `CTAPHID_KEEPALIVE` | `0x3B` | Enviado pelo dispositivo | A cada 100 ms enquanto armado: `0x01` processando, `0x02` presença necessária |

- Capacidade de payload INIT: 57 bytes; conteúdo CONT: 59 bytes.
- Tamanho máximo de mensagem remontada: `maxMsgSize = 1200` bytes.
- Tabela de canais: 8 canais; uma tabela cheia recicla o canal ocioso menos
  recentemente usado (preservando canais em montagem ou com keep-alive armado);
  caso contrário retorna `CTAPHID_ERR_CHANNEL_BUSY` (`0x06`).
- A resposta do INIT anuncia WINK (`0x01`) e CBOR (`0x04`), ou seja `0x05`.

## Comandos CTAP2

| Comando | Código | Suporte | Notas |
| --- | --- | --- | --- |
| `authenticatorMakeCredential` | `0x01` | Suportado | ES256 (`-7`), self-attestation packed, não residente e `rk=true` |
| `authenticatorGetAssertion` | `0x02` | Suportado | `allowList` (residente ou não residente) ou busca residente por `rpId` |
| `authenticatorGetInfo` | `0x04` | Suportado | Veja options abaixo |
| `authenticatorClientPIN` | `0x06` | Suportado | Apenas protocolo 1; veja subcomandos abaixo |
| `authenticatorReset` | `0x07` | Suportado | Exige boot ≤ 10 s e presença do usuário |
| `authenticatorGetNextAssertion` | `0x08` | Suportado | Continua enumeração após `numberOfCredentials > 1` |

### Resposta do `authenticatorGetInfo`

| Campo | Valor |
| --- | --- |
| `versions` (`0x01`) | `FIDO_2_0` (U2F não é anunciado) |
| `aaguid` (`0x03`) | 16 bytes do flash |
| `options` (`0x04`) | `rk: true`, `up: true`, `clientPin: <estado>` |
| `maxMsgSize` (`0x05`) | `1200` |
| `pinUvAuthProtocols` (`0x06`) | `[1]` |

### Subcomandos ClientPIN (protocolo 1)

| Subcomando | Código | Comportamento |
| --- | --- | --- |
| `getRetries` | `0x01` | `{0x03: pinRetries}` (informa 8 quando não há PIN definido) |
| `getKeyAgreement` | `0x02` | COSE_Key da chave pública efêmera P-256 de acordo de chaves |
| `setPIN` | `0x03` | Guarda `LEFT(SHA-256(PIN), 16)`, define retries como 8 |
| `changePIN` | `0x04` | Verifica o hash cifrado do PIN antigo e atualiza o PIN |
| `getPINToken` | `0x05` | Retorna `{0x02: pinUvAuthToken de 32 bytes cifrado}` |

Limites e regras:

- Acordo de chaves: ECDH P-256; segredo compartilhado `SHA-256(Z)` (KDF do
  protocolo 1); AES-256-CBC com IV zero; HMAC-SHA-256 truncado para 16 bytes.
- Tamanho do PIN: 4..63 bytes; `pinRetries` começa em 8 após setPIN/changePIN.
- PIN errado decrementa `pinRetries`; em 0 novas operações de PIN retornam
  `CTAP2_ERR_PIN_BLOCKED` (`0x32`) até o reset. changePIN bem-sucedido restaura 8.
- `getPINToken` retorna um token novo e invalida o anterior; setPIN/changePIN
  também invalidam o token retido.
- Quando `clientPin` está ativo, MakeCredential e GetAssertion exigem
  `pinUvAuthProtocol = 1` e `pinUvAuthParam =
  LEFT(HMAC-SHA-256(pinUvAuthToken, clientDataHash), 16)`. Campos ausentes
  retornam `CTAP2_ERR_PIN_REQUIRED` (`0x36`); protocolo/token/HMAC inválido
  retorna `CTAP2_ERR_PIN_AUTH_INVALID` (`0x33`); retries bloqueados retornam
  `CTAP2_ERR_PIN_BLOCKED` (`0x32`).

## Limites de credenciais

- Credential ID não residente: 97 bytes (versão, `rpIdHash`, nonce, tag HMAC).
- Credential ID residente: 32 bytes.
- Slots residentes: 8 (`rk_0`..`rk_7`); armazenamento cheio retorna
  `CTAP2_ERR_KEY_STORE_FULL` (`0x28`).
- Limites de metadados do usuário em residentes: user id 32 bytes, nome 16
  bytes, display name 16 bytes (truncados no registro).
- Contadores de assinatura são uint32; guardas de overflow/underflow rejeitam
  novos incrementos.

## `authenticatorReset`

- Permitido apenas quando `up_millis_since_boot() <= 10000` (janela de 10 s).
- Exige presença do usuário (BOOTSEL) enquanto o keep-alive `0x02` está armado.
  Ausência de presença ou janela expirada retorna `CTAP2_ERR_NOT_ALLOWED`
  (`0x30`).
- Apaga a região flash KV gerenciada de 64 KiB, gera nova master key e AAGUID,
  limpa estado de PIN e todos os slots `rk_*`, e zera `sign_count`.

## Status de erro usados

| Status | Código | Significado |
| --- | --- | --- |
| `CTAP2_OK` | `0x00` | Sucesso |
| `CTAP1_ERR_INVALID_COMMAND` | `0x01` | Comando desconhecido/não suportado ou falha interna |
| `CTAP2_ERR_INVALID_CBOR` | `0x12` | CBOR malformado |
| `CTAP2_ERR_MISSING_PARAMETER` | `0x14` | Campo obrigatório ausente/inválido |
| `CTAP2_ERR_UNSUPPORTED_ALGORITHM` | `0x26` | ES256 não oferecido |
| `CTAP2_ERR_KEY_STORE_FULL` | `0x28` | Sem slot residente livre |
| `CTAP2_ERR_NO_CREDENTIALS` | `0x2E` | Nenhuma credencial correspondente |
| `CTAP2_ERR_USER_ACTION_TIMEOUT` | `0x2F` | Tempo esgotado aguardando presença |
| `CTAP2_ERR_NOT_ALLOWED` | `0x30` | Operação não permitida (ex.: janela de reset) |
| `CTAP2_ERR_PIN_INVALID` | `0x31` | PIN errado |
| `CTAP2_ERR_PIN_BLOCKED` | `0x32` | Retries de PIN esgotados |
| `CTAP2_ERR_PIN_AUTH_INVALID` | `0x33` | Autenticação/token de PIN inválido |
| `CTAP2_ERR_PIN_REQUIRED` | `0x36` | Autenticação por PIN necessária |

## Fora de escopo

Gerenciamento de credenciais CTAP 2.1, large blobs, biometria, comandos de
configuração, protocolo 2 de PIN, `hmac-secret`/extensões e U2F/CTAP1 não são
implementados. `fido2-token -L -r`, `-I -c` e `-D` exigem gerenciamento de
credenciais e devem falhar; use asserções para exercitar credenciais residentes
(veja `demos/conformance.md`).
