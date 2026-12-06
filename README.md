# CHESTER-X9 – ovládání výstupu přes LoRaWAN

Firmware pro CHESTER s rozšiřujícím modulem **CHESTER-X9 ve slotu A**.
Ovládá **výstup 1** příkazy přijatými v LoRaWAN downlinku: zapnout, vypnout
a impuls s nastavitelnou dobou trvání.

Postaveno na [CHESTER SDK](https://github.com/hardwario/chester-sdk) **v4.0.1**
(verze je připnutá v `west.yml`).

## Downlink příkazy

Payload downlinku je **prostý ASCII text** (na libovolném portu). Na velikosti
písmen nezáleží.

| Příkaz | Význam |
| --- | --- |
| `on` | zapne výstup (zůstane zapnutý) |
| `off` | vypne výstup |
| `pulse <doba>` | zapne výstup a po uplynutí doby jej vypne |

Doba impulsu je celé číslo s volitelnou jednotkou `ms`, `s`, `m`, `h`.
**Bez jednotky se rozumí milisekundy.** Mezi `pulse` a dobou může být mezera,
`:` nebo `=`. Povolený rozsah je 1 ms až 24 h (`CONFIG_APP_PULSE_MAX_DURATION`).

Síťové servery obvykle chtějí payload v hex nebo base64:

| Text | Hex | Base64 |
| --- | --- | --- |
| `on` | `6F6E` | `b24=` |
| `off` | `6F6666` | `b2Zm` |
| `pulse 500` (500 ms) | `70756C736520353030` | `cHVsc2UgNTAw` |
| `pulse 5s` | `70756C7365203573` | `cHVsc2UgNXM=` |
| `pulse 2m` | `70756C736520326D` | `cHVsc2UgMm0=` |
| `pulse 1h` | `70756C7365203168` | `cHVsc2UgMWg=` |

Chování:

- Nový příkaz vždy ruší běžící impuls (`on` během impulsu = výstup zůstane
  zapnutý, `pulse` = impuls začne znovu s novou dobou).
- Po restartu zařízení je výstup vypnutý.
- Neplatný příkaz se neprovede a zařízení pošle stav s důvodem 4.

### Zpoždění příkazu (třída A / C)

Ve výchozí **třídě A** může síť doručit downlink jen těsně po uplinku zařízení.
Příkaz se tedy provede až po nejbližším stavovém uplinku – nejpozději za
`CONFIG_APP_REPORT_INTERVAL` (výchozí 600 s). Pro okamžitou odezvu přepněte
zařízení do **třídy C** (`lrw config class c`, vyžaduje trvalé napájení a
třídu C nastavenou i na síťovém serveru).

## Stavový uplink

Zařízení posílá 6 bajtů po startu, periodicky, po každém příkazu a po
skončení impulsu:

| Bajt | Význam |
| --- | --- |
| 0 | důvod: 0 = start, 1 = periodicky, 2 = příkaz proveden, 3 = impuls skončil, 4 = neplatný příkaz |
| 1 | stav výstupu: 0 = vypnuto, 1 = zapnuto |
| 2–5 | zbývající doba impulsu v ms (uint32, big endian; 0 = impuls neběží) |

Příklad: `02 01 00 00 13 88` = příkaz proveden, výstup zapnutý, zbývá 5000 ms.

## Sestavení

Workspace (o úroveň výš) je připravený příkazy:

```bash
west init -l chester-x9-lrw
west update
west packages pip --install
west sdk install --toolchains arm-zephyr-eabi
```

Na tomto počítači je vše nainstalováno ve složce `hwario` (Python prostředí
`.venv`, toolchain `toolchain/zephyr-sdk-1.0.1`). Sestavení z `hwario`:

```bash
source .venv/bin/activate
export ZEPHYR_SDK_INSTALL_DIR=$PWD/toolchain/zephyr-sdk-1.0.1
west build -b chester chester-x9-lrw -d chester-x9-lrw/build
```

Výsledek: `build/merged_chester_nrf52840.hex` (bootloader MCUboot + aplikace)
a `build/chester-x9-lrw/zephyr/zephyr.signed.bin` (aplikace pro aktualizaci přes
Bluetooth). Nahrání přes J-Link:

```bash
west flash -d chester-x9-lrw/build
```

Pozor: pokud je v externí paměti zařízení (druhý slot bootloaderu) starší
firmware označený k instalaci, MCUboot ho po prvním nahrání přes J-Link jednou
nabootuje místo této aplikace. Stačí zařízení restartovat – bootloader vrátí
tuto aplikaci zpět a dál už ji nemění.

## Bluetooth

Firmware vysílá přes Bluetooth pod jménem `CHESTER` a lze se k němu připojit
aplikací HARDWARIO Manager (shell a aktualizace firmwaru). Párovací kód je
uložený v zařízení z výroby; vypíše ho příkaz `info show` (položka
`ble passkey`), případně jde nastavit vlastní příkazem `ble config passkey`.

## Nastavení zařízení

Přes shell (HARDWARIO Manager / RTT konzole):

```
lrw config deveui <16 hex>
lrw config joineui <16 hex>
lrw config appkey <32 hex>
lrw config band eu868
lrw config class a
config save
```

Místní test výstupu bez sítě (stejný parser jako downlink):

```
output              # vypíše stav
output on
output off
output pulse 5s
```

## Struktura

| Soubor | Obsah |
| --- | --- |
| `src/main.c` | LoRaWAN (join, příjem downlinku, stavový uplink) |
| `src/app_command.c` | parser textových příkazů |
| `src/app_output.c` | ovládání výstupu 1 na X9 a časování impulsu |
| `src/app_shell.c` | shell příkaz `output` |

## Poznámka k firmwaru modemu

Ovladač `ctr_lrw_v2` v SDK končí nastavení modemu příkazem `AT$ASYNC=0`.
Starší firmware LoRaWAN modemu tento příkaz nezná (`+ERR=-1`) a nastavení by
selhalo. `src/app_lrw_compat.c` proto funkci ovladače obaluje při linkování
(`--wrap`, viz `CMakeLists.txt`) a neznámý příkaz toleruje – zdrojáky SDK
zůstávají beze změny.
