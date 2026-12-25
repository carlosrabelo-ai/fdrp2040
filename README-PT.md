# fdrp2040

Firmware autenticador FIDO2/CTAP2 para o Raspberry Pi RP2040.

## Destaques

- FIDO2/CTAP2 sobre USB HID no RP2040 com enquadramento CTAPHID (INIT, PING, WINK, CANCEL, keep-alive)
- `authenticatorGetInfo`, `MakeCredential` não residente e `GetAssertion` sobre `CTAPHID_CBOR`
- Derivação determinística de credenciais não residentes com atestação packed (ECDSA P-256)
- Acordo de chaves ClientPIN protocolo 1 e estado de `setPIN` persistido
- Firmware sem heap, TinyUSB somente HID em produção
- Build Pico SDK CMake com orquestrador Make, testes host Catch2 e empacotamento Debian do helper de flash

## Pré-requisitos

- Raspberry Pi Pico SDK (`PICO_SDK_PATH`), ou deixe o `make setup` baixar todas as dependências externas locais (Pico SDK, QCBOR, micro-ecc, Catch2) em caminhos ignorados pelo git
- Toolchain Arm embarcada (`arm-none-eabi-gcc`)
- CMake 3.13+
- Opcional: ferramentas `libfido2` (`fido2-token`, `fido2-cred`, `fido2-assert`), `clang-format`, `cppcheck`, `dpkg-deb`

## Instalação

```bash
make setup            # baixa/obtém dependências locais (todas ignoradas pelo git)
make build            # ou exporte PICO_SDK_PATH=/caminho/para/pico-sdk antes
make install          # helper de flash → ~/.local/bin/fdrp2040; UF2 → ~/.local/share/fdrp2040
# helper + UF2 em todo o sistema:
make package && sudo dpkg -i dist/fdrp2040_*.deb
```

Grave o UF2 na placa em modo BOOTSEL (veja `demos/usb_enum.md`).

## Uso

```bash
make build
make flash UF2_MOUNT=/media/$USER/RPI-RP2   # ou: fdrp2040 /media/$USER/RPI-RP2
lsusb -d 1209:0001
fido2-token -L
fido2-token -I <dev>                         # GetInfo
```

Veja `demos/milestone3_ctap2.md` para os fluxos `fido2-cred` / `fido2-assert` e `demos/ctaphid_ping.sh` para os testes brutos de CTAPHID INIT+PING.

## Configuração

Variáveis CMake:

- `FDRP2040_USB_VID` (padrão `0x1209`)
- `FDRP2040_USB_PID` (padrão `0x0001`)
- `FDRP2040_UP_GPIO` (padrão `-1` = BOOTSEL; valor não negativo seleciona um GPIO)
- `PICO_BOARD` (padrão `pico`)

## Estrutura do Projeto

```
Makefile                 # orquestrador na raiz
fdrp2040/                # componente (fontes do firmware + testes host)
.make/                   # scripts de build/test/install/package
CMakeLists.txt           # alvo Pico SDK
bin/                     # UF2/ELF, helper de flash, testes host
demos/                   # notas de verificação em hardware
specs/                   # especificações arquiteturais
third_party/             # dependências externas locais (ignoradas pelo git): QCBOR, micro-ecc, Pico SDK
```

## Desenvolvimento

```bash
make setup             # obtém dependências locais (Catch2, QCBOR, micro-ecc, Pico SDK)
make build             # UF2/ELF Pico SDK + helper de flash
make test              # testes host Catch2
make quality           # fmt, lint, test, build do firmware
make check             # passagem de sintaxe host (fontes portáveis)
make install           # instala helper de flash + UF2 em ~/.local
make uninstall         # remove helper de flash + UF2 instalados
make package           # gera .deb em dist/
make deb               # alias de package
make clean             # remove artefatos build/dist/bin
```

## Licença

MIT — veja [LICENSE](LICENSE).
