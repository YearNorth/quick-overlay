# QuickOverlay · note di sviluppo

Plugin OBS della suite YearNorth: titoli guidati da dati e overlay per eventi live (scaletta, temi, Take, Continue, uscita automatica). Funziona da solo e si integra con EasyMatrix e FlyingLayers quando ci sono.

Come funziona dentro, per chi legge o modifica il codice. Per installazione e uso: [README](../README.md), [guida italiana](GUIDA_IT.md), [English guide](GUIDE_EN.md).

## Cosa c'è nella 0.1.0

- **Modello dati** (`src/model/`, solo QtCore, testato): temi, template a livelli (testo, immagine, colore, codice QR) con campi `{nome}`, passi e uscita automatica, liste, scaletta, canali. Salvato in JSON con versione nella collezione di scene.
  - Il **tema** dà colori e font per nome: un livello scrive `theme:primary` o `theme:titles`, e cambiare il tema attivo cambia tutti i template.
  - Un elemento della **scaletta** punta a una riga di una lista, non la copia: una correzione nella lista vale anche lì. Può avere valori propri sopra quelli della riga e un'uscita automatica sua.
  - Un campo del template che la lista non ha prende la colonna nella stessa posizione: un CSV con «Nome;Ruolo» riempie `{name}` e `{role}`.
- **CSV** (`csv.cpp`): virgola, punto e virgola (Excel in italiano) o tabulazione, riconosciuti dall'intestazione; virgolette, a capo dentro un campo, BOM. Rileggendo lo stesso file le righe conservano il loro ID, così la scaletta resta collegata.
- **Regole del canale** (`channel-state.cpp`, testate): due istanze A/B, una in onda e una pronta. selezionare un elemento lo prepara nell'istanza libera; TAKE passa a quella (da ciò che è in onda o dal nulla); Continue va al passo successivo e dopo l'ultimo fa uscire la grafica; Clear la fa uscire; ogni passo ha la sua durata: allo scadere compare il passo successivo e dopo l'ultimo la grafica esce; Continue a mano fa ripartire il tempo del nuovo passo, Clear lo annulla; modificare tempo o passi nell'editor vale subito anche per il titolo in onda.
- **Tre finestre, tre compiti.**
  - **Pannello = messa in onda.** In alto a sinistra il passo in onda e il suo tempo («1/3 » 6,5 s» al passo successivo, «3/3 2,0 s» o «6,5 s» all'uscita; il passo in bianco, il tempo in arancione), a destra informazioni, Scaletta, Editor. La scaletta da cui scegliere, con un pallino rosso su ciò che è in onda e uno arancione su ciò che è pronto (si può trascinare per riordinare al volo; doppio clic: la riga nella Scaletta). Comandi da sinistra: Precedente, Prossimo, **TAKE**, Continue, Clear. L'elemento selezionato è sempre quello pronto; TAKE lo manda in onda e passa al successivo. **TAKE sul titolo in onda** (selezionato) applica le modifiche fatte da quando è andato in onda (stile, tema, testi, passi) con una transizione, restando al passo in cui è; il tempo del passo riparte solo se sono cambiati durata o passi; con FlyingLayers ciò che non cambia resta fermo. Se non c'è niente da mandare in onda né da aggiornare, TAKE è spento.
  - **Scaletta = cosa e quando** (finestra di utilità, resta sopra OBS). Una tabella: una riga per elemento, con il **numero** (si trascina per riordinare), una **casella di selezione**, **Stile** (template) e **Tema** in tendina (ogni riga ha il suo; le righe nuove prendono quello della riga sopra), poi una colonna per campo (Nome, Ruolo, Ora, Titolo…). In alto, a icone come nel pannello: importa, fonti | aggiungi e togli righe | aggiungi e togli colonne. **Selezione**: la casella di ogni riga; quella nel titolo della colonna seleziona tutte le righe (con una selezione in parte mostra un quadratino pieno, con tutte la spunta, e allora le deseleziona). Stile, tema o testo di una cella dati a una riga selezionata valgono per tutte le righe selezionate. Righe riordinate trascinando il numero (una colonna vera, allineata con le celle), aggiunte, duplicate, tolte; colonne aggiunte, rinominate (il nome cambia anche nei `{campi}` degli stili), tolte se nessuno stile le usa (altrimenti dice quali stili la usano). Togliere righe o colonne chiede sempre conferma. Celle grigie: lo stile della riga non usa quel campo. Su una riga presa da un file o da un foglio, una cella cambiata è una **correzione**: in arancione corsivo, resta quando la fonte viene riletta, si ripristina con il clic destro. **Importa…** legge CSV, Excel o un link (Google Sheets o un CSV in rete); **Fonti…** rilegge una fonte o tutte, sceglie se la prima riga è l'intestazione, toglie una fonte con le sue righe. Una rilettura aggiunge in fondo solo le righe nuove nella fonte: una riga tolta dalla scaletta non ricompare.
  - **Editor = aspetto e tempi**: template, temi, durata di ogni passo. Per il livello scelto mostra solo le sue opzioni: testo (testo, colore, font, opacità), colore (colore, angoli, opacità), immagine (file o logo del tema, angoli, opacità), e per tutti i passi.
- **Hotkey di OBS** per TAKE (anche come AGGIORNA), Continue, Clear, Prossimo e Precedente (Impostazioni → Tasti di scelta rapida), salvate con la collezione.

- **Motore OBS** (`src/obs/`):
  - la sorgente **QuickOverlay** (Aggiungi sorgente → QuickOverlay) si mette nelle scene dove servono i titoli; grande quanto la tela, disegna il canale. Con EasyMatrix va solo sulle uscite la cui scena la contiene;
  - il canale è fatto di tre scene private (A, B e una vuota) e di una transizione privata. preparare un elemento ricostruisce la scena libera dal template e dai dati; TAKE fa la transizione verso di essa, l'uscita verso la scena vuota; Continue mostra o nasconde i livelli con una dissolvenza di 300 ms;
  - la transizione, come in EasyMatrix, è una copia privata di quella **scelta nelle transizioni di OBS** (Dissolvenza, Taglio, **FlyingLayers**…), con le sue impostazioni: se in OBS si sceglie un'altra transizione o se ne cambiano le impostazioni, il canale la segue (subito, o alla fine della transizione in corso); se non si può copiare, una Dissolvenza. **Durata: quella delle transizioni di OBS**, letta a ogni TAKE, come il TAKE di EasyMatrix;
  - i livelli senza campi (fasce, loghi) sono la stessa sorgente in A e B: passando da un relatore all'altro restano fermi e cambia solo il testo;
  - come in EasyMatrix la fine della transizione si legge dal suo tempo (una transizione privata non finisce da sola), e una preparazione chiesta durante una transizione aspetta la fine;
  - testi con le fonti di testo di OBS (FreeType su macOS, GDI+ su Windows), ridotti se più lunghi del loro riquadro; posizioni scalate dalla dimensione del template a quella della tela.

- **Editor** (icona dei livelli nel pannello), non modale e compatto (una riga per proprietà, colonna a scorrimento): resta aperto durante lo spettacolo accanto al pannello, i cui comandi e hotkey continuano a funzionare.
  - *Template*: scelta, nuovo (copia), eliminazione; nome, passi, uscita automatica; livelli (testo, colore, immagine) con ordine, posizione e dimensione, angoli arrotondati (colore e immagine) e opacità, testo con i campi `{nome}`, colore e font del tema o propri, immagine o logo del tema, passi in cui il livello è visibile. La durata delle transizioni è quella di OBS.
  - *Tema*: tema attivo, nuovo (copia), eliminazione; nome, quattro colori (principale, secondario, testo, sfondo), font dei titoli e del testo, logo.
  - *Anteprima*: disegnata da OBS con lo stesso codice del canale (`layer-scene.cpp`), su un fondo grigio per vedere la trasparenza. Mostra ciò che è pronto per il TAKE, oppure un elemento della scaletta o i nomi dei campi, a un passo scelto. Clic per scegliere un livello, trascinamento per spostarlo, angolo in basso a destra per ridimensionarlo, frecce per 1 pixel (Maiusc: 10).
  - *Angoli e opacità*: un livello colore con angoli arrotondati diventa un'immagine PNG della forma, disegnata una volta e tenuta in `plugin_config/quick-overlay/shapes`; un'immagine riceve una maschera alfa arrotondata (filtro Maschera di OBS) della sua dimensione; l'opacità è un filtro Correzione colore. Tutti e tre restano sorgenti condivise tra A e B quando non cambiano.
  - Ogni modifica vale subito: l'elemento in anteprima viene preparato di nuovo, quello in onda cambia al prossimo TAKE. Una fascia modificata diventa una nuova sorgente, così quella in onda non cambia. *Annulla le modifiche* rimette template e temi com'erano all'apertura. Il salvataggio nella collezione avviene un secondo dopo l'ultima modifica.

Le azioni del canale sono scritte anche nel log di OBS (`[quick-overlay]`).

## Prossimi passi

1. Richieste vendor obs-websocket per gli stessi comandi, più «imposta campo».
2. v1.1: codice QR, più canali, preset overlay.
3. EasyMatrix: titoli nei preset e TAKE unico, con l'interfaccia di `docs/INTEGRATION.md` (piano, punto 5.6).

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
- `src/model/`: temi (anche i predefiniti), template, liste, scaletta e canali con il loro JSON; lettura e scrittura CSV; lettura di Excel e dei link (`sources.cpp`); regole del canale (preparazione, TAKE, Continue, Clear, uscita automatica). Solo QtCore, testati
- `src/controller/`: il controller sul thread Qt, che esegue i comandi da pannello e hotkey
- `src/obs/`: la sorgente QuickOverlay, i livelli di un template in una scena privata (`layer-scene.cpp`), il motore del canale (scene A/B, transizione; `overlay-renderer.cpp`), i canali per tema (`overlay-hub.cpp`: dalla 1.2.0 uno per ogni tema scelto nelle proprietà di una sorgente QuickOverlay, oltre a quello «Follow Rundown», tutti mossi dalle stesse azioni) e l'interfaccia per gli altri plugin (`integration.cpp`, descritta in `docs/INTEGRATION.md`)
- `src/net/`: scaricamento HTTPS con la libreria di sistema
- `src/surface/`: superficie `obs_display` (da MultiMonitor)
- `src/ui/`: stile e icone (da EasyMatrix), il pannello, la Scaletta, l'editor e la sua anteprima
- `tests/`: test del modello (con i temi predefiniti), del CSV, del canale, di Excel e dei link, dello stato per gli altri plugin e dei testi delle traduzioni (`ctest --test-dir build-release-mac`)
- `data/locale/`: traduzioni (en-US, it-IT)
- `cmake/`: toolchain clang-cl per Windows, Info.plist e risorsa di versione
- `scripts/`: bootstrap delle dipendenze e verifica delle DLL

## Licenza

GPL-2.0-or-later
