# QuickOverlay

Plugin OBS della suite YearNorth: titoli guidati da dati e overlay per eventi live (scaletta, temi, Take, Continue, uscita automatica). Funziona da solo e si integra con EasyMatrix e FlyingLayers quando ci sono.

Piano generale: `../piano-plugin-obs-v2.md`, sezione 4.3 («Decisioni di progetto»). Stato: 0.1.0, modello dati, pannello e motore OBS per un canale. L'editor non c'è ancora: si usa il template predefinito.

## Cosa c'è nella 0.1.0

- **Modello dati** (`src/model/`, solo QtCore, testato): temi, template a livelli (testo, immagine, colore, codice QR) con campi `{nome}`, passi e uscita automatica, liste, scaletta, canali. Salvato in JSON con versione nella collezione di scene.
  - Il **tema** dà colori e font per nome: un livello scrive `theme:primary` o `theme:titles`, e cambiare il tema attivo cambia tutti i template.
  - Un elemento della **scaletta** punta a una riga di una lista, non la copia: una correzione nella lista vale anche lì. Può avere valori propri sopra quelli della riga e un'uscita automatica sua.
  - Un campo del template che la lista non ha prende la colonna nella stessa posizione: un CSV con «Nome;Ruolo» riempie `{name}` e `{role}`.
- **CSV** (`csv.cpp`): virgola, punto e virgola (Excel in italiano) o tabulazione, riconosciuti dall'intestazione; virgolette, a capo dentro un campo, BOM. Rileggendo lo stesso file le righe conservano il loro ID, così la scaletta resta collegata.
- **Regole del canale** (`channel-state.cpp`, testate): due istanze A/B, una in onda e una pronta. Anteprima prepara nell'istanza libera; TAKE passa a quella (da ciò che è in onda o dal nulla); Continue va al passo successivo e dopo l'ultimo fa uscire la grafica; Clear la fa uscire; l'uscita automatica parte dall'ultimo passo e Take, Continue e Clear la annullano.
- **Pannello** come EasyMatrix: cosa è in onda (con il passo e il conto alla rovescia dell'uscita), cosa è in anteprima, la scaletta (rosso in onda, arancione in anteprima; doppio clic = Anteprima), e i comandi Precedente, Prossimo, Anteprima, Continue, Clear e **TAKE** (rosso, Ctrl/⌘+Invio). Icone a linea SVG di EasyMatrix. Lettura di un CSV dal pannello.
- **Hotkey di OBS** per TAKE, Continue, Clear, Anteprima, Prossimo e Precedente (Impostazioni → Tasti di scelta rapida), salvate con la collezione.

- **Motore OBS** (`src/obs/`):
  - la sorgente **QuickOverlay** (Aggiungi sorgente → QuickOverlay) si mette nelle scene dove servono i titoli; grande quanto la tela, disegna il canale. Con EasyMatrix va solo sulle uscite la cui scena la contiene;
  - il canale è fatto di tre scene private (A, B e una vuota) e di una transizione privata. Anteprima ricostruisce la scena libera dal template e dai dati; TAKE fa la transizione verso di essa, l'uscita verso la scena vuota; Continue mostra o nasconde i livelli con una dissolvenza di 300 ms;
  - la transizione è una copia privata di **FlyingLayers** se è installato (quella dell'utente, con le sue impostazioni, se ne ha una tra le transizioni di OBS), altrimenti una Dissolvenza. Durata per canale, 800 ms di partenza;
  - i livelli senza campi (fasce, loghi) sono la stessa sorgente in A e B: passando da un relatore all'altro restano fermi e cambia solo il testo;
  - come in EasyMatrix la fine della transizione si legge dal suo tempo (una transizione privata non finisce da sola), e una Anteprima chiesta durante una transizione aspetta la fine;
  - testi con le fonti di testo di OBS (FreeType su macOS, GDI+ su Windows), ridotti se più lunghi del loro riquadro; posizioni scalate dalla dimensione del template a quella della tela.

Le azioni del canale sono scritte anche nel log di OBS (`[quick-overlay]`).

## Prossimi passi

1. Editor non modale: aspetto del template, tema e **anteprima** dell'istanza pronta.
2. Liste modificabili nel pannello, scaletta riordinabile, elementi senza lista.
3. Richieste vendor obs-websocket per gli stessi comandi, più «imposta campo».
4. v1.1: codice QR, più canali, preset overlay.

## Requisiti

- OBS Studio 33.0.1 (stessa base di EasyMatrix), Qt 6.11.1
- macOS 13+ su Apple Silicon (OBS arm64)
- Windows 10/11 x64, oppure Windows ARM64 con OBS ARM64 nativo

## Build

Stesso metodo di EasyMatrix e MultiMonitor: tutto da un Mac, senza Xcode (bastano i Command Line Tools). Il Mac compila contro l'OBS 33.0.1 installato in `/Applications/OBS.app`; Windows è una build incrociata con clang-cl, lld e gli SDK Microsoft scaricati da xwin. Le dipendenze vanno in `.deps/` con hash fissati negli script.

Dipendenze (una volta sola):

```sh
python3 scripts/bootstrap-macos.py
scripts/bootstrap-windows-cross.sh
scripts/bootstrap-windows-cross.sh arm64
```

Il bootstrap Windows richiede Homebrew (llvm, lld, xwin) e accetta la licenza Microsoft degli SDK scaricati da xwin.

macOS arm64:

```sh
cmake -S . -B build-release-mac -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
cmake --build build-release-mac --parallel 6
ctest --test-dir build-release-mac
```

Windows x64:

```sh
cmake -S . -B build-release-win -DCMAKE_TOOLCHAIN_FILE=cmake/windows-clang-cl.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-release-win --parallel 6
scripts/check-windows-dll.sh build-release-win/quick-overlay.dll
```

Windows ARM64:

```sh
cmake -S . -B build-release-win-arm64 -DCMAKE_TOOLCHAIN_FILE=cmake/windows-arm64-clang-cl.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-release-win-arm64 --parallel 6
scripts/check-windows-dll.sh build-release-win-arm64/quick-overlay.dll arm64
```

`check-windows-dll.sh` verifica, senza Windows, architettura, entry point del modulo, versione e che ogni funzione importata esista nelle DLL di OBS 33.0.1.

## Struttura

- `src/plugin-main.cpp`: caricamento del modulo, dock, hotkey, salvataggio nella collezione, eventi di OBS
- `src/model/`: temi, template, liste, scaletta e canali con il loro JSON; lettura e scrittura CSV; regole del canale (Anteprima, TAKE, Continue, Clear, uscita automatica). Solo QtCore, testati
- `src/controller/`: il controller sul thread Qt, che esegue i comandi da pannello e hotkey
- `src/obs/`: la sorgente QuickOverlay e il motore del canale (scene A/B, livelli, transizione)
- `src/ui/`: stile e icone (da EasyMatrix), il pannello
- `tests/`: test del modello, del CSV e del canale (`ctest --test-dir build-release-mac`)
- `data/locale/`: traduzioni (en-US, it-IT)
- `cmake/`: toolchain clang-cl per Windows, Info.plist e risorsa di versione
- `scripts/`: bootstrap delle dipendenze e verifica delle DLL

## Licenza

GPL-2.0-or-later
