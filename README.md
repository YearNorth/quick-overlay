# QuickOverlay

Plugin OBS della suite YearNorth: titoli guidati da dati e overlay per eventi live (scaletta, temi, Take, Continue, uscita automatica). Funziona da solo e si integra con EasyMatrix e FlyingLayers quando ci sono.

Piano generale: `../piano-plugin-obs-v2.md`, sezione 4.3 («Decisioni di progetto»). Stato: 0.1.0, modello dati, pannello, motore OBS per un canale ed editor dei template.

## Cosa c'è nella 0.1.0

- **Modello dati** (`src/model/`, solo QtCore, testato): temi, template a livelli (testo, immagine, colore, codice QR) con campi `{nome}`, passi e uscita automatica, liste, scaletta, canali. Salvato in JSON con versione nella collezione di scene.
  - Il **tema** dà colori e font per nome: un livello scrive `theme:primary` o `theme:titles`, e cambiare il tema attivo cambia tutti i template.
  - Un elemento della **scaletta** punta a una riga di una lista, non la copia: una correzione nella lista vale anche lì. Può avere valori propri sopra quelli della riga e un'uscita automatica sua.
  - Un campo del template che la lista non ha prende la colonna nella stessa posizione: un CSV con «Nome;Ruolo» riempie `{name}` e `{role}`.
- **CSV** (`csv.cpp`): virgola, punto e virgola (Excel in italiano) o tabulazione, riconosciuti dall'intestazione; virgolette, a capo dentro un campo, BOM. Rileggendo lo stesso file le righe conservano il loro ID, così la scaletta resta collegata.
- **Regole del canale** (`channel-state.cpp`, testate): due istanze A/B, una in onda e una pronta. selezionare un elemento lo prepara nell'istanza libera; TAKE passa a quella (da ciò che è in onda o dal nulla); Continue va al passo successivo e dopo l'ultimo fa uscire la grafica; Clear la fa uscire; ogni passo ha la sua durata: allo scadere compare il passo successivo e dopo l'ultimo la grafica esce; Continue a mano fa ripartire il tempo del nuovo passo, Clear lo annulla; modificare tempo o passi nell'editor vale subito anche per il titolo in onda.
- **Pannello** come EasyMatrix. In alto, da sinistra: informazioni, leggi un CSV, liste, editor. Sotto, ciò che è in onda (con il passo e il conto alla rovescia dell'uscita) e ciò che è pronto per il TAKE.
  - **Flusso dell'operatore.** L'elemento selezionato nella scaletta è sempre quello pronto per il TAKE: si prepara appena lo si seleziona (pallino arancione). TAKE lo manda in onda (pallino rosso) e sposta la selezione sul successivo, che si prepara a sua volta. Continue porta il titolo in onda al passo successivo e, dopo l'ultimo, lo fa uscire. Clear lo fa uscire subito. Il titolo in onda non è mai «pronto»: selezionarlo e premere TAKE non fa nulla, quindi l'animazione non riparte.
  - Comandi da sinistra a destra: Precedente, Prossimo, poi TAKE (rosso, Ctrl/⌘+Invio), Continue e Clear all'estremità, lontano dal TAKE.
  - **Scaletta**: si riordina trascinando o dal menu (Sposta su/giù). Doppio clic: modifica dell'elemento. Clic destro: modifica, duplica, sposta, nuovo elemento, liste, togli dalla scaletta.
  - **Elemento della scaletta**: etichetta, template, lista e riga (oppure solo valori propri), valori propri campo per campo sopra quelli della lista, uscita automatica come il template, a mano o dopo un tempo proprio.
- **Leggere una lista** (pulsante «apri file» del pannello, l'unico punto d'ingresso): un file **CSV** o **Excel** (.xlsx; con più fogli chiede quale), oppure un **link di Google Sheets** (condiviso con «Chiunque abbia il link» o pubblicato sul web) o di un qualsiasi CSV in rete. Excel si legge con il lettore zip di QtCore, senza librerie aggiuntive; i link si scaricano in background con la libreria di sistema (libcurl su macOS, WinHTTP su Windows), perché OBS distribuisce Qt Network senza i plugin TLS. Le righe nuove vanno in fondo alla scaletta; ↻ nella finestra Liste rilegge il file o il link. Nessun aggiornamento automatico durante lo spettacolo: si rilegge solo quando l'operatore lo chiede.
- **Template predefiniti**: Lower third, Lower third compatto, A seguire, Domanda dal pubblico, Banner, Titolo a schermo intero, Logo in angolo. In 1920×1080 dentro l'area di sicurezza, tutti con colori e font del tema (un livello può usare il font del tema a una dimensione propria). Una collezione nuova li ha tutti; nell'editor «+» del template aggiunge una copia o uno dei predefiniti.
- **Intestazione delle liste**: se la prima riga di un file o di un foglio non sembra fatta di nomi di colonna (Nome, Ruolo, Titolo… o i campi dei template), ogni riga è un dato e le colonne si chiamano col1, col2…; la casella «Intestazione» nella finestra Liste corregge la scelta.
- **Temi predefiniti**: Scuro, Chiaro, Congresso, Aziendale, Elegante, Alto contrasto, con font presenti su macOS e Windows e contrasto testo/fascia di almeno 7:1 (verificato nei test). Una collezione nuova li ha tutti; nell'editor «+» del tema aggiunge una copia del tema attivo o uno dei predefiniti.
- **Liste** (finestra non modale): tabella modificabile, righe e colonne aggiunte, eliminate e rinominate (doppio clic sul titolo), nuova lista, rilettura del file o del link (le righe uguali restano collegate, quelle sparite escono dalla scaletta), righe selezionate aggiunte alla scaletta. Eliminare righe o una lista toglie anche i loro elementi dalla scaletta. Una correzione vale subito per ciò che è pronto; ciò che è in onda cambia al prossimo TAKE.
- **Hotkey di OBS** per TAKE, Continue, Clear, Prossimo e Precedente (Impostazioni → Tasti di scelta rapida), salvate con la collezione.

- **Motore OBS** (`src/obs/`):
  - la sorgente **QuickOverlay** (Aggiungi sorgente → QuickOverlay) si mette nelle scene dove servono i titoli; grande quanto la tela, disegna il canale. Con EasyMatrix va solo sulle uscite la cui scena la contiene;
  - il canale è fatto di tre scene private (A, B e una vuota) e di una transizione privata. preparare un elemento ricostruisce la scena libera dal template e dai dati; TAKE fa la transizione verso di essa, l'uscita verso la scena vuota; Continue mostra o nasconde i livelli con una dissolvenza di 300 ms;
  - la transizione è una copia privata di **FlyingLayers** se è installato (quella dell'utente, con le sue impostazioni, se ne ha una tra le transizioni di OBS), altrimenti una Dissolvenza. Durata per canale, 800 ms di partenza;
  - i livelli senza campi (fasce, loghi) sono la stessa sorgente in A e B: passando da un relatore all'altro restano fermi e cambia solo il testo;
  - come in EasyMatrix la fine della transizione si legge dal suo tempo (una transizione privata non finisce da sola), e una preparazione chiesta durante una transizione aspetta la fine;
  - testi con le fonti di testo di OBS (FreeType su macOS, GDI+ su Windows), ridotti se più lunghi del loro riquadro; posizioni scalate dalla dimensione del template a quella della tela.

- **Editor** (icona dei livelli nel pannello), non modale e compatto (una riga per proprietà, colonna a scorrimento): resta aperto durante lo spettacolo accanto al pannello, i cui comandi e hotkey continuano a funzionare.
  - *Template*: scelta, nuovo (copia), eliminazione; nome, passi, uscita automatica; livelli (testo, colore, immagine) con ordine, posizione e dimensione, angoli arrotondati (colore e immagine) e opacità, testo con i campi `{nome}`, colore e font del tema o propri, immagine o logo del tema, passi in cui il livello è visibile; durata della transizione del canale.
  - *Tema*: tema attivo, nuovo (copia), eliminazione; nome, quattro colori (principale, secondario, testo, sfondo), font dei titoli e del testo, logo.
  - *Anteprima*: disegnata da OBS con lo stesso codice del canale (`layer-scene.cpp`), su un fondo grigio per vedere la trasparenza. Mostra ciò che è pronto per il TAKE, oppure un elemento della scaletta o i nomi dei campi, a un passo scelto. Clic per scegliere un livello, trascinamento per spostarlo, angolo in basso a destra per ridimensionarlo, frecce per 1 pixel (Maiusc: 10).
  - *Angoli e opacità*: un livello colore con angoli arrotondati diventa un'immagine PNG della forma, disegnata una volta e tenuta in `plugin_config/quick-overlay/shapes`; un'immagine riceve una maschera alfa arrotondata (filtro Maschera di OBS) della sua dimensione; l'opacità è un filtro Correzione colore. Tutti e tre restano sorgenti condivise tra A e B quando non cambiano.
  - Ogni modifica vale subito: l'elemento in anteprima viene preparato di nuovo, quello in onda cambia al prossimo TAKE. Una fascia modificata diventa una nuova sorgente, così quella in onda non cambia. *Annulla le modifiche* rimette template e temi com'erano all'apertura. Il salvataggio nella collezione avviene un secondo dopo l'ultima modifica.

Le azioni del canale sono scritte anche nel log di OBS (`[quick-overlay]`).

## Prossimi passi

1. Richieste vendor obs-websocket per gli stessi comandi, più «imposta campo».
2. v1.1: codice QR, più canali, preset overlay.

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
- `src/obs/`: la sorgente QuickOverlay, i livelli di un template in una scena privata (`layer-scene.cpp`) e il motore del canale (scene A/B, transizione)
- `src/net/`: scaricamento HTTPS con la libreria di sistema
- `src/surface/`: superficie `obs_display` (da MultiMonitor)
- `src/ui/`: stile e icone (da EasyMatrix), il pannello, l'editor e la sua anteprima, le liste, l'elemento della scaletta
- `tests/`: test del modello (con i temi predefiniti), del CSV, del canale, di Excel e dei link (`ctest --test-dir build-release-mac`)
- `data/locale/`: traduzioni (en-US, it-IT)
- `cmake/`: toolchain clang-cl per Windows, Info.plist e risorsa di versione
- `scripts/`: bootstrap delle dipendenze e verifica delle DLL

## Licenza

GPL-2.0-or-later
