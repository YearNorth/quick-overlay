# QuickOverlay per OBS Studio

[English](README.md)

Titoli e overlay guidati da dati per gli eventi live, dentro OBS Studio: sottopancia, nomi dei relatori, «a seguire», domande del pubblico, fasce e loghi, presi da una scaletta e mandati in onda con **TAKE**.

<img src="docs/images/quickoverlay-editor.png" alt="L'Editor dei template di QuickOverlay in OBS: livelli a sinistra, anteprima dal vivo di un sottopancia a destra" width="800">

- **Scaletta**: una riga per titolo, scritta a mano o importata da CSV, Excel o un link di Google Sheets. Le correzioni fatte restano quando la fonte viene riletta.
- **Template e temi**: template fatti di livelli di testo, colore e immagine con i `{campi}`; il tema dà colori, font e logo, e cambiandolo cambiano tutti i titoli. Sette template e sei temi pronti.
- **TAKE, Continue, Clear**: TAKE manda in onda il titolo selezionato e passa al successivo; un titolo può avere più passi, ognuno con il suo tempo, ed esce da solo dopo l'ultimo.
- **Sorgenti native di OBS**, senza browser source né applicazioni esterne: funziona anche offline. La transizione tra un titolo e l'altro è quella scelta in OBS, [FlyingLayers](https://github.com/YearNorth/flying-layers) compresa.
- **Hotkey di OBS** per TAKE, Continue, Clear, prossimo e precedente.
- **Comandi da remoto** via obs-websocket, che arriva con OBS: Bitfocus Companion o uno script possono preparare, mandare in onda, far proseguire, togliere e leggere la scaletta ([richieste ed evento](docs/INTEGRATION.md#remote-control-obs-websocket)). Chi ha la password di obs-websocket può mandare in onda i titoli.
- Funziona da solo; con [EasyMatrix](https://github.com/YearNorth/easy-matrix) i titoli vanno solo sulle uscite la cui scena li contiene.

Richiede OBS Studio 33.0.1 su macOS (Apple Silicon) o Windows (x64, oppure ARM64 con OBS ARM64 nativo).

QuickOverlay è **gratuito e open source** (GPL-2.0-or-later), senza account né attivazione. Se ti è utile puoi sostenerne lo sviluppo con un pagamento facoltativo su [yearnorth.com](https://yearnorth.com/it/quick-overlay#get-plugin) o con [Buy Me a Coffee](https://buymeacoffee.com/yearnorth): nel plugin non cambia niente.

## Download

Scarica l'ultima versione dalle [Release](https://github.com/YearNorth/quick-overlay/releases/latest):

| Sistema | File |
| --- | --- |
| macOS, Apple Silicon | `QuickOverlay-<versione>-macOS-arm64.zip` |
| Windows x64 (anche Windows ARM con OBS x64) | `QuickOverlay-<versione>-Windows-x64.zip` |
| Windows ARM con OBS ARM64 nativo | `QuickOverlay-<versione>-Windows-arm64.zip` |

`SHA256SUMS.txt` contiene i checksum dei download; non è una firma digitale. Non c'è un pacchetto per Mac Intel né per Linux.

## Installazione

**macOS.** Chiudi OBS e copia `quick-overlay.plugin` in `~/Library/Application Support/obs-studio/plugins/`. Il pacchetto ha una firma ad hoc e non è notarizzato: se macOS lo blocca, apri **Impostazioni di Sistema → Privacy e sicurezza** e scegli **Apri comunque**, oppure esegui `xattr -cr` su `quick-overlay.plugin`.

**Windows.** Chiudi OBS e copia la cartella `quick-overlay` in `C:\ProgramData\obs-studio\plugins\`, in modo che esista `C:\ProgramData\obs-studio\plugins\quick-overlay\bin\64bit\quick-overlay.dll`. Per OBS portable usa la cartella `plugins` nella sua radice. La DLL non ha firma Authenticode.

Riavvia OBS e apri **Pannelli → QuickOverlay**.

## Uso

1. Aggiungi la sorgente **QuickOverlay** (Fonti → + → QuickOverlay) nelle scene dove servono i titoli. È grande quanto la tela.
2. Apri la **Scaletta** dal pannello e aggiungi righe, oppure importa una lista. Ogni riga ha il suo stile (template) e il suo tema.
3. Seleziona una riga nel pannello: è pronta. Premi **TAKE** per mandarla in onda; **Continue** passa al passo successivo, **Clear** la fa uscire.
4. Cambia l'aspetto nell'**Editor**: template, livelli, temi e durata di ogni passo, con un'anteprima disegnata da OBS.

La guida completa è in [italiano](docs/GUIDA_IT.md) e in [inglese](docs/GUIDE_EN.md).

| Pannello | Cosa fa |
| --- | --- |
| Passo e tempo (in alto a sinistra) | Il passo in onda e il tempo che manca al passo successivo o all'uscita |
| Elenco della scaletta | Cosa può andare in onda: pallino rosso in onda, arancione pronto. Trascina per riordinare, doppio clic per modificare la riga |
| Precedente / Prossimo | Scelgono il prossimo TAKE |
| **TAKE** | Manda in onda il titolo selezionato e passa al successivo. Sul titolo già in onda applica le modifiche fatte nel frattempo (stile, tema, testi, passi) |
| Continue | Passo successivo; dopo l'ultimo la grafica esce |
| Clear | Fa uscire la grafica |

## Compilazione

I pacchetti delle release sono compilati e controllati dal maintainer e pubblicati nelle [Release](https://github.com/YearNorth/quick-overlay/releases) con i checksum. Il repository non ha build automatiche.

Si compila tutto da un Mac con i Command Line Tools (senza Xcode): macOS con l'OBS 33.0.1 installato in `/Applications/OBS.app`, Windows con una build incrociata (clang-cl, lld e gli SDK Microsoft scaricati da xwin). Gli hash delle dipendenze sono fissati negli script. I comandi sono nel [README inglese](README.md#build-from-source); come funziona il codice: [docs/DEVELOPMENT_IT.md](docs/DEVELOPMENT_IT.md).

## Licenza

GPL-2.0-or-later, vedi [LICENSE](LICENSE) e [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). QuickOverlay è un prodotto di YearNorth, progetto indipendente non affiliato a OBS Studio. OBS e i relativi marchi appartengono ai rispettivi titolari.
