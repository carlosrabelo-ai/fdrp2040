# fdrp2040

Firmware autenticador FIDO2/CTAP2 para o Raspberry Pi RP2040.

## Destaques

- FIDO2/CTAP2 e U2F/CTAP1 sobre USB HID no RP2040
- Build Pico SDK CMake com orquestrador Make
- Firmware sem heap, TinyUSB só HID em produção
- Testes host Catch2 e empacotamento Debian do helper de flash

## Pré-requisitos

- Raspberry Pi Pico SDK (`PICO_SDK_PATH`)
- Toolchain Arm embarcada (`arm-none-eabi-gcc`)
- CMake 3.13+
- Opcional: ferramentas `libfido2` (`fido2-token`), `clang-format`, `cppcheck`, `dpkg-deb`

## Instalação

```bash
export PICO_SDK_PATH=/path/to/pico-sdk
make build
make install          # helper de flash → ~/.local/bin/fdrp2040
# helper + UF2 em todo o sistema:
make package && sudo dpkg -i dist/fdrp2040_*.deb
```

Grave o UF2 na placa em modo BOOTSEL (veja `demos/usb_enum.md`).

## Uso

```bash
make build
fdrp2040 /media/$USER/RPI-RP2    # copia o UF2 para o mount BOOTSEL
lsusb -d 1209:0001
fido2-token -L                   # lista o dispositivo (GetInfo vem depois)
```

## Configuração

Variáveis CMake:

- `FDRP2040_USB_VID` (padrão `0x1209`)
- `FDRP2040_USB_PID` (padrão `0x0001`)
- `PICO_BOARD` (padrão `pico`)

## Estrutura do Projeto

```
Makefile                 # orquestrador na raiz
fdrp2040/                # componente (fontes do firmware + testes host)
.make/                   # scripts de build/test/package
CMakeLists.txt           # alvo Pico SDK
bin/                     # UF2/ELF, helper de flash, testes host
demos/                   # notas de verificação em hardware
specs/                   # especificações arquiteturais
```

## Development

```bash
make setup             # baixa o header Catch2
make build             # UF2/ELF Pico SDK + helper de flash
make test              # testes host Catch2
make quality           # fmt, lint, test, build do firmware
make check             # passagem de sintaxe no host
make install           # instala o helper em ~/.local/bin
make uninstall         # remove o helper
make package           # gera .deb em dist/
make deb               # alias de package
make clean             # remove artefatos build/dist/bin
```

## Licença

MIT — veja [LICENSE](LICENSE).
