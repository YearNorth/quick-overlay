# Changelog

## 1.2.3 — 16 dicembre 2026 · Correzioni / Fixes

- **Un foglio letto da un link resta nella sua collezione di scene.** Se si cambiava collezione mentre un link (Google Sheets o CSV) era ancora in lettura, la lista arrivava nella collezione nuova e le sue righe finivano nella sua scaletta. Ora la lettura finita dopo il cambio viene scartata.
- **Il titolo in onda non viene più sostituito dal successivo.** Un TAKE sul titolo in onda per aggiornarlo, dato mentre la transizione del TAKE precedente era ancora in corso, poteva far comparire alla fine della transizione il titolo pronto al posto di quello in onda, senza transizione.
- Ogni lettura di un link libera le sue risorse quando finisce, invece di tenerle fino alla chiusura di OBS.
- Provato in OBS sul Mac il cambio di collezione durante la lettura di un link lento; il TAKE di aggiornamento durante una transizione non è provato in OBS. I pacchetti Windows hanno solo la verifica statica.

---

- **A sheet read from a link stays in its scene collection.** If the collection changed while a link (Google Sheets or CSV) was still being read, the list arrived in the new collection and its rows went into its rundown. Now a read that ends after the change is dropped.
- **The title on air is no longer replaced by the next one.** A TAKE on the title on air to update it, given while the previous TAKE's transition was still running, could show the ready title in place of the one on air at the end of the transition, without a transition.
- Each link read frees its resources when it ends, instead of keeping them until OBS closes.
- Tried in OBS on the Mac: a collection change while a slow link is read; the update TAKE during a transition is not tried in OBS. The Windows packages have only the static check.

## 1.2.2 — 15 dicembre 2026 · Correzioni / Fixes

- **Un comando da remoto che risponde `busy` non viene più eseguito dopo.** Se l'interfaccia di OBS restava occupata più di 2 secondi (per esempio mentre carica una collezione di scene), la richiesta rispondeva `busy`, «non è stato fatto niente», ma il comando partiva lo stesso appena OBS si liberava: ripremuto il pulsante in Companion, partiva due volte. Per esempio un `Continue` avanzava due volte. Ora un comando che ha risposto `busy` o `not-available` non viene mai eseguito, come dice `docs/INTEGRATION.md`.
- Provato con un programma di prova sul codice stesso (OBS occupato 3 secondi: risposta `busy` e nessun comando eseguito; OBS libero: eseguito una volta); il caso `busy` non è provato in OBS.

---

- **A remote command that answers `busy` is no longer carried out afterwards.** When OBS's interface stayed busy for more than 2 seconds (for example while loading a scene collection), the request answered `busy`, "nothing was done", but the command still ran as soon as OBS was free: pressed again in Companion, it ran twice. For example a `Continue` stepped twice. Now a command that answered `busy` or `not-available` never runs, as `docs/INTEGRATION.md` says.
- Tried with a test program on the code itself (OBS busy for 3 seconds: `busy` and no command run; OBS free: run once); the `busy` case is not tried in OBS.

## 1.2.1 — 15 dicembre 2026 · Correzioni / Fixes

- **Una collezione di scene nuova parte dalla scaletta predefinita.** Prima ereditava scaletta, template, temi e hotkey di QuickOverlay della collezione aperta prima, con gli stessi ID. Le collezioni create così con una versione precedente restano come sono: si possono pulire a mano.
- **TAKE uguale ovunque**: il pulsante del pannello, la richiesta `Take` di obs-websocket e il TAKE di EasyMatrix senza id seguono la stessa regola: il titolo pronto, oppure il titolo in onda aggiornato se è cambiato. Il TAKE di EasyMatrix ora risponde `ok` falso solo quando non c'è niente da fare.
- **Le chiamate di EasyMatrix non possono bloccare OBS**: aspettano OBS al massimo 2 secondi, come i comandi da remoto; se OBS è occupato o si sta chiudendo non fanno niente e rispondono `ok` falso.
- Un titolo in onda tolto dalla scaletta compare anche nelle sorgenti con un tema scelto dopo, come nelle altre.
- Provato in OBS sul Mac (collezione nuova, TAKE e Clear); i pacchetti Windows hanno solo la verifica statica.

---

- **A new scene collection starts from the default rundown.** Before, it inherited QuickOverlay's rundown, templates, themes and hotkeys from the collection open before, with the same ids. Collections made that way with an earlier version stay as they are: they can be cleaned by hand.
- **The same TAKE everywhere**: the panel's button, obs-websocket's `Take` request and EasyMatrix's TAKE without an id follow one rule: the title ready, or the title on air updated if it changed. EasyMatrix's TAKE now answers `ok` false only when there is nothing to do.
- **EasyMatrix's calls cannot freeze OBS**: they wait for OBS at most 2 seconds, as the remote commands do; if OBS is busy or closing they do nothing and answer `ok` false.
- A title on air removed from the rundown also shows in sources whose theme is chosen afterwards, as in the others.
- Tried in OBS on the Mac (new collection, TAKE and Clear); the Windows packages have only the static check.

## 1.2.0 — 4 dicembre 2026 · Tema nella sorgente / Theme in the source

- **Tema nelle proprietà della sorgente**: «Follow Rundown» (predefinito, come prima) oppure uno dei temi. Una sorgente con un tema mostra ogni titolo in quel tema: lo stesso titolo, con un solo TAKE, può avere i colori del cliente nello streaming e quelli della sala sul LED wall. Ogni tema scelto da una sorgente ha un suo canale, mosso dallo stesso TAKE, Continue e Clear; se il tema viene eliminato la sorgente torna al tema di ogni riga. Le modifiche a quel tema valgono dal titolo successivo.
- Provato in OBS sul Mac; i pacchetti Windows hanno solo la verifica statica, non sono ancora provati su un PC.

---

- **Theme in the source's properties**: "Follow Rundown" (default, as before) or one of the themes. A source with a theme shows every title in that theme: the same title, with one TAKE, can have the client's colours in the stream and the venue's on the LED wall. Each theme chosen by a source has a channel of its own, moved by the same TAKE, Continue and Clear; if the theme is deleted the source goes back to each row's theme. Edits to that theme apply from the next title.
- Tried in OBS on the Mac; the Windows packages have only the static check, they are not tried on a PC yet.

## 1.1.0 — 3 dicembre 2026 · Comandi da remoto / Remote commands

- **Comandi da remoto via obs-websocket** (quello di OBS, nessuna porta nuova): il vendor `QuickOverlay` offre `GetVersion`, `GetState`, `Prepare`, `Take`, `Clear`, `Continue` e `Next`, e l'evento `StateChanged` con lo stato completo, al massimo uno ogni 100 ms. Ogni richiesta fa quello che fa il clic nel pannello. Dettagli in `docs/INTEGRATION.md`. Chi ha la password di obs-websocket può mandare in onda i titoli.
- Senza obs-websocket, o con il suo server spento, QuickOverlay funziona come prima.
- Provato sul Mac; i pacchetti Windows non sono ancora provati su un PC con i comandi da remoto.

---

- **Remote commands through obs-websocket** (OBS's own, no new port): the vendor `QuickOverlay` offers `GetVersion`, `GetState`, `Prepare`, `Take`, `Clear`, `Continue` and `Next`, and the event `StateChanged` with the whole state, at most one every 100 ms. Every request does what the click in the panel does. Details in `docs/INTEGRATION.md`. Whoever has the obs-websocket password can put titles on air.
- Without obs-websocket, or with its server off, QuickOverlay works as before.
- Tried on the Mac; the Windows packages are not tried on a PC with the remote commands yet.

## 1.0.1 — 3 dicembre 2026 · Correzione / Fix

- **Testi giusti in ogni installazione**: le parole del pannello, in italiano e in inglese, sono dentro il plugin, come in EasyMatrix. Prima OBS le leggeva dalla cartella `data` del plugin e, quando non la trovava accanto alla DLL che aveva caricato, il pannello mostrava le chiavi («QuickOverlay.DockTitle», «Dock.Take») al posto dei testi. Con una lingua di OBS diversa dall'italiano e dall'inglese il pannello è in inglese, e ogni testo mancante in una lingua compare in inglese.

---

- **Right words in every install**: the panel's words, in Italian and English, are built into the plugin, as in EasyMatrix. Before, OBS read them from the plugin's `data` folder and, when it did not find it beside the DLL it had loaded, the panel showed the keys ("QuickOverlay.DockTitle", "Dock.Take") instead of the words. With an OBS language other than Italian and English the panel is in English, and any word missing in a language shows in English.

## 1.0.0 — 1 dicembre 2026 · Versione stabile / Stable release

- **Transizione del TAKE** nel pannello, a sinistra del TAKE: «Follow Program» (quella del Program, scelta in OBS) oppure una delle transizioni di OBS, solo per QuickOverlay. Solo il tipo: la durata resta quella di OBS.
- Pannello riordinato: Precedente e Prossimo in alto a sinistra, il passo e il suo tempo in alto al centro; in basso solo la messa in onda (transizione, TAKE largo almeno 72 px, Continue, Clear, con lo stesso spazio tra tutti) con una barra rossa sottile che segue la transizione.
- Righe della scaletta nel pannello come nelle altre liste della suite: alte 28 px, pallino più piccolo e nitido, riga selezionata con il bordo blu anche quando la lista non ha il focus.
- Interfaccia per gli altri plugin (`docs/INTEGRATION.md`): un preset di EasyMatrix (dalla 2.2.0) prepara un titolo e lo manda in onda con il suo TAKE, insieme alle uscite.
- **Informazioni** uguale in tutti i plugin YearNorth: marchio Y→N↑ e «by YearNorth», «Sviluppato da Giordano Fiacchini», licenza e versione provata di OBS, link ai sorgenti, pulsanti Offrimi un caffè, Pagina del plugin e Chiudi. Copyright di YearNorth.
- **Conferme** come in EasyMatrix: il pulsante dice cosa fa (**Elimina**, come la voce di menu) e **Annulla** è quello predefinito. Togliere una riga dal menu del pannello ora chiede conferma, come nella Scaletta.
- Spazi e pulsanti come nel resto della suite: editor con margini di 10 px e 6 tra i controlli; il pulsante con il focus non cambia aspetto con il tema di OBS.

---

- **TAKE transition** in the panel, left of TAKE: "Follow Program" (Program's, chosen in OBS) or one of OBS's transitions, for QuickOverlay only. Only the kind: the duration stays OBS's.
- Panel rearranged: Previous and Next top left, the step and its time top centre; at the bottom only putting on air (transition, TAKE at least 72 px wide, Continue, Clear, the same space between all) with a thin red bar following the transition.
- Rundown rows in the panel as in the suite's other lists: 28 px high, a smaller sharp dot, the selected row with a blue border even when the list has no focus.
- Interface for the other plugins (`docs/INTEGRATION.md`): an EasyMatrix preset (from 2.2.0) prepares a title and puts it on air with its TAKE, together with the outputs.
- **About** is the same in every YearNorth plugin: Y→N↑ mark and "by YearNorth", "Developed by Giordano Fiacchini", licence and tested OBS version, source link, Buy me a coffee, Plugin page and Close buttons. Copyright YearNorth.
- **Confirmations** as in EasyMatrix: the button says what it does (**Delete**, as the menu item) and **Cancel** is the default. Removing a row from the panel's menu now asks first, as in the Scaletta.
- Spacing and buttons as in the rest of the suite: the editor with 10 px margins and 6 between controls; the focused button no longer changes look with the OBS theme.

## 0.1.1 — 28 novembre 2026 · Correzione / Fix

- Il menu contestuale del pannello mostrava tre voci con il nome interno al posto del testo: ora si leggono di nuovo **Modifica…**, **Sposta su** e **Sposta giù**.
- **Togli dalla scaletta** si chiama ora **Elimina**, nel pannello e nella Scaletta.

---

- The panel's context menu showed three entries with their internal name instead of the text: they read **Edit…**, **Move up** and **Move down** again.
- **Remove from the rundown** is now called **Delete**, in the panel and in the Rundown.

## 0.1.0 — 27 novembre 2026 · Prima versione / First release

**QuickOverlay è gratuito e open source**, come EasyMatrix e FlyingLayers: i pacchetti si scaricano dalle release di [github.com/YearNorth/quick-overlay](https://github.com/YearNorth/quick-overlay), senza account né attivazione. Sostegno facoltativo su yearnorth.com o con Buy Me a Coffee.

- **Scaletta** a tabella: una riga per titolo con stile e tema propri, selezione multipla, righe e colonne da aggiungere, riordinare, rinominare e togliere.
- **Importazione** da CSV (virgola, punto e virgola, tabulazione), Excel `.xlsx` e link di Google Sheets o CSV in rete; le correzioni fatte a mano restano quando la fonte viene riletta.
- **Template** a livelli (testo, colore, immagine) con i `{campi}`, angoli arrotondati e opacità; sette template predefiniti.
- **Temi** con quattro colori, due font e un logo; sei temi predefiniti.
- **TAKE, Continue, Clear**, titoli a più passi con un tempo per passo e uscita automatica; TAKE sul titolo in onda lo aggiorna.
- **Editor** non modale con anteprima disegnata da OBS.
- Transizione e durata di OBS, FlyingLayers compresa; con EasyMatrix i titoli vanno solo sulle uscite giuste.
- Hotkey di OBS; interfaccia in italiano e inglese.

---

- **Rundown** as a table: one row per title with its own style and theme, multiple selection, rows and columns to add, reorder, rename and remove.
- **Import** from CSV (comma, semicolon, tab), Excel `.xlsx` and Google Sheets or web CSV links; corrections made by hand stay when the source is read again.
- **Templates** made of layers (text, colour, image) with `{fields}`, rounded corners and opacity; seven preset templates.
- **Themes** with four colours, two fonts and a logo; six preset themes.
- **TAKE, Continue, Clear**, multi-step titles with a time per step and auto out; TAKE on the title on air updates it.
- Non-modal **Editor** with a preview drawn by OBS.
- OBS transition and duration, FlyingLayers included; with EasyMatrix titles go only to the right outputs.
- OBS hotkeys; Italian and English interface.
