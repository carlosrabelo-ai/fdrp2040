# Build

## Pré-requisitos

- Raspberry Pi Pico SDK com submódulos MbedTLS e TinyUSB (`PICO_SDK_PATH`), ou
  deixe o `make setup` baixar uma cópia local (veja abaixo)
- Arm GNU Toolchain (`arm-none-eabi-gcc`, newlib,
  `libstdc++-arm-none-eabi-newlib`)
- CMake 3.13+
- Opcional: ferramentas `libfido2` (`fido2-token`, `fido2-cred`,
  `fido2-assert`), `clang-format`, `cppcheck`

## Dependências locais (`make setup`)

O repositório não versiona fontes de terceiros. O `make setup` popula caminhos
locais do projeto, ignorados pelo git:

| Caminho | Fonte fixada |
| --- | --- |
| `third_party/qcbor/` | QCBOR `v1.7.1` |
| `third_party/micro-ecc/` | commit `13d27b5c093ff99246b87bad0b4e496afcd5fa41` do micro-ecc |
| `third_party/pico-sdk/` | Pico SDK `2.1.1` com submódulos (TinyUSB, MbedTLS) |
| `fdrp2040/lib/catch.hpp` | header único Catch2 `v2.13.10` |
| `pico_sdk_import.cmake` | copiado do Pico SDK local |

O `make setup` é idempotente. É possível sobrescrever as refs com `QCBOR_TAG`,
`MICRO_ECC_COMMIT` ou `PICO_SDK_TAG`. Se `PICO_SDK_PATH` já apontar para um SDK
válido, o setup o reutiliza e não clona uma cópia local.

## Build e gravação

```bash
make setup
make build
make flash UF2_MOUNT=/media/$USER/RPI-RP2
```

O `make build` configura um build CMake fora da árvore em `build/` e gera
`build/fdrp2040.elf` e `build/fdrp2040.uf2`. Cópias vão para `bin/`, que também
recebe o script helper de flash `bin/fdrp2040`.

Para gravar manualmente, segure BOOTSEL ao conectar o USB e copie o UF2:

```bash
cp bin/fdrp2040.uf2 /media/$USER/RPI-RP2/
```

A placa reinicia automaticamente. Confirme a enumeração com `lsusb -d
1209:0001` e `fido2-token -L`; `fido2-token -I <dev>` deve mostrar
`caps: 0x05`, versão `FIDO_2_0` e um AAGUID de 16 bytes.

## Alvos do Make

| Alvo | Propósito |
| --- | --- |
| `make setup` | Obtém dependências locais |
| `make build` | Configura e compila o firmware (`CMAKE_BUILD_TYPE=Release`) |
| `make flash` | Copia o UF2 para `UF2_MOUNT` (ou executa o helper local) |
| `make run` | Executa o helper de flash com caminho de mount opcional |
| `make test` | Compila e executa os testes host Catch2 |
| `make check` | Passagem de sintaxe host nos fontes portáveis do firmware |
| `make lint` | Executa `cppcheck` quando instalado (falha em achados) |
| `make fmt` | Formata fontes com `clang-format` quando instalado |
| `make quality` | `fmt` → `lint` → `test` → build do firmware |
| `make clean` | Remove `build/` e artefatos de `bin/` |

Não há instalador global de binário nem pacote `.deb`; compile, grave e execute
a partir do checkout.

## Regra udev

No Linux, o acesso sem root ao dispositivo HID (`fido2-token`, navegadores e
outros clientes FIDO2) requer uma regra udev para VID:PID `1209:0001`. Crie-a
manualmente:

```bash
sudo tee /etc/udev/rules.d/70-fdrp2040.rules >/dev/null <<'EOF'
KERNEL=="hidraw*", SUBSYSTEM=="hidraw", ATTRS{idVendor}=="1209", ATTRS{idProduct}=="0001", MODE="0660", GROUP="plugdev", TAG+="uaccess"
EOF
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=hidraw
```

A regra libera acesso pelo grupo `plugdev` e por ACLs `uaccess`. Depois
desconecte/reconecte a placa e reinicie o navegador. Se sua sessão não usar ACLs
`uaccess`, adicione seu usuário ao grupo `plugdev` e faça logout/login:

```bash
sudo usermod -aG plugdev "$USER"
```

Confira as permissões resultantes com `ls -l /dev/hidraw*` ou:

```bash
udevadm info --query=property --name=/dev/hidrawN | grep -E 'TAGS|DEVPATH'
```

As regras também podem ficar em `/run/udev/rules.d` ou `/usr/lib/udev/rules.d`;
o Debian lê `/etc/udev/rules.d` primeiro, então um arquivo nesse diretório
sobrescreve regras com o mesmo nome nos outros diretórios.

## Configuração CMake

O alvo do firmware está declarado no `CMakeLists.txt` raiz. Variáveis de cache
úteis:

| Variável | Padrão | Significado |
| --- | --- | --- |
| `FDRP2040_USB_VID` | `0x1209` | USB vendor ID |
| `FDRP2040_USB_PID` | `0x0001` | USB product ID |
| `FDRP2040_UP_GPIO` | `-1` | GPIO de presença (`-1` = BOOTSEL) |
| `PICO_BOARD` | `pico` | Definição de placa do Pico SDK |
| `CMAKE_BUILD_TYPE` | `Release` | Tipo de build CMake |

Para mudar uma variável de cache pela linha de comando, configure uma vez e
depois compile (os valores persistem em `build/CMakeCache.txt`):

```bash
cmake -S . -B build \
  -DPICO_SDK_PATH="$PICO_SDK_PATH" \
  -DFDRP2040_USB_VID=0x1209 \
  -DFDRP2040_USB_PID=0x0002 \
  -DFDRP2040_UP_GPIO=15 \
  -DPICO_BOARD=pico
make build
```

O Pico SDK pode compilar o `picotool` a partir do fonte na primeira
configuração se não houver um `picotool` compatível no sistema; esse aviso não
afeta o alvo do firmware. CDC e MSC ficam desabilitados na configuração de
produção do TinyUSB; não os habilite para este firmware.

## Testes host e quality

`make test` compila os módulos portáveis do firmware mais as fontes do MbedTLS
do Pico SDK local e executa o Catch2 em `bin/fdrp2040-tests`. Não exige
hardware USB nem `fido2-token`. O `make quality` executa formatação e lint
quando as ferramentas estão instaladas, depois testes e o build release do
firmware.
