# Notas de segurança

Este firmware é um autenticador FIDO2 de desenvolvimento/hobby, não um produto
de segurança certificado. **Use por sua conta e risco**: é fornecido "como
está", sem garantia de segurança, confiabilidade ou adequação a um propósito
específico. Entenda os limites abaixo antes de confiar nele.

## Limite de confiança de hardware

- **Não há Secure Element nem OTP**. O RP2040 executa o firmware a partir de
  flash SPI externa; a master key, o AAGUID, o hash do PIN, as credenciais
  residentes e os contadores ficam armazenados nessa mesma flash.
- Qualquer pessoa com acesso físico à placa pode extrair ou modificar a flash,
  conectar um probe de debug ou executar firmware próprio. Não há secure boot,
  cadeia de certificados de atestação ou resistência a tamper.
- O VID/PID USB padrão é `0x1209`/`0x0001` (compatível com pid.codes); ele
  identifica o dispositivo apenas como `fdrp2040 FIDO2 Key`.

## Atestação

- MakeCredential usa **self-attestation packed**: a chave da credencial assina
  `authenticatorData || clientDataHash` (`alg = -7`, sem `x5c`). Relying parties
  não conseguem provar um modelo específico de dispositivo; trate como ausência
  de atestação.
- Apenas ES256 (`-7`) é oferecido; outros algoritmos retornam
  `CTAP2_ERR_UNSUPPORTED_ALGORITHM`.

## Presença do usuário e reset

- A presença do usuário é o botão BOOTSEL lido via QSPI CS em código residente
  em SRAM com debounce ≥20 ms, ou um GPIO ativo-baixo opcional selecionado por
  `FDRP2040_UP_GPIO`. O LED onboard pisca enquanto espera presença e no WINK.
- `authenticatorReset` é permitido apenas até 10 segundos após o boot
  (`up_millis_since_boot() <= 10000`) e exige gesto de presença. Ele formata a
  região flash KV, regenera master key e AAGUID, limpa estado de PIN e slots
  residentes, e zera `sign_count`. Segurar BOOTSEL ao conectar entra no
  bootloader do RP2040, não executa o reset.
- Presença apenas prova que alguém apertou o botão; não protege contra um host
  que já controla a conexão USB.

## Persistência e desgaste de flash

- Região gerenciada: últimos 64 KiB da SPI flash (`PICO_FLASH_SIZE_BYTES -
  0x10000`), com superbloco de 256 bytes e log append-only de registros
  protegidos por CRC32. Páginas completas são programadas e a compactação
  reescreve registros vivos. Erase e program rodam com interrupções desabilitadas
  a partir de SRAM (`__not_in_flash_func`), e a XIP não executa nessa mesma flash
  enquanto ela é programada.
- O scanner do log pula padding `0xff` apagado entre páginas, então registros
  continuam legíveis após descargas parciais de página e reboots.
- Credenciais não residentes são derivadas deterministicamente da `master_key`
  e não são armazenadas; o registro não grava no flash.
- Seeds privadas residentes são cifradas com AES-256-CBC usando
  `HMAC-SHA256(master_key, "rk-wrap")[0..31]` e um IV aleatório por slot. Isso
  protege as seeds de inspeção casual da flash, mas não de um atacante que
  extraia a `master_key`, armazenada na mesma região.
- O PIN é armazenado como `LEFT(SHA-256(PIN), 16)` em `pin_hash`; nenhum salt é
  aplicado, conforme o protocolo 1 do ClientPIN. O estado de retries fica em
  `pin_retries`.
- O autoteste de boot grava/lê/apaga um registro `selftest` aleatório e pisca
  duas vezes no sucesso (ou pisca lentamente para sempre na falha) antes de
  iniciar o USB.

## PIN e fronteiras criptográficas

- ClientPIN usa apenas o protocolo 1: acordo de chaves P-256 efêmero, segredo
  compartilhado `SHA-256(Z)`, AES-256-CBC com IV zero e HMAC-SHA-256 truncado
  para 16 bytes no `pinUvAuthParam`. Não há protocolo 2 de PIN.
- O `pinUvAuthToken` tem 32 bytes aleatórios retidos em RAM; é invalidado por
  um novo getPINToken, setPIN, changePIN ou reset. O par de chaves de acordo é
  regenerado a cada boot.
- Tentativas de PIN são limitadas a 8 falhas e bloqueiam novas operações de PIN
  até o reset. changePIN bem-sucedido restaura o contador para 8.
- O MbedTLS é usado somente para SHA-256, HMAC-SHA-256 e AES-256-CBC. Não são
  usados TLS, X.509 ou APIs heap do MbedTLS. O QCBOR roda com buffers estáticos
  fornecidos pelo chamador; o micro-ecc fornece ECDSA/ECDH P-256. A saída do
  CSPRNG vem de `pico/rand.h` (ROSC).
- Não há alocação dinâmica (`malloc`/`calloc`/`realloc`/`free`/`new`/`delete`)
  no firmware em `src/`.

## Não implementado / limites conhecidos

- U2F/CTAP1 não é implementado; `CTAPHID_MSG` sempre retorna ISO7816 `0x6D00`.
- Sem gerenciamento de credenciais CTAP 2.1, large blobs, UV biométrico,
  comandos de configuração ou extensões como `hmac-secret`.
- Slots residentes são fixos em 8; metadados do usuário são truncados (user id
  32 bytes, nome/display name 16 bytes cada) e contadores de assinatura são
  uint32.
- O desgaste da flash é limitado pelo log append/compactação do KV, não por um
  FTL ou sistema de arquivos dedicado; evite loops desnecessários de
  registro/reset.
