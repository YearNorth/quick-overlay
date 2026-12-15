# QuickOverlay · compatibilità / compatibility

Versione / version 1.2.2 · 15 dicembre 2026

OBS di riferimento / reference OBS: **33.0.1**.

Livelli di prova / test levels: **provato su hardware** (macchina vera, prodotto usato in OBS) · **provato in emulazione** (macchina virtuale o emulazione) · **verifica statica** (pacchetto controllato senza avviarlo) · **non provato**. / **tried on hardware** (real machine, product used in OBS) · **tried in emulation** (virtual machine or emulation) · **static check** (package checked without running it) · **not tried**.

## Sistemi / Systems

| Sistema / System | Pacchetto / Package | Prova / Tested | Note / Notes |
| --- | --- | --- | --- |
| macOS 13+ Apple Silicon, OBS 33.0.1 arm64 | `QuickOverlay-1.2.2-macOS-arm64.zip` | **provato su hardware** / **tried on hardware** | Provato in OBS sul Mac di sviluppo; test del modello superati. / Tried in OBS on the development Mac; model tests pass. |
| Windows 10/11 x64, OBS 33.0.1 x64 | `QuickOverlay-1.2.2-Windows-x64.zip` | **verifica statica** / **static check** | La 1.2.2 non è ancora provata su un PC; le versioni precedenti sono state provate dall'autore su un PC Windows x64 con OBS 33.0.1, nessun problema (dicembre 2026). / 1.2.2 is not tried on a PC yet; earlier versions were tried by the author on a Windows x64 PC with OBS 33.0.1, no problems (December 2026). DLL verificata con `check-windows-dll.sh`. / DLL checked with `check-windows-dll.sh`. |
| Windows ARM, OBS 33.0.1 ARM64 nativo / native | `QuickOverlay-1.2.2-Windows-arm64.zip` | **verifica statica** / **static check** | `check-windows-dll.sh`: architettura, entry point, versione, funzioni importate presenti nelle DLL di OBS 33.0.1. / architecture, entry point, version, imported functions present in OBS 33.0.1's DLLs. |
| Mac Intel, Linux | — | — | Nessun pacchetto. / No package. |

## Funzioni provate a parte / Features tried separately

| Funzione / Feature | macOS | Windows x64 | Windows ARM64 |
| --- | --- | --- | --- |
| Comandi da remoto / Remote commands (obs-websocket 5.7.6) | **provato su hardware** / **tried on hardware**: `scripts/remote-test.mjs`, 34 controlli / 34 checks | **non provato** / **not tried** | **non provato** / **not tried** |
| Tema nelle proprietà della sorgente / Theme in the source's properties | **provato su hardware** / **tried on hardware**: 4 dicembre 2026 / 4 December 2026 | **non provato** / **not tried** | **non provato** / **not tried** |
| Nuova collezione di scene con la scaletta predefinita / New scene collection with the default rundown | **provato su hardware** / **tried on hardware**: 15 dicembre 2026 / 15 December 2026 | **non provato** / **not tried** | **non provato** / **not tried** |

## Limiti / Limits

- Il target macOS 13 non è un collaudo di ogni versione dalla 13 in poi. / The macOS 13 target is not a test of every version from 13 on.
- Con un OBS diverso da quello di riferimento il plugin può non caricarsi: ABI e versione di Qt possono cambiare. / With an OBS other than the reference one the plugin may not load: ABI and Qt version can change.
- Firma: Mac ad hoc, non notarizzato; Windows senza Authenticode. / Signature: Mac ad hoc, not notarized; Windows without Authenticode.

## Test automatici / Automated tests

`ctest --test-dir build-release-mac`: modello e temi predefiniti, CSV, regole del canale (TAKE, Continue, Clear, uscita automatica), Excel e link. / model and built-in themes, CSV, channel rules (TAKE, Continue, Clear, automatic out), Excel and links.

Un problema su un sistema non provato? Scrivi a info@yearnorth.com con il log di OBS. / A problem on a system not tried? Write to info@yearnorth.com with the OBS log.
