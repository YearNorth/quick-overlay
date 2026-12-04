# QuickOverlay · guida utente

QuickOverlay mette in OBS Studio titoli guidati da dati: sottopancia, nomi, «a seguire», domande, fasce e loghi. Si prepara una **scaletta**, si sceglie l'aspetto con **template** e **temi**, e in diretta si va in onda con **TAKE**, **Continue** e **Clear**. Tutto è fatto con sorgenti native di OBS: niente browser source, niente applicazioni esterne, niente connessione necessaria.

QuickOverlay è gratuito e open source (GPL-2.0-or-later). Sostegno facoltativo su [yearnorth.com](https://yearnorth.com/it/quick-overlay#get-plugin) o [Buy Me a Coffee](https://buymeacoffee.com/yearnorth).

## 1. Requisiti

- OBS Studio **33.0.1**.
- macOS 13 o successivo su **Apple Silicon**, con OBS arm64.
- Windows 10/11 **x64**, oppure Windows ARM con OBS ARM64 nativo (pacchetto `Windows-arm64`) o con OBS x64 in emulazione (pacchetto `Windows-x64`).

## 2. Installazione e aggiornamento

Chiudi OBS prima di installare o aggiornare.

**macOS**: estrai `QuickOverlay-<versione>-macOS-arm64.zip` e copia `quick-overlay.plugin` in `~/Library/Application Support/obs-studio/plugins/` (nel Finder: Vai → Vai alla cartella…). Il pacchetto non è notarizzato da Apple: se macOS lo blocca, in **Impostazioni di Sistema → Privacy e sicurezza** scegli **Apri comunque**, oppure nel Terminale `xattr -cr ~/Library/Application\ Support/obs-studio/plugins/quick-overlay.plugin`.

**Windows**: estrai lo zip e copia la cartella `quick-overlay` in `C:\ProgramData\obs-studio\plugins\`. Deve esistere `C:\ProgramData\obs-studio\plugins\quick-overlay\bin\64bit\quick-overlay.dll`. Con OBS portable usa la cartella `plugins` nella radice di OBS.

Per aggiornare sostituisci il plugin con la nuova versione. Scaletta, template e temi sono salvati nella collezione di scene e restano.

Riavvia OBS: in **Pannelli → QuickOverlay** trovi il pannello. Il pulsante **i** mostra la versione.

## 3. Il primo titolo in due minuti

1. Nella scena in cui servono i titoli aggiungi la sorgente **QuickOverlay** (Fonti → + → QuickOverlay). Mettila sopra le altre fonti: è grande quanto la tela ed è trasparente dove non c'è grafica.
2. Nel pannello apri la **Scaletta** (icona dell'elenco). Aggiungi una riga con **+** e scrivi Nome e Ruolo.
3. Chiudi o sposta la Scaletta. Nel pannello la riga è selezionata e ha il pallino arancione: è **pronta**.
4. Premi **TAKE**: il titolo entra con la transizione di OBS e il pallino diventa rosso (**in onda**). La selezione passa alla riga successiva.
5. Premi **Clear** per farlo uscire.

## 4. Il pannello: la messa in onda

![Il pannello QuickOverlay: un titolo in onda (rosso), il prossimo pronto (arancione) e la riga del TAKE con l'uscita automatica](images/quickoverlay-panel.png)

Il pannello resta aperto durante tutto lo spettacolo.
- **In alto a sinistra** **Precedente** e **Prossimo** scelgono il prossimo TAKE.
- **In alto al centro** il passo in onda e il suo tempo: «1/3 » 6,5 s» significa passo 1 di 3, il successivo tra 6,5 secondi; «6,5 s» da solo è il tempo che manca all'uscita.
- **In alto a destra**: Informazioni, Scaletta, Editor.
- **L'elenco** è la scaletta: pallino rosso su ciò che è in onda, arancione su ciò che è pronto. Si trascina per riordinare al volo; doppio clic apre la riga nella Scaletta.
- **In basso** la messa in onda, da sinistra:
  - **la transizione** con cui entrerà il prossimo titolo: «Follow Program» o una delle transizioni di OBS (punto 10);
  - **TAKE** manda in onda la riga selezionata e passa alla successiva;
  - **Continue** passa al passo successivo; dopo l'ultimo la grafica esce;
  - **Clear** fa uscire la grafica.
- **Sotto il TAKE** una barra rossa sottile segue la transizione in corso.

**TAKE sul titolo in onda.** Se selezioni il titolo già in onda e nel frattempo hai cambiato stile, tema, testi o passi, TAKE lo **aggiorna** con una transizione, restando al passo in cui è. Il tempo del passo riparte solo se hai cambiato la durata o i passi. Se non c'è niente da mandare in onda né da aggiornare, TAKE è spento.

## 5. La Scaletta: cosa e quando

La Scaletta è una finestra che resta sopra OBS. È una tabella con una riga per titolo:

![La Scaletta: stile, tema e testi di ogni titolo](images/quickoverlay-rundown.png)

- il **numero**: si trascina per riordinare;
- una **casella di selezione**;
- **Stile** (il template) e **Tema**, in tendina, per ogni riga. Le righe nuove prendono quelli della riga sopra;
- una colonna per ogni campo: Nome, Ruolo, Ora, Titolo…

**Selezione multipla.** Spunta più righe: uno stile, un tema o un testo dato a una riga selezionata vale per tutte le selezionate. La casella nel titolo della colonna seleziona tutte le righe, o nessuna se sono già tutte selezionate.

**Righe e colonne.** La barra in alto ha: importa e fonti | aggiungi e togli righe | aggiungi e togli colonne. Con il clic destro su una riga: inserisci, duplica, togli. Con il clic destro sul titolo di una colonna: rinomina (il nome cambia anche nei `{campi}` dei template) o togli. Una colonna usata da un template non si può togliere: QuickOverlay dice quali template la usano. Togliere righe o colonne chiede sempre conferma.

**Celle grigie**: lo stile di quella riga non usa quel campo.

## 6. Importare liste

**Importa…** legge:

- **CSV** con virgola, punto e virgola (quello di Excel in italiano) o tabulazione, riconosciuti da soli; virgolette, a capo dentro un campo e BOM sono gestiti;
- **Excel** (`.xlsx`): se il file ha più fogli, QuickOverlay chiede quale;
- un **link di Google Sheets**, condiviso con «Chiunque abbia il link» (Visualizzatore) o pubblicato sul web (File → Condividi → Pubblica sul web), oppure il link di un CSV in rete.

Le righe importate vanno in fondo alla scaletta. Un campo del template che la lista non ha prende la colonna nella stessa posizione: un CSV con «Nome;Ruolo» riempie `{name}` e `{role}`.

**Correzioni.** Su una riga presa da un file o da un foglio, una cella cambiata a mano è una **correzione**: appare in arancione corsivo e resta anche quando la fonte viene riletta. Clic destro per tornare al valore della fonte.

**Fonti…** rilegge una fonte o tutte, sceglie se la prima riga è l'intestazione e toglie una fonte con le sue righe. Una rilettura aggiunge in fondo solo le righe nuove; una riga tolta dalla scaletta non ricompare. Rileggendo lo stesso file le righe restano collegate, quindi la scaletta non si scompone.

## 7. L'Editor: aspetto e tempi

L'Editor (icona dei livelli) non è modale: puoi tenerlo aperto accanto al pannello durante lo spettacolo, e TAKE, Continue, Clear e le hotkey continuano a funzionare.

![L'Editor dei template, con i livelli e l'anteprima](images/quickoverlay-editor.png)

**Template.** Scegli, crea (copia del template scelto o di uno pronto) o elimina un template. Per ogni template: nome, numero di passi, tempo di ogni passo, livelli. I template predefiniti sono Lower third, Lower third compatto, A seguire, Domanda dal pubblico, Banner, Titolo a schermo intero e Logo in angolo.

**Livelli.** Testo, colore o immagine, in ordine (il primo è davanti a tutti). Per il livello scelto l'Editor mostra solo le sue opzioni:

- **testo**: il testo con i `{campi}`, colore, font (del tema o proprio), grassetto, corsivo, opacità. Scrivi `{{` e `}}` per avere le graffe. Un testo troppo lungo per il suo riquadro viene ridotto, mai ingrandito;
- **colore**: colore, angoli arrotondati, opacità;
- **immagine**: un file o il logo del tema, angoli arrotondati, opacità.

Per tutti: posizione, dimensione e passi in cui il livello è visibile («dal passo… al…»).

**Anteprima.** È disegnata da OBS con lo stesso codice della messa in onda, su un fondo grigio per vedere la trasparenza. Mostra ciò che è pronto per il TAKE, oppure una riga a scelta o i nomi dei campi, a un passo scelto. Clic per scegliere un livello, trascina per spostarlo, l'angolo in basso a destra per ridimensionarlo, frecce per 1 pixel (Maiusc: 10).

Ogni modifica vale subito per ciò che è in anteprima; ciò che è in onda cambia al prossimo TAKE. **Annulla le modifiche** rimette template e temi com'erano all'apertura dell'Editor.

## 8. Temi

Un tema ha quattro colori (principale, secondario, testo, sfondo), il font dei titoli e quello del testo, e un logo. Un livello che usa un colore o un font del tema cambia quando cambia il tema della riga. I temi predefiniti sono Scuro, Chiaro, Congresso, Aziendale, Elegante e Alto contrasto. Nella Scaletta il tema si sceglie per ogni riga, anche per molte righe insieme.

Anche la sorgente QuickOverlay ha un tema, nelle sue proprietà (doppio clic): **Follow Rundown** (predefinito) mostra il tema di ogni riga; un tema scelto qui vale per questa sorgente, qualunque titolo vada in onda. Così lo stesso titolo, con un solo TAKE, può avere i colori del cliente nello streaming e quelli della sala sul LED wall. Le modifiche a quel tema valgono dal titolo successivo. Se il tema viene eliminato, la sorgente torna al tema di ogni riga.

## 9. Passi e uscita automatica

Un titolo può avere più passi: per esempio il nome al passo 1, nome e ruolo al passo 2. Ogni livello dice in quali passi è visibile; Continue mostra o nasconde i livelli con una dissolvenza.

Ogni passo ha il suo **tempo**: allo scadere compare il passo successivo, e dopo l'ultimo la grafica esce da sola. «a mano» vuol dire che il passo resta finché non premi Continue o Clear. Continue fa ripartire il tempo del nuovo passo; Clear lo annulla. Cambiare tempi o passi nell'Editor vale subito anche per il titolo in onda.

## 10. Transizioni, FlyingLayers ed EasyMatrix

La transizione tra un titolo e l'altro si sceglie nell'elenco a sinistra del TAKE.

- **Follow Program**, all'inizio: QuickOverlay usa la transizione del Program, quella scelta nelle transizioni di OBS, e la segue se ne scegli un'altra.
- **Una delle transizioni di OBS** (Dissolvenza, Taglio, FlyingLayers…): i titoli entrano sempre con quella, qualunque sia la transizione del Program. Per esempio la scena in taglio e il sottopancia in dissolvenza. Si salva con la collezione di scene; se la elimini in OBS, QuickOverlay torna a Follow Program.
- **La durata è quella di OBS** e si cambia nelle transizioni di OBS: è la stessa per QuickOverlay, EasyMatrix e il Program.

QuickOverlay usa una copia privata della transizione, con le sue impostazioni: se le cambi in OBS, la copia le segue. Se una transizione non si può copiare, usa una Dissolvenza.

Con **FlyingLayers** i livelli che restano uguali tra un titolo e l'altro (la fascia, il logo) restano fermi e cambia solo il testo.

Con **EasyMatrix** i titoli vanno solo sulle uscite la cui scena contiene la sorgente QuickOverlay: per esempio sullo streaming e sui monitor di regia, ma non sul LED wall. QuickOverlay è già pronto perché un preset di EasyMatrix prepari un titolo e il suo TAKE lo mandi in onda insieme alle uscite; serve una versione di EasyMatrix che lo usi.

## 11. Hotkey

In **Impostazioni → Tasti di scelta rapida** trovi «QuickOverlay: TAKE», «Continue», «Clear», «elemento successivo» ed «elemento precedente». Si salvano con la collezione di scene.

**Comandi da remoto (obs-websocket).** Bitfocus Companion, uno script o un pannello di controllo possono comandare QuickOverlay attraverso **obs-websocket**, che arriva con OBS (Strumenti → Impostazioni del server WebSocket): preparare un titolo, TAKE, Continue, Clear, elemento successivo, e leggere la scaletta e che cosa è pronto e in onda. Le richieste e l'evento sono in [INTEGRATION.md](INTEGRATION.md). **Chi ha la password di obs-websocket può mandare in onda i titoli**: custodisci la password e usa obs-websocket solo su una rete fidata. Con il server WebSocket spento non arriva niente dall'esterno.

## 12. Dove sono i dati

Scaletta, template, temi e liste sono salvati **nella collezione di scene di OBS**, un secondo dopo l'ultima modifica. Per fare un backup esporta la collezione (Collezione di scene → Esporta). Le forme con angoli arrotondati sono immagini generate in `plugin_config/quick-overlay/shapes` nella cartella di configurazione di OBS: si possono cancellare, vengono ricreate. Le immagini dei livelli restano dove sono: se sposti la collezione su un altro computer, copia anche quei file.

Le azioni del canale sono scritte nel log di OBS con il prefisso `[quick-overlay]`.

## 13. Disinstallazione

Chiudi OBS e cancella `quick-overlay.plugin` (macOS) o la cartella `quick-overlay` in `plugins` (Windows). I dati restano nella collezione di scene e tornano se reinstalli il plugin.

## 14. Limiti della versione 1.2.0

- Un solo canale di titoli: le sorgenti con temi diversi mostrano gli stessi titoli.
- Le modifiche a un tema scelto nelle proprietà di una sorgente valgono dal titolo successivo.
- Il codice QR non è ancora disponibile.
- Nessun controllo dal telefono proprio: si usano pannello, hotkey o un comando da remoto via obs-websocket (sezione 11).
- I testi usano le fonti di testo di OBS: FreeType su macOS, GDI+ su Windows; lo stesso font può apparire leggermente diverso tra i due sistemi.
- Excel solo in formato `.xlsx`; Google Sheets solo con un link condiviso o pubblicato.

## 15. Supporto

Scrivi a info@yearnorth.com, allegando il log di OBS (Aiuto → File di log → Carica il file di log attuale) e la versione di QuickOverlay.
