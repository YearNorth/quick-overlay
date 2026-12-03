# QuickOverlay · compatibilità / compatibility

Versione / version 1.1.0 · 3 dicembre 2026

| Sistema / System | Pacchetto / Package | Stato / Status |
| --- | --- | --- |
| macOS 13+ Apple Silicon, OBS 33.0.1 arm64 | `macOS-arm64` | Compilato contro OBS 33.0.1 e provato in OBS sul Mac di sviluppo; test del modello superati. Comandi da remoto (1.1.0): ogni richiesta del vendor `QuickOverlay`, i codici d'errore e l'evento `StateChanged` provati con `scripts/remote-test.mjs` contro OBS 33.0.1 e obs-websocket 5.7.6 sul Mac di sviluppo (34 controlli superati). Firma ad hoc, non notarizzato. / Built against OBS 33.0.1 and tried in OBS on the development Mac; model tests pass. Remote commands (1.1.0): every request of the vendor `QuickOverlay`, the error codes and the `StateChanged` event tried with `scripts/remote-test.mjs` against OBS 33.0.1 and obs-websocket 5.7.6 on the development Mac (34 checks passed). Ad hoc signature, not notarized. |
| Windows 10/11 x64, OBS 33.0.1 x64 | `Windows-x64` | Compilato dal Mac (clang-cl); la DLL è verificata con `check-windows-dll.sh` (architettura, entry point, versione, ogni funzione importata presente nelle DLL di OBS 33.0.1). Comandi da remoto (1.1.0) non ancora provati su un PC. Senza firma Authenticode. / Cross-built from the Mac; the DLL is checked with `check-windows-dll.sh`. Remote commands (1.1.0) not tried on a PC yet. No Authenticode signature. |
| Windows ARM, OBS 33.0.1 ARM64 nativo | `Windows-arm64` | Come x64. / As x64. |
| Mac Intel, Linux | — | Nessun pacchetto. / No package. |

Il target macOS 13 non è un collaudo di ogni versione dalla 13 in poi. La verifica statica della DLL non sostituisce una prova su un PC Windows: segnala a info@yearnorth.com ogni problema, con il log di OBS.

The macOS 13 target is not a test of every version from 13 on. The static DLL check does not replace a test on a Windows PC: report any problem to info@yearnorth.com, with the OBS log.

Test automatici / automated tests (`ctest --test-dir build-release-mac`): modello e temi predefiniti, CSV, regole del canale (TAKE, Continue, Clear, uscita automatica), Excel e link.
