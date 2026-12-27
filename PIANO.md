# PIANO — YASDE 2.2: decisioni e stato

Documento delle DECISIONI e dello STATO. Non è una cronaca: ciò che è già stato eseguito sta nel codice, nei manuali e nei test.

## 1. Che cos'è, e regole fisse

YASDE («Yet Another Samsung Dex Emulator») è un'app Linux (AppImage) con una sola finestra che è un desktop emulato: le app di un telefono Android 14+ girano come finestre interne. È un progetto nuovo e indipendente, senza legami con altri progetti o versioni; l'unica versione è la 2.1. Fonti di verità: `yasde-specification.md` e il mockup (`mockup/project/Main.dc.html`); le decisioni del committente scritte qui prevalgono dove vanno oltre o contro di essi.

Regole fisse (quelle già in `CLAUDE.md` non si ripetono):
- Funzioni, comportamenti e aspetto: quelli della specifica e del mockup, senza aggiunte, salvo le decisioni del committente elencate sotto. Dove la specifica parla di «riuso» si legge «comportamento da ottenere».
- Tutto il codice è nuovo. **C** sul PC, **Vulkan** per la grafica (PC con più di 10 anni fuori perimetro). Sul telefono il componente resta in Java, il più piccolo possibile: schermi virtuali e iniezione dell'input esistono solo come API Java di Android. Solo API di Android puro, nessuna dipendenza da un produttore.
- Tutto lo sviluppo (compilazioni, test, pacchetti) sul server di sviluppo, dentro un container podman con i dati in `/media/YASDE` (ambiente oggi eliminato: vedi «Stato»; si ricrea solo su richiesta del committente). Sul tablet restano i sorgenti, git e le prove a schermo.
- Nessuna build viene consegnata al committente senza prova e misura nel suo uso reale.
- Come si lavora: prima i contratti (header C e documento del protocollo PC↔telefono), poi il codice; un pezzo = una cartella = un agente; un «telefono finto» per provare i pezzi del PC senza il telefono vero; 4–6 `programmatore` sempre attivi; il `revisore` su ogni modifica; fine ondata = prova sul telefono vero. I tre freni veri del parallelo: le prove sul telefono (una alla volta, a volte serve la mano del committente), i pezzi delicati della sessione principale, la quota di utilizzo.
- Salvataggio del progetto: il repository pubblico `YASDE` su GitHub. Ogni lavoro approvato si registra con un commit e si invia subito, così il progetto si recupera per intero anche se il tablet va perso. L'AppImage e l'archivio dei sorgenti di terze parti di ogni versione si allegano alla release corrispondente del repository.
- Regola del committente (25 nov 2026): YASDE è un progetto nuovo, senza legami con altri progetti o versioni: nessun altro nome di prodotto e nessun accenno a «versioni precedenti» in app, jar, pacchetto, manuali, documenti, script, server. La fanno rispettare `pacchetto/dentro.sh` (ricerca su tutto il contenuto dell'AppImage, binari compresi, senza eccezioni) e `docs/sources/build.py --controlla` (pagina grezza, attributi e SVG incorporati). L'app usa solo `~/.config/YASDE` e `~/.cache/YASDE` e non migra niente; sul telefono riconosce e pulisce solo i propri file `yasde-…`; attrezzatura in `/media/YASDE`, immagini `yasde-sviluppo`, cache del tablet `~/.cache/yasde-sviluppo`, variabili `YASDE_*`.
- Regola del committente (23 nov 2026): mai aggiungere al sistema del committente voci di menu, lanciatori o file non richiesti.
- Restare concentrati sull'app (23 nov 2026): i lavori di contorno proseguono in silenzio.
- Principio sul telefono: nessun'altra prova sul volume del telefono del committente; i valori suoi (volume, tempo di spegnimento schermo) li imposta lui, YASDE non li scrive «per preparare» una prova.

## 2. Decisioni del committente

### 2.1 Collegamento e telefono
- **Associazione del telefono** (23 nov 2026): la schermata di associazione si fa per ultima; quando è il momento si prova PRIMA quella scritta nel progetto e solo se non va si ripiega su un'altra. È stata provata dal committente con il telefono vero partendo da un'installazione vuota: abbinamento con il codice riuscito al primo tentativo, chiusura pulita, riapertura con collegamento automatico senza codice. Non serve altro.
- **Primo avvio dell'AppImage** (23 nov 2026): doppio clic, installazione vuota in `~/.config/YASDE`, telefono abbinato al primo tentativo.
- **Pannello del telefono spento al collegamento** (24 nov): appena il collegamento è riuscito YASDE spegne da sola il pannello. Un solo tentativo: se il telefono rifiuta (bloccato, chiamata) non si insiste; allo sblocco o a fine chiamata vale la regola «in mano» (si spegne al primo input dal PC). Se al collegamento il telefono risulta già «in mano» non si spegne. Riaccensioni invariate. Solo lato PC (`src/shell/ossatura/sv_dati.c`).
- **Chiusura dell'ultima finestra** (23 nov): «quando si chiude l'ultima app in YASDE lo schermo del telefono viene riacceso» è un difetto. Vale la richiesta, non la specifica §4.7. Finché YASDE è collegata, chiudere l'ultima finestra NON riaccende il pannello; lo riaccendono solo l'utente (sblocco, interruttore «pannello fisico» del popup), una chiamata, la fine della chiamata, e la chiusura o la caduta di YASDE (ripristino, guardiano).
- **Telefono mai in blocco finché YASDE è attiva** (23 nov): «Quando YASDE è attivo deve impedire al telefono di andare in blocco schermo, tenere spento lo schermo ma il telefono sbloccato». Per tutto il tempo del collegamento il telefono non va in sospensione né in blocco per inattività; il pannello resta spento. Alla chiusura o caduta di YASDE tutto torna com'era (guardiano). Se l'utente blocca il telefono a mano (tasto di accensione) è una sua scelta e resta.
- **Tetto al «mai in blocco»** (23 nov): se il PC cade (per esempio il Wi-Fi si interrompe) senza chiudere YASDE, il telefono torna a bloccarsi da solo dopo 30 minuti senza segni di vita dal PC. Finché il PC è vivo e collegato non c'è limite (anche guardando un film senza toccare nulla): serve un segnale periodico «sono vivo» dal PC, indipendente dall'attività dell'utente.
- **«Trova il telefono» tolto da questa versione** (23 nov). Motivi misurati sul telefono: `AudioTrack` non si crea dal processo shell; il passaggio a «suona» fa alzare ad Android il volume salvato della suoneria da 0 a 1 senza ritorno; due prove hanno lasciato quel valore diverso. Il widget non si offre nel catalogo; lato telefono il comando è spento da una costante e non tocca nulla. Evoluzione futura, da riprendere con un telefono di prova che non sia quello del committente.
- **Volume e tempo di spegnimento del telefono** (24 nov): il tempo di spegnimento schermo l'ha messo il committente (chiuso). Il volume multimediale lo vuole a 15 su 15, lo imposta lui; noi non scriviamo il suo volume.
- **Resti e ripristini quando il debug cade**: la pulizia all'avvio del servizio successivo ESEGUE i ripristini pendenti e toglie i resti. Il committente ha dato il consenso a verificare in sola lettura che non restino file nostri nella cartella temporanea del telefono (verificato: nessun file e nessun processo rimasti).

### 2.2 Schermo, pannello e blocco
(vedi anche 2.1: pannello spento al collegamento, chiusura dell'ultima finestra, telefono mai in blocco con tetto di 30 minuti)
- Il pannello fisico si riaccende solo per: utente (sblocco, interruttore del popup), chiamata, fine chiamata, chiusura o caduta di YASDE.
- Con il telefono «in mano» (regola della specifica) il pannello si rispegne al primo input dal PC.

### 2.3 Finestre e ridimensionamento
- **Densità: regola unica come DeX** (23 nov). Misurato con DeX attivo: il desktop è disegnato a 160 dpi (2560×1080) per tutte le finestre. Regola automatica unica per ogni finestra di app: flusso = pixel fisici del contenuto (1:1), densità = 160 × scala del PC (a scalini di 20, mai sopra quella del telefono); niente soglia né isteresi. Questa regola sostituisce la «modalità tablet» con soglia provata in precedenza (finestre piccole con la densità del telefono, grandi con densità abbassata): provata dal vivo la modalità tablet (un browser ingrandito come in DeX), il committente ha visto le app «al doppio»; da qui la regola unica. Resta la densità fissa scelta dall'utente (manopola della specifica 4.4). Da giudicare dal vivo: nitidezza dei testi nelle finestre a forma di telefono; grandezza dei testi (DeX usa il 90%: decide il committente dopo la prova).
- **App che non si possono ridimensionare** (23 nov): la finestra di un'app che non supporta il ridimensionamento NON cambia le sue dimensioni. Resta a forma di telefono: niente ridimensionamento dai bordi, niente ingrandimento, niente aggancio che la allarghi; si può spostare, ridurre e chiudere. Motivo: un'app solo verticale agganciata a metà schermo veniva disegnata da Android in una colonna al centro con bande nere. Da fare: riconoscere il caso anche quando l'app lo impone a programma avviato (e capire perché una certa app non era stata riconosciuta).
- **Principio** (23 nov): «le app non ridimensionabili restano tali, ma vengono riproporzionate in base allo schermo»: qualunque schermo si usi, YASDE deve funzionare bene. Regola: un'app non vede mai meno punti di larghezza di un telefono; sotto quella larghezza la densità scende in proporzione (flusso sempre 1:1 con i pixel dello schermo). Da provare dal vivo su uno schermo piccolo e a scala 125%/150% prima del rilascio.
- **Misura predefinita delle finestre a forma di telefono e dello specchio** (23 nov): «meglio fare un po' più grandi». Diventa quella dello schermo del telefono in punti (1080×2340 a 450 dpi = 384×832: 1 punto = 1 pixel, come in DeX), limitata all'area disponibile; sostituisce il 296×470 del mockup.
- **Finestre oltre i bordi** (23 nov): una finestra si può già trascinare in parte oltre il bordo destro/sinistro; stessa cosa verso il BASSO («così la si può mettere da parte»), fino a lasciare visibile la sola barra del titolo; in alto mai (il titolo deve restare afferrabile).
- **Specchio dello schermo**: a forma fissa, non ridimensionabile (la regressione segnalata dal committente va tenuta corretta).
- **Voce «Compatibilità»** (23 nov): nel menu della finestra di un'app, una voce che l'utente attiva per le app che si disegnano rimpicciolite; ricordata per app (per pacchetto, nel profilo del telefono). Con la voce attiva l'app si apre con la densità vera dello schermo del telefono e il flusso scalato di conseguenza; la sessione si riapre al cambio. Tutte le altre app restano con la regola automatica. Nessun riconoscimento automatico. Causa accertata del difetto: finestra, attività e processo vedono la densità dello schermo virtuale, ma l'app usa la densità dello schermo vero (450): contenuto ridotto del rapporto densità virtuale/450 (0,357 a densità 160; 0,257 a densità 116). Il caso (un'app di climatizzazione) compare distorto anche su DeX: è un limite dell'app, e la voce è una cosa che YASDE fa in più di DeX.
- **Nome dell'app nelle finestre strette**: nelle finestre strette il nome dell'app non compare (accettato dal committente).
- **Larghezza minima delle finestre 288** (scostamento dal piano: i sette pulsanti da 30 non ci stavano nei 240).
- **Provato dal vivo su un secondo schermo** (23 nov): il committente ha usato l'AppImage anche sullo schermo del tablet, oltre al monitor esterno: «funziona bene». La regola automatica della densità si adatta (finestra a 280 × 608 con densità 116 letta dal telefono).

### 2.4 Audio e volume
- **Volume della barra predefinito 100%** (24 nov): il cursore del volume di YASDE (guadagno sul PC, in basso a destra) parte dal massimo invece che dal 60%; poi vale l'ultimo livello scelto, salvato nel profilo. Sul telefono non cambia nulla. Il mockup dice ancora 60: vale la decisione del committente.
- **Audio nella registrazione di una finestra**: in questa versione si registra solo il video (il pezzo che scrive il file, `src/video/cattura.h`, accetta già una traccia audio Opus; manca il passaggio dei pacchetti audio). Vedi «Rimandato».
- Provato dal vivo (23 nov): audio e video sincronizzati in un video in streaming a 1440p fluido, audio riprodotto dal monitor collegato al tablet.

### 2.5 Desktop, barra, drawer, widget
- **Richieste dopo la prima prova dell'app intera** (23 nov, valgono come decisioni anche oltre la specifica): (1) sfondo: più colori tra cui scegliere (tavolozza più ricca, oltre al selettore libero); (2) sfondo: poter navigare tra le cartelle del telefono per scegliere un'immagine precisa, non solo le «Recenti»; (3) barra: poter fissare un'app sulla barra (resta anche quando non è aperta), per telefono; (4) barra: clic destro sull'icona di un'app → menu con «Chiudi app» (e fissa / togli dalla barra); (5) barra: icona del volume e orologio più grandi, coerenti con gli altri elementi; (6) barra: clic sull'orologio → calendario.
- **Widget del catalogo iniziale**: Orologio, Stato del telefono, Notifiche, Memoria, Calendario (misurati leggibili sul telefono di prova). «In riproduzione» entra solo dopo una prova con una riproduzione vera. Note rapide dopo, ad app funzionante (il Meteo è stato poi fatto: vedi sotto).
- **Nuovi widget chiesti** (23 nov): i widget attuali piacciono. Da fare subito («quelli fattibili con poco»): calendario completo (griglia del mese + impegni del giorno, sola lettura), prossima sveglia, batteria in dettaglio, interruttori rapidi (suoneria/vibrazione/silenzioso, Non disturbare, torcia), app frequenti, trasferimenti recenti. «Trova il telefono» è stato tolto (vedi 2.1). Da VALUTARE (fattibilità con Android puro, senza root): musica in riproduzione, chiamate recenti, rete. Note rapide resta in programma.
- **Più stili per i widget** (23 nov): «mancano solo un bel po' di orologi accattivanti, calendari, ecc.». Orologio (lato PC): digitale attuale, analogico classico, analogico essenziale, a palette, testuale, doppio fuso. Calendario: oggi, mese, settimana, agenda dei prossimi giorni. Lo stile si sceglie dal menu del widget e si ricorda nel profilo. Fondo semitrasparente e stile comuni a tutti (piacciono al committente). Il widget Memoria mostra la suddivisione per tipo (una riga a misura media, fino a quattro a misura grande) solo per le categorie che il telefono sa leggere.
- **Meteo** (23 nov): località presa dal telefono; previsioni da un servizio web gratuito, scelto leggendo le condizioni d'uso aggiornate: Open-Meteo (gratuito, senza registrazione né chiave personale nel repository pubblico, uso non commerciale consentito, obbligo di citare la fonte, limiti di richieste); dicitura sempre visibile «Dati meteo di Open-Meteo.com» con link accanto al widget. NESSUN dialogo di consenso («Perché serve un consenso? Io credo di no»): aggiungere il widget basta; il comportamento si descrive nel manuale. Città scritta a mano quando il telefono non dà la posizione: sì. Nome della località nel widget: sì. Più stili (essenziale, oggi, prossimi giorni, ora per ora). Se il servizio non risponde: «non disponibile».
- **Precisione della posizione del Meteo** (23 nov): l'arrotondamento a 2 decimali (circa 1,1 × 0,8 km) gli pare troppo grossolano, perché nella stessa città le condizioni meteo cambiano da un quartiere all'altro: vuole circa 500 m. La posizione del telefono si arrotonda, sempre sul telefono, al multiplo più vicino di 0,005° (circa 555 m nord-sud, circa 415 m est-ovest a una latitudine italiana). La posizione precisa non lascia il telefono; nulla su disco né nei log; nessun collegamento finché non c'è un widget Meteo sul desktop.
- **Drawer (launcher) ridotto** (24 nov, schizzo approvato): riquadro centrato, circa il 60 % della larghezza del desktop (fra 480 e 960 px) e al massimo il 76 % dell'altezza sopra la barra (nel piano iniziale 70 %: vale 76, la proporzione dell'anteprima approvata), ricerca in alto, griglia che scorre in verticale; icone 60 px con più spazio (colonne larghe ~112 px, 28 px fra le righe); numero di colonne calcolato dalla larghezza; clic fuori lo chiude. Nessun cambiamento a ricerca, trascinamento sul desktop, menu contestuale, tastiera. Sostituisce le misure della specifica (bordi a 24 px). Confermato dal vivo.

### 2.6 Aspetto «vetro» e icone
- **Finestre interne «Vetro liquido» con controlli «Solo glifi»** (24 nov), dal documento di design del committente (il suo blocco CSS è la fonte di verità dei valori): pannello di vetro chiaro, angoli 24 px, bordo e filo di luce, ombra lunga, titolo alto 50 px a sinistra, controlli tondi da 30 px a distanza 4 px senza forma a riposo (stati riposo / hover / premuto con scala 0,92 / chiudi corallo / fuoco da tastiera, transizione 0,15 s). Solo finestre interne in questa fase. I sei controlli restano tutti nella barra (indietro, screenshot, registra, minimizza, ingrandisci, chiudi), tutti nello stile «solo glifi». Simboli a spigoli vivi (scelto dal committente). Icona «ripristina»: NO. Stati proposti dal documento e accettati: finestra ingrandita/agganciata (raggio 0, niente ombra), non attiva (riempimento e simboli attenuati), pulsante non disponibile (35 %, niente hover).
- **Sfocatura** dietro il titolo delle finestre: riempimento `rgba(255,255,255,0.58)` con sfocatura 26 px e saturazione 1,6 di ciò che sta dietro, limitata al rettangolo arrotondato. Accesa solo se disegna la scheda grafica.
- **Vetro sul resto del desktop** (24 nov, «finisci il punto 3»), come il suo esempio: barra in basso di vetro SCURO (fondo `rgba(8,24,40,0.42)`, sfocatura 20 px, saturazione 1,4) con testo bianco; drawer, popup di sistema (volume, telefono, notifiche), pannello dei trasferimenti, menu contestuali, dialoghi (sfondo, widget, luogo del meteo), avvisi a comparsa, widget del desktop e scheda «Connect your phone» di vetro CHIARO (velo bianco 58 % sulla sfocatura 26 px / 1,6; bordo chiaro, filo di luce, ombra lunga), testo `#10202E` / `#2F4558`, accento `#1F7A8C` con testo bianco. **Sfondo predefinito invariato.** Restano scuri: il velo di blocco / connessione persa a tutto schermo, la barra del titolo della finestra del PC, il contenuto delle app. Senza scheda grafica (disegno via processore): niente sfocatura, fondi quasi opachi (chiaro `rgba(233,238,241,0.94)`, barra scura 0,95); mai un velo trasparente senza sfocatura. Il mockup non vale più per i colori della shell (resta per la disposizione).
- **Icone delle app dal tema Kora** (24 nov): launcher, desktop e barra mostrano l'icona Kora (GPL-3, SVG) quando esiste per quell'app Android; per le altre resta l'icona che manda il telefono (e, se manca anche quella, il quadratino con le iniziali). Kora inclusa come FILE SEPARATI nell'AppImage, con licenza e crediti; niente nel programma né nel repository. Il committente ha scelto la versione «Kora dove esiste, telefono per le altre» accettando lo stile misto; giudicato dal vivo: icone miste «molto ben armonizzate», con un tocco di originalità; stile misto CONFERMATO. Richiesta generale: «fare un lavoro come si deve fino in fondo».
- **Stile misto e giudizio generale dal vivo** (24 nov): «il prodotto viene su bene».

### 2.7 Input e mouse
- **Zoom nelle app** (23 nov): **Ctrl + rotella su/giù = zoom avanti/indietro** (pizzico simulato nel punto del puntatore), per le app che non reagiscono alla rotella semplice (mappe, foto, documenti). Funzione nuova rispetto alla specifica.
- **Tasto destro e tasto centrale** (24 nov, confermato a schermo): scostamento voluto dalla specifica «mouse = un dito», che vale per il sinistro; destro e centrale sono veri pulsanti del mouse nelle finestre delle app (menu sul link, nuova scheda in un browser come con DeX). Fuori dal contenuto niente cambia; un secondo tasto annulla il gesto in corso. Protocollo invariato.

### 2.8 File e screenshot
- Screenshot e registrazioni in `<Immagini>/YASDE` (senza numero di versione).
- La registrazione di una finestra, in questa versione, è solo video.
- Trasferimento file e selettore cartelle come da specifica (F-09); coda dei trasferimenti con annullamento.

### 2.9 Manuali
- Due manuali in inglese, generati: `docs/User Manual.html` e `docs/Technical Manual.html`, pagine HTML uniche e autosufficienti prodotte da `docs/sources/build.py` a partire da un file Python per capitolo (`docs/sources/user/chNN_*.py`, `docs/sources/technical/chNN_*.py`), con stile e script comuni (`style.css`, `manual.js`); formato indicato dal committente: stesso stile e formattazione dei suoi manuali. Immagini del manuale utente: schermate generate con il telefono finto del progetto (scelta del committente), rifatte con `docs/sources/img/fai-schermate.sh` dopo `strumenti/prova.sh veloce`.
- Si descrive SOLO ciò che YASDE fa davvero: ogni affermazione si verifica sul codice, sulle tabelle `data/en` (etichette citate esattamente) e sul protocollo; ciò che non è provato dal vivo non si dà per certo. Dati finti nelle immagini e negli esempi (`R5CT0000000`). Dicitura «Independent project, not affiliated with Samsung» nei due manuali. Licenza non citata finché non è decisa.
- I manuali seguono sempre il codice, mai il contrario; il manuale tecnico descrive in dettaglio l'accelerazione hardware e anche il caso senza scheda.
- Il manuale riporta i comportamenti decisi: Meteo (nessun consenso, dicitura), drawer ridotto (le misure della specifica sono sostituite), vetro, icone e crediti.

### 2.10 Pacchetto
- AppImage unica `YASDE-2.1-x86_64.AppImage`; FFmpeg incluso; Kora come file separati (tabella `data/icone-kora.txt`, passo `pacchetto/icone-kora.sh` con commit fissato: prende SOLO le icone citate, le converte in PNG 128×128 così il programma non ha bisogno di una libreria SVG in più, e mette in `usr/share/yasde/icone-kora/` accanto gli SVG originali, il testo della GPL-3 e un file di crediti: autore, indirizzo, commit). Crediti anche nella pagina delle licenze generata dal pacchetto.
- **Licenza di YASDE** (25 nov 2026): libera, «chiunque può usare, modificare e ridistribuire il prodotto, ma non rivenderlo». Scelta dal committente tra due formulazioni: licenza MIT con la condizione «Commons Clause» (testo ufficiale, non modificato), preferita a una licenza «solo uso non commerciale» perché quest'ultima avrebbe vietato anche l'uso in azienda. Titolare indicato nel file `LICENSE`: nome e cognome del committente, per sua scelta (è l'unico punto del repository in cui compare).
- Controlli del pacchetto (`dentro.sh`): nessun riferimento a versioni precedenti o altri prodotti in nessun file, nome, jar o eseguibile.
- L'AppImage ha libfuse3 dentro e chiede solo `fusermount3`/`fusermount`.
- Ordine di fine lavori: `tutto`, `veloce`, schermate di tutti i manuali, AppImage di prova.

## 3. Decisioni tecniche prese dalla sessione principale

### Architettura e lavoro
- Contratti prima del codice; un pezzo = una cartella = un agente; un solo OK per ondata, non per pezzo. Nota sulla specifica («non iniziare la shell prima della Fase 0»): la grafica della shell ha aspettato le misure; sono partiti prima solo pezzi di pura logica.
- Questa cartella è il repository: ramo `main`, storia nuova dal 25 nov 2026, remoto `origin` = repository pubblico `YASDE` su GitHub. I commit portano come autore l'indirizzo «noreply» di GitHub, non quello personale.
- Sul documento di design delle finestre: i tre livelli e il protocollo Wayland riguardano la finestra del PC, che non si tocca; dietro una finestra interna c'è roba disegnata da noi e GTK è dentro l'AppImage (≥ 4.14), quindi l'aspetto è lo stesso su ogni distribuzione: niente prove su quattro desktop.
- I numeri di versione di protocollo, configurazione e formati su disco e le versioni delle librerie NON sono la versione del prodotto e non si toccano: cambiarli romperebbe la compatibilità col telefono o con la configurazione salvata.
- Architettura della shell (misura che la sostiene, tablet, video registrato, 15 s per prova: GTK4 che disegna tramite Vulkan con le immagini passate senza copie, 3 finestre a 59 fotogrammi al secondo regolari; con il disegno predefinito (GL) 54 anche con 5 finestre; copiando le immagini 27 con 3 finestre): (1) finestra dell'app, controlli (barra, launcher, menu, pannelli, testi) e accessibilità li dà **GTK4**, in C, con il disegno a **Vulkan**; niente compositore Vulkan nostro; (2) il video di ogni app arriva dalla decodifica come immagine già nella memoria della scheda grafica e si mostra **senza copie**, mai la via con copia; (3) un thread per ricevere e decodificare ogni flusso, un solo thread grafico; la finestra in primo piano ha la precedenza, le altre perdono fotogrammi prima di lei, mai risoluzione; (4) FFmpeg confinato in `src/video/`, GTK confinato in `src/shell/`.
- Pezzi della shell (un agente per pezzo): ossatura (finestra principale, avvio, velo di blocco e riconnessione), superficie video, finestre interne, barra, launcher, desktop (sfondo, icone, widget, menu), trasferimento file e selettore cartelle, area di sistema (notifiche, stato del telefono, volume).

### Decodifica video
- Strada A (scelta il 23 nov, dopo una misura sul tablet, dove la decodifica Vulkan è spenta di fabbrica nel driver): Vulkan disegna e compone; la decodifica H.264 la fa FFmpeg. Ordine automatico: VA-API (senza copie) → Vulkan solo dove VA-API manca (con copia: limite noto) → processore. L'interruttore per misurare le vie (`--via`) esiste solo negli strumenti, non nell'app.
- Committente: «sempre accelerazione hardware». La decodifica col processore resta SOLO come rete di sicurezza nei tre casi in cui la scheda non è utilizzabile (nessuna via si apre; GTK rifiuta il DMA-BUF; la via hardware si rompe a metà), con prestazioni degradate accettate. Quando scatta: avviso a schermo in inglese (9 s, una volta per collegamento) e riga di registro con la via reale; ricreazione una sola volta del decodificatore quando la scheda rinuncia a metà.
- FFmpeg da rivalutare in futuro (nota del committente): per questo resta confinato in `src/video/`.

### Densità, finestre, telefono
- Misure nel contratto `src/finestre/finestre.h`: `PH_FIN_TITOLO_H` 50, `PH_FIN_PULS` 30, distanza 4, margini 22/14; simboli (linea 10, quadrato 10, croce 13) in `src/shell/comune/stile.c`, senza cambiare i nomi del contratto.
- Finestra non attiva (regola in vigore nel CSS): con la sfocatura il velo sul titolo è al 58 % se attiva e al 42 % se non attiva; senza sfocatura il riempimento è lo stesso quasi opaco (94 %) per attiva e non attiva, e cambia solo l'ombra, più leggera nella non attiva.
- Meccanismo del vetro in `src/shell/comune/vetro.c` (`ph_shell_vetro_registra/_proprio/_togli/_attivo/_per_renderer/_decidi` in `shell.h`): la radice a strati, prima di disegnare lo strato con un widget registrato, disegna dietro di lui (ritagliato sul rettangolo arrotondato) ciò che sta sotto, sfocato e saturo, con `GtkWidgetPaintable`; le finestre si ritraggono dai loro figli per non annidare sfocature; accensione con `GskGL/Ngl/VulkanRenderer`, variabile `YASDE_SFOCATURA=0/1` per forzarla; la radice prende la classe `ph-vetro-attivo`. Il vetro delle finestre resta in `finestra_app.c`.
- Tema in `src/shell/ossatura/base.css`: variabili `--ph-vetro-*`; classi `ph-vetro-chiaro` / `ph-vetro-scuro` / `ph-vetro-attivo`; variabili ridefinite nel chiaro; nuove `--ph-errore`, `--ph-avviso`, `--ph-accento-testo`, `--ph-su-accento-spento`. Regola «nessun colore a mano nei CSS dei pezzi» con rilevatore unico `src/shell/prova_css.h`.
- Punto unico delle icone: `ph_srv_icona` in `src/shell/comune/servizi.c`. Contratto dei file: cartella `YASDE_ICONE_KORA` oppure `$APPDIR/usr/share/yasde/icone-kora` con `tabella.txt` e `<nome>.png` 128×128; sorgenti SVG in `sorgenti/`, licenze in `usr/share/doc/licenses/`. Tabella nostra `data/icone-kora.txt`: una riga `pacchetto Android → nome icona` solo per corrispondenze certe. Se la cartella manca (prove, sviluppo) tutto come senza Kora; tabella malformata o file mancante → icona del telefono, nessun errore.
- Zoom Ctrl+rotella, tasto destro/centrale: sul telefono la sequenza si sceglie in `Gesti.eventiMouse` (DOWN, BUTTON_PRESS, MOVE, BUTTON_RELEASE, UP; in annullamento solo CANCEL).

### Da confermare con il committente
- «Rilascia per inviare al telefono» resta un velo scuro (non vetro chiaro a tutto schermo).
- Sfondo predefinito invariato (sua scelta, già detta).

## 4. Limiti noti e cose mai provate dal vivo

### Mai provato sul telefono vero (da vedere a schermo)
- L'AppImage corrente col telefono vero (cambiano solo: niente migrazione, nome della cartella degli screenshot, un messaggio d'errore).
- Controllo di chi si collega al servizio (`Pari`): se sul telefono adb non risultasse uid 2000, YASDE non si collega (riga «collegamento rifiutato (uid …)»).
- Pulizia dei resti all'avvio: verificata in sola lettura; la pulizia che ESEGUE ripristini pendenti non è stata vista in azione.
- Telefono tenuto sveglio (wake lock dal saluto, rilasciato a telefono bloccato, tetto 30 minuti senza PRESENZA): script di prova `telefono/pannello/prove/prova_sveglio.py 1|2|3` (uno alla volta, telefono sbloccato, YASDE chiusa, nessun resto; servono i due jar in `~/.cache/yasde-sviluppo/pannello/`); la riga del codice di uscita non è stata riconfermata dal revisore.
- Voce «Compatibilità» con un'app che si disegna rimpicciolita: basta il cambio a caldo o serve riaprire l'app?
- Meteo con dati veri (prima richiesta a Open-Meteo, posizione a passi di 0,005°) e ricerca di una città a mano.
- Pausa e ripresa di un flusso; HiDPI; cinque app davvero attive; colori delle immagini da guardare a occhio.
- Pannello che non si riaccende alla chiusura dell'ultima finestra; motivo 6 dopo un'assenza; pannello spento al collegamento.
- Associazione: codice sbagliato, codice incollato con spazi, autorizzazione revocata dal telefono, debug senza fili spento/riacceso ad app aperta.
- Icone Kora a schermo con le app vere; sfocatura con app vere; hover, premuto, chiudi corallo, fuoco da tastiera (Tab oggi va al telefono); drawer con tutte le app. Misura della sfocatura solo col telefono finto.
- Tasto destro/centrale: nessuna prova automatica vede BUTTON_PRESS/RELEASE arrivare a un'app (`dumpsys input` mostra solo MOUSE/FINGER); da vedere menu sul link e nuova scheda, centrale annullato che non apre il link, nessun puntatore di Android nel video, pulsante giusto riportato da GTK con un mouse vero.
- Da provare dal vivo: schermo piccolo e scala 125%/150% (principio delle app riproporzionate); altro PC (per le vie di decodifica diverse da VA-API serve un PC con Vulkan Video).
- Mai visti a schermo (schermo invisibile): sfondo bianco/nero puri sotto barra e drawer, errore nella scheda di connessione, widget meteo con le icone nuove (il revisore sospetta un difetto preesistente nella luna), hover/fuoco/disabilitato.

### Limiti noti del codice
- Pannello spento al collegamento: senza test la rilettura dello stato dopo un rifiuto.
- Manuale tecnico, cap. 8: gli ultimi tre ritocchi non sono stati riletti dal revisore.
- Video: a schermo del telefono spento il video è sceso a 25 fotogrammi al secondo in una prova (60 ottenibili; causa nel pezzo video o nel modo di scorrere della prova): problema aperto, da chiudere.
- 1:1 a scala frazionaria del PC (125%, 150%): l'immagine non è esattamente 1:1 perché la misura del widget è arrotondata a pixel logici interi (1000 px fisici a 1,5 → 667 logici = 1000,5 fisici). Per il vero 1:1 la superficie deve disegnare la texture in un rettangolo di misura non intera (`utile/scala`) dentro la sua allocazione: piccola aggiunta a `superficie.h`, da fare prima del rilascio. A scala 1 e 2 il problema non c'è.
- Passaggio diretto del video allo schermo (offload): sul tablet (GTK 4.18.6, schermo vero, `GDK_DEBUG=offload`, anche `force-offload`, renderer Vulkan e GL) GTK non scrive mai «Attaching … GdkDmabufTexture»; le texture sono DMA-BUF (0 rifiuti) e il video arriva alla scheda senza copie in memoria, manca solo l'ultimo gradino; non dipende dal nostro albero di widget (il prototipo `strumenti/prototipo-gtk.c` ha lo stesso esito). Da capire prima del rilascio: tablet/compositore o regola di GTK. Indizio: angoli arrotondati + ritaglio (`finestra-app.css`, `GTK_OVERFLOW_HIDDEN`) lo impedirebbero comunque. Non urgente: la fluidità misurata è già senza questo gradino.
- Finestre «a grandezza di telefono» su aree basse (per esempio 1366×768 o YASDE rimpicciolita): la finestra si riduce in proporzione e l'app vede meno punti (circa 286 di larghezza; 240 al minimo); il rimedio è il principio delle app riproporzionate (sezione 2.3), da provare dal vivo.
- Decodifica Vulkan (usata solo dove VA-API manca): i fotogrammi sono copiati in memoria (`esporta.c`, `PH_ESPORTA_RIPIEGO`): limite noto, da togliere prima di una distribuzione larga; sul tablet del committente si usa VA-API, quindi non lo vede.
- Pannello: il tempo di inattività previsto dalla specifica 4.7 e da `docs/protocollo.md` §2.9 per rispegnerlo NON esiste nel codice: si rispegne solo al primo input dal PC con il telefono «in mano».
- Sincronia audio/video non attiva: `ph_audio_tempo_telefono_us` non usata dalla shell, i fotogrammi si mostrano appena arrivano.
- Documenti da allineare: `docs/protocollo.md` non cita i limiti di `VIDEO_APRI` imposti da `Video.java` (dpi 40–1000, bitrate, fps); commento vecchio in `Pannello.java:32` (il wake lock parte dal saluto, non dall'avvio); `adb.h` cita il formato `adbkey` ma il file è `chiave.pem`; la specifica parla di due guardiani, il codice ne ha uno (`Custode`); l'evento 3 di `VIDEO_EVENTO` è nel protocollo ma il telefono non lo manda mai; `pacchetto/LEGGIMI.md` (riga 169 circa) cita ancora `libfuse.so.2` mentre l'AppImage ha libfuse3 dentro.
- Telefono (codificatore): il codificatore di ripiego (`createEncoderByType` in `Codificatore.java`) non è controllato come hardware e profilo/livello/modo del bitrate non sono impostati; il nome del codificatore scelto non arriva mai al PC; a decodificatore hardware rotto a metà flusso il decodificatore non viene sostituito; `ph_decodifica_vulkan_di_fabbrica` crea una `VkInstance` a ogni decodificatore; lo spazio dei colori verso GTK c'è solo con GTK ≥ 4.16; il programma non imposta mai il renderer di GTK.
- Decodificatore software: se anche la sua creazione fallisce (memoria finita) ogni riprova rifà «hardware → ripiego → software» con righe di registro ripetute ogni ~50 ms (nota non bloccante del revisore).
- Resti sul telefono quando il debug cade: causa probabile (non riprodotta): al riavvio di adbd (debug senza fili spento/riacceso) init uccide tutto il gruppo, servizio E guardiano: nessuno ripristina; un processo nostro non può sopravvivere (serve root). Da verificare sul telefono se spegnere e riaccendere il solo debug senza fili riavvia davvero adbd. Un guardiano vecchio con lo stesso pid del servizio nuovo, non eseguito in quell'avvio, viene sovrascritto (da rinominare); avvisare il PC di un ripristino mai eseguito (contratto).
- Vetro: dietro una superficie si vede solo ciò che sta negli strati sotto (un'icona sotto un widget resta nitida; dietro la scheda di connessione la sfocatura è calcolata e coperta); col velo al 58 % sopra sfondi molto scuri o chiari i testi secondari perdono contrasto e la barra scura su sfondo bianco diventa grigia; senza prova: renderer vero su scheda grafica (solo la funzione pura), le due guardie del vetro delle finestre, `vetro_catena == 0`, uno strato lontano, un caso nuovo di `prova_vetro.c` non mutato; un ridisegno della barra del titolo dopo la pausa non riprodotto isolato.
- Misura della sfocatura (tablet, telefono finto, 4 finestre video a 60/s in cascata, Vulkan), disegno mediano / 95° percentile: senza sfocatura 5,1 / 7,2 ms; solo finestre 7,1 / 10,0; drawer aperto sopra 8,5 / 12,8; nessun fotogramma perso; processore del programma circa +50 %.
- Drawer: il fallimento della prova sotto carico visto una volta in `tutto` resta un'ipotesi (scadenza corta; la prova stampa i valori); caso senza scorrimento non provato a schermo; barre di scorrimento non sovrapposte non provate. Con molte app si scorre di più; su finestre piccole (640 px) il 60 % è stretto (da cui il minimo 480).
- Kora: 104 app invece delle 150–200 previste (il tema non ha le altre); 4 pacchetti in tabella non verificabili sul Play Store; un'app che cambia icona sul telefono continua a mostrare quella Kora; le icone ritraggono marchi di terzi, come già quelle del telefono.
- Licenza: GPL-3 su file separati con sorgenti e crediti è la prassi dei temi di icone; la licenza di YASDE (MIT con Commons Clause) vale solo per il codice di YASDE, i componenti di terze parti tengono la loro. Nessuno di noi è un legale.
- Rischi di sempre: integrazione dei pezzi (contromisure: contratti scritti prima, telefono finto, prova col telefono vero); abbinamento ADB (protocollo poco documentato, si ricava da AOSP letto come documentazione, mai copiato); C (memoria a mano: i test girano con i controlli di memoria attivi); il titolo più alto delle finestre toglie 18 px e sposta i calcoli di dimensione del flusso; il vetro chiaro accanto a barra e pannelli scuri è scelta del committente, da giudicare a schermo.
- Prove: mutazioni solo in una copia dell'albero; telefono ritrovato in rete con `~/.cache/yasde-sviluppo/strumenti/cerca` (copia di `src/scoperta/cerca`) e poi `adb connect`; prove con schermo attive (immagine `yasde-sviluppo:schermo`, broadway anche in `tutto`).
- Difetto in correzione/da verificare: numeri con decimali (e forse date) presi dalla lingua del PC invece che da quella dell'app («40,0 MB» in interfaccia inglese; `GDK_DPI_SCALE` con la virgola su PC italiani): corretto; la schermata `transfer-list.png` va ricontrollata.

## 5. Punti aperti (aspettano il committente)
1. **Licenza dentro il pacchetto**: il file `LICENSE` oggi sta nel repository, nel `README.md` e nei manuali, ma NON dentro l'AppImage 2.1 già costruita (scelta del committente: non ricostruirla ora). Alla prossima costruzione va aggiunto alla cartella `usr/share/doc/licenses/` del pacchetto: `pacchetto/costruisci.sh` oggi manda al server solo `pacchetto/` e la tabella delle icone, quindi va mandato anche `LICENSE`, e `pacchetto/dentro.sh` deve copiarlo e controllare che ci sia.
2. **Release 2.1 su GitHub**: pubblicata il 25 nov 2026 (vedi «Sito di YASDE»).
3. **Specifica**: descrive ancora il progetto come scritto in Rust e con interfaccia in italiano e inglese, mentre YASDE è in C e solo in inglese: allinearla o lasciarla come documento di progetto, decide il committente.
4. **Giudizi sull'aspetto, dal vivo**: fluidità della sfocatura con più app e leggibilità delle scritte piccole; eventuale velo più coprente (70–75 %) se la leggibilità su sfondi estremi non lo convince; se estendere ancora il vetro; nitidezza e grandezza dei testi con la regola unica di densità (DeX usa il 90%); nome dell'app che non ci sta nelle finestre strette (accettato: da riconfermare solo se dà fastidio).
5. **Prova dal vivo** della nuova AppImage col telefono vero.
6. **Cartelle del committente fuori dal progetto** (copie di lavoro, due copie della specifica, cartelle di immagini e di screenshot): NON toccate per sua indicazione; decide lui che farne.
7. **Idee del committente** da mettere a fuoco: «un paio di idee», cioè l'aspetto grafico e l'abbandono di FFmpeg (vedi «Rimandato»).
8. **Icona di YASDE**: non ancora fatta.
9. **Tabella dei telefoni testati** (fase 6 della specifica): non fatta; profilo per telefono presente, tabella no.
10. **Altro PC**: provare YASDE su un PC diverso dal tablet (altre vie di decodifica, scala frazionaria).
11. **Ridurre ciò che YASDE modifica in modo duraturo sul telefono**, preferendo ciò che Android annulla da solo alla morte del processo: timeout dello schermo al massimo (da togliere se il wake lock basta: da misurare sul telefono), volume multimediale al massimo (misurare se la cattura dell'audio funziona senza), frequenza minima (valutare se rinunciarci): da decidere.
12. **1:1 esatto a scala frazionaria e passaggio diretto del video allo schermo (offload)**, oggi tra i limiti (sezione 4) con «da fare prima del rilascio»: da decidere col committente se farli ora o rinviarli.

## 6. Rimandato alla prossima versione
- Aspetto grafico (idea del committente) e abbandono di FFmpeg (già previsto come possibilità: FFmpeg è confinato in `src/video/`).
- Controllo che il codificatore scelto sul telefono sia hardware (e segnalazione se non lo è).
- Togliere le copie dalla via Vulkan (da ripensare insieme all'abbandono di FFmpeg).
- Tempo di inattività per rispegnere il pannello (specifica 4.7).
- Sincronia audio/video.
- Audio nella registrazione di una finestra (manca il passaggio dei pacchetti audio al pezzo che scrive il file).
- Widget Note rapide (dopo che l'app funziona) e i widget da valutare (musica in riproduzione, chiamate recenti, rete).
- «Trova il telefono» (da riprendere con un telefono di prova diverso da quello del committente).
- Gli altri «da valutare» elencati nei limiti (codificatore di ripiego, nome del codificatore al PC, decodificatore da sostituire a metà flusso, `VkInstance` per decodificatore, spazio dei colori con GTK < 4.16, renderer di GTK mai impostato).
- Eventuale cornice comune per le icone fuori da Kora (alternativa scartata dal committente, che ha preferito lo stile misto).

## 7. Stato (25 nov 2026, mattina)
- **Consegnato:** `~/YASDE-2.1-x86_64.AppImage` e i due manuali in `docs/` (rigenerati con le schermate nuove, `--controlla` pulito). L'AppImage è quella costruita il 25 nov alle 07:56; è stata aperta e controllata: zero occorrenze di nomi o versioni non voluti nei file, nei nomi, nel jar e nell'eseguibile.
- **Git:** tutto il progetto è nel repository pubblico `YASDE` su GitHub (ramo `main`); fuori dal repository restano solo l'AppImage e l'archivio dei sorgenti di terze parti, allegati alla release 2.1 (pubblica).
- **Fatto e approvato dal revisore (codice, prove, manuali):** finestre «vetro» con controlli «solo glifi»; sfocatura dietro il titolo; icone Kora per 104 app; drawer ridotto; vetro su barra, drawer, popup, pannelli, menu, dialoghi, avvisi, widget e scheda di connessione; tasto destro e centrale del mouse; ombra delle icone sul desktop senza alone (confermato a schermo); regola del progetto nuovo applicata (telefono: approvato; PC, pacchetto e documenti: approvati dopo tre giri).
- **Verificato a macchina:** `tutto` 75 OK / 4 attesi / 0 falliti, `veloce` e `telefono` a `uscita 0`; manuali rigenerati e `--controlla` pulito; schermate rifatte con il disegno su scheda grafica; AppImage costruita con tutti i controlli del pacchetto.
- **Visto a schermo dalla sessione principale** (schermo invisibile, Vulkan): desktop, drawer (anche sopra 4 finestre), popup di sistema, trasferimenti, dialoghi, menu, scheda di connessione, percorso senza sfocatura.
- **Server di sviluppo vuoto (25 nov 2026):** per ordine del committente sul server non resta niente di YASDE; l'ambiente di compilazione si ricrea, solo su sua richiesta, con `strumenti/prepara-server.sh` (un comando dal tablet: immagine del container e SDK di Android; sul server bastano `podman` e l'accesso SSH).
- **Prova di ripristino riuscita (25 nov 2026):** partendo da un server vuoto e da una copia del repository appena scaricata da GitHub sono stati rifatti: ambiente di compilazione, `tutto` (75 OK, 4 attesi, 0 falliti), `veloce`, `telefono`, AppImage e archivio dei sorgenti, controllo dei manuali. L'AppImage ricostruita ha gli stessi 343 file di quella della release; eseguibile e jar sono identici byte per byte; cambiano solo una libreria di sistema aggiornata nel frattempo da Debian (`libzstd`) e i due elenchi che ne riportano la versione. La prova ha fatto emergere e correggere due difetti delle istruzioni (sul server non c'è `git`; lo script del pacchetto cercava un'immagine del container con un altro nome). Non provato in quel ripristino: l'AppImage ricostruita non è stata avviata col telefono vero. Limite: la costruzione dipende da fonti esterne (pacchetti Debian, FFmpeg, icone Kora, SDK di Android, strumenti dell'AppImage), con versioni fissate e controllate; se una fonte sparisse andrebbe adattata.
- **Non provato dal vivo:** questa AppImage col telefono vero (vedi sezione 4).
- **In corso oggi:** ripulitura dei richiami a versioni diverse dalla 2.1 in PIANO.md, commenti e documenti interni; specifica e mockup da parte di un altro lavoro.
- **Da fare alla ripresa:** pianificare con il committente le attività successive; manuali da tenere allineati a ogni modifica del codice (`python3 docs/sources/build.py`, poi `--controlla`); punti aperti della sezione 5.

## Sito di YASDE (25 nov 2026, approvato dal committente)

- **Indirizzo e contatto** (decisi dal committente): `https://yasde.nicfio.it/` e `yasde@nicfio.it`, da usare come riferimento nel sito e nella documentazione. Sono gli unici indirizzi del progetto ammessi nei file; i controlli dei manuali rifiutano ogni altra email o indirizzo web.
- **Veste**: stesso tema e stessa struttura del sito che il committente ha indicato come modello tra i suoi (fascia blu notte, sezioni chiare e grigie alternate, pagina dei documenti e pagina della licenza). Una prima versione con un tema scuro verde-azzurro è stata scartata da lui («tema e struttura non mi piacciono»).
- **Logo**: fornito dal committente (monitor, telefono e arco azzurro); originale e quattro ritagli in `loghi/`. Nel sito: icona + scritta «YASDE» in barra e piede, icona grande in testata, icona della scheda. L'icona dell'app non è cambiata.
- **Contenuto**: solo ciò che dicono i manuali; schema a due apparecchi (telefono → connessione cifrata → PC); stato dichiarato («tried on one phone so far»).
- **Scaricamenti**: il sito non ospita file del programma («l'unico posto dove deve risiedere il materiale è il repo GitHub»): i pulsanti portano agli allegati della release (AppImage, sorgenti di terze parti, `SHA256SUMS`).
- **Come è fatto**: sorgenti in `sito/`; `sito/costruisci.py` genera `sito/pubblico/` (non registrata in git); nessuna risorsa esterna. `sito/pubblica.sh` lo copia sul server web (server passato con `YASDE_SITO_SERVER`, mai scritto nei file).
- **Server web**: cartella `/srv/www/yasde.nicfio.it` e blocco del sito nella configurazione del server web, preparati il 25 nov 2026; record DNS `yasde.nicfio.it` e alias email `yasde@nicfio.it` creati lo stesso giorno nel pannello del fornitore del dominio.
- **Pubblicato il 25 nov 2026**: `https://yasde.nicfio.it/` risponde in HTTPS (certificato ottenuto dal server web), con le cinque pagine identiche a quelle generate dal repository; gli altri siti sullo stesso server verificati attivi dopo la modifica. La release 2.1 è stata pubblicata su GitHub lo stesso giorno, per ordine del committente («rendi disponibile sul sito e sul repo github l'appimage»), con AppImage, archivio dei sorgenti di terze parti e `SHA256SUMS`: i pulsanti di scaricamento del sito funzionano.
- **Spostato su GitHub Pages il 27 dic 2026** (deciso dal committente: i siti dei progetti lasciano il suo server): `https://nic-fio.github.io/YASDE/`, pubblicato da `.github/workflows/sito.yml`; il contatto diventa `https://github.com/nic-fio/YASDE/issues`. Indirizzo, email, `sito/pubblica.sh` e server web descritti qui sopra non si usano più.

## 8. YASDE 2.2: widget nuovi (26–27 nov 2026) — FATTO e pubblicato

Approvato dal committente dal vivo («È meraviglioso») e pubblicato come release `v2.2` (AppImage, sorgenti di terze parti, somme). Pagina di riferimento delle scelte d'aspetto: `mockup/widget/proposta.html`.

**Che cosa è entrato**
- Stile unico «yasde»: vetro scuro come la barra (`PH_VETRO_SCURO`); forme per tipo (`ph_dsk_forma`): mattonella per i widget ricchi, tondo per orologio analogico e batteria, capsula per sveglia e interruttori.
- Misure libere dall'angolo in basso a destra (passi di 8 px, anche da tastiera); nel profilo `larghezza`/`altezza` (0 = misura equivalente al vecchio Piccolo/Medio/Grande).
- Widget rifatti (memoria, notifiche, calendario del giorno, batteria, sveglia, meteo, interruttori) sui componenti di disegno comuni (`componenti.c`, `logica_comp.*`).
- «Quick notes»: un testo per telefono nel profilo (tabella `[note]`, 2047 byte), salvato a ogni modifica con il rinvio del servizio.
- Stile «No background» per orologio e meteo (stile 6 di entrambi: niente vetro, testo bianco con ombra).
- Clic che apre la pagina giusta: protocollo versione 2, `u8` pagina in coda a VIDEO_APRI e nuovo 0x46 VIDEO_PAGINA; elenco fisso (1 batteria, 2 memoria), mai un intent libero dal PC; ogni pagina è un task nuovo sullo schermo virtuale, mai riuso di task di altri schermi. Contratti toccati: `componente.h`, `shell.h`, `servizi.h`, `servizi_backend.h`, `superficie.h`.
- Versione del prodotto 2.2 (formato del profilo e cartella dei dati invariati).

**Limiti noti e cose non fatte**
- B1 «in riproduzione», B3 chiamate recenti, B4 rete: NON fatti. Sonda in sola lettura sul telefono di prova: registro chiamate e rete leggibili senza root; musica non verificata (nessun lettore attivo).
- «Stato del telefono» non reagisce al clic. Il clic sulle notifiche chiede l'app al telefono senza controllare l'elenco delle app.
- Le pagine aperte dai clic si accumulano sotto (Indietro torna alla precedente) fino alla chiusura della finestra; correzione possibile in `Sessione.pagina` (togliere i task vecchi dello schermo virtuale dopo il lancio riuscito).
- Una pagina chiesta mentre il telefono è scollegato o in riconnessione si perde (resta la schermata normale).
- Clic destro sul campo delle note: menu del widget; copia e incolla solo da tastiera.
- `telefono/video/prove/prova_video.py` `prova_pagine`: scritta, MAI eseguita sul telefono (il committente lo stava usando); il formato di `dumpsys activity activities` che legge va verificato alla prima esecuzione.
- `prova_meteo_veri.c`: corretta una corsa della prova al passo 7; al passo 8b (~riga 363) potrebbe restarne una uguale, non riprodotta.
- La prova `vecchi` può fallire a torto nei secondi attorno alla mezzanotte vera.
- Chiave italiana della descrizione del widget Memoria ancora con «usato»; `src/shell/ossatura/COMPITO.md` descrive il titolo della finestra con il numero, il programma usa solo «YASDE».

**Lezioni**
- Gli agenti lanciati con copia isolata dell'albero non possono scrivere nell'albero principale: o lavorano tutti nella copia e si unisce a mano, o tutti nell'albero con cartelle distinte.
- Dopo un giro di mutazioni, prima di fotografare si rilancia `prova.sh` sul codice pulito: `foto-demo.sh` prende il demo dalla cartella di compilazione del pezzo.
- Sul tablet non esiste più una configurazione di prova separata né `.nomi-vietati`: la prova dal vivo l'ha fatta il committente con la sua configurazione; la ricerca dei dati personali prima dei push è stata fatta a mano sulle righe aggiunte.

## 9. YASDE 2.3: ciò che era rimasto fuori dalla 2.2 (27 nov 2026, chiesto dal committente)

**Obiettivo:** i tre widget mancanti, i quattro limiti della 2.2 chiusi, sito aggiornato con immagini dei widget nuovi. Lavoro in parallelo, quattro programmatori.

**Widget nuovi (dati dal telefono, senza root; protocollo versione 3)**
- **Recent calls** (mattonella): ultime chiamate con tipo (entrante, uscente, persa, rifiutata), nome o numero, ora. Clic → app del telefono. Lettura: registro chiamate (max 20 righe per richiesta).
- **Network** (mattonella): Wi-Fi (stato, livello 0–4, nome della rete) e rete mobile (stato, livello 0–4, generazione, operatore, dati mobili, modalità aereo). Solo lettura.
- **Now playing** (mattonella): titolo, artista, app, stato; pulsanti indietro / play-pausa / avanti secondo ciò che la sessione permette. Clic sul titolo → app che suona. Comandi da un elenco fisso (1 play/pausa, 2 avanti, 3 indietro), mai altro.
- Letture nuove nel pezzo `dati` (telefono-dati, `src/dati`), numeri di messaggio liberi nella fascia dei dati, scelti da chi scrive il protocollo. Ogni stringa che arriva dal telefono è dato ostile: lunghezze limitate, UTF-8 controllato. Nomi, numeri, titoli e nomi di reti MAI in un log o in un messaggio d'errore, mai su disco.
- Permesso negato o funzione assente sul telefono → il widget lo dice («Not available on this phone»), non resta vuoto.

**Limiti della 2.2 da chiudere**
- Pagine che si accumulano: in `Sessione.pagina`, dopo un lancio riuscito, togliere i task precedenti dello SOLO schermo virtuale della sessione.
- «Phone status»: il clic apre le Impostazioni (pagina nessuna).
- Quick notes: menu del clic destro sul campo con Cut, Copy, Paste, Select all (menu della shell, non quello di GTK), più Remove widget.
- `prova_meteo_veri.c` passo 8b; chiave italiana della descrizione di Memoria; `ossatura/COMPITO.md` (titolo senza numero).

**Sito:** immagine nuova con i widget in vetro (dati finti), sezioni e testi aggiornati dai manuali, pubblicazione con `sito/pubblica.sh` (serve dal committente l'accesso al server web).

**Rischi:** API di Android raggiungibili dal processo shell solo in parte (da provare sul telefono vero quando il committente non usa YASDE); il comando ai lettori musicali agisce sul telefono: è un'azione dell'utente, nessun ripristino; nessun suono avviato da una prova senza consenso.

**Finito quando:** `tutto`, `veloce`, `telefono` puliti; revisori APPROVATO; manuali allineati; prova sul telefono vero; il committente la vede dal vivo; release 2.3 e sito pubblicati.

### 9.1 Stato (27 nov 2026, mattina)

- Fatto, approvato dai revisori e registrato (commit `5a93c10`): i tre widget, il menu delle note, il clic su Phone status, le pagine che non si accumulano, protocollo 3, manuali, versione 2.3. `tutto` 91 OK / 0 Fail, `veloce` e `telefono` puliti. AppImage 2.3 consegnata al committente nella sua home; release 2.3 NON ancora pubblicata.
- Provato sul telefono vero in sola lettura (`telefono/dati/prove/prova_telefonia.py`): chiamate e rete complete; l'API diretta per SSID, telefonia, dati mobili e media non è raggiungibile dal processo shell (SecurityException / NullPointerException), valgono le strade di riserva (`cmd wifi status`, `dumpsys telephony.registry`, `dumpsys media_session`).
- **Aperto, «Now playing»:** il committente ha visto «Nothing playing» con un video in corso in una finestra di YASDE. Osservato dopo, in sola lettura, con il video in corso: la sessione dell'app dichiara `STOPPED(1)`, `actions=0`, ma ha i metadati del brano, e `dumpsys audio` mostra un `AudioPlaybackConfiguration` dell'uid dell'app con `state:started`. Con questi dati il lettore attuale dà il brano «in pausa» senza comandi. Da chiarire con il committente che cosa vede ora; miglioria decisa: stato «in riproduzione» ricavato dai lettori audio attivi dell'uid proprietario della sessione, quando la sessione non lo dichiara.
- Mai premuti dal vero i comandi play/pausa, avanti, indietro (serve un lettore che dichiari le azioni e il consenso del committente).
- Pulizia: tolte le quattro copie di lavoro degli agenti (`.claude/worktrees`) e i loro rami locali, già uniti da tempo.
- Restano: sito (immagini nuove, pubblicazione: serve l'accesso al server web), release 2.3.

### 9.2 Release 2.3 e sito (27 nov 2026)

- Il committente ha confermato dal vivo che «Now playing» funziona e considera stabile l'AppImage: release `v2.3` pubblicata (AppImage identica a quella provata, sorgenti di terze parti, somme).
- Sito: schermata vetrina `docs/sources/img/desktop-widgets.png` (undici widget, dati finti) fatta con il passo di solo demo `vetrina` (`src/shell/desktop/demo_vetrina.c`, non entra in `yasde`); tutte le schermate rifatte con la 2.3; `sito/index.html` con la vetrina in testata, testi sui widget dai manuali, scaricamenti verso `v2.3`. Revisore: approvato dopo la correzione del conteggio dei widget.
- Sito pubblicato il 27 nov 2026 con `sito/pubblica.sh` (il sito è sulla VPS del committente; l'accesso lo dà lui a ogni lancio, mai scritto nei file): le cinque pagine in linea sono identiche a quelle generate dal repository e i tre scaricamenti della `v2.3` rispondono. La schermata «Add widget» mostra solo le prime sei voci.
- Miglioria ancora da fare su «Now playing»: stato «in riproduzione» dai lettori audio attivi quando l'app non lo dichiara (oggi il brano risulta «in pausa», senza comandi).

### 9.3 Schermate pubbliche: icone vere (27 nov 2026)

- Il committente ha bocciato due volte le schermate: prima i quadratini con le iniziali delle app finte, poi le icone Kora «generiche» scelte dalla sessione principale (il programma non le mostra mai). Sua indicazione: estrarre le icone dall'AppImage.
- Fatto: `fai-schermate.sh` estrae dall'AppImage costruita la cartella `usr/share/yasde/icone-kora` (tabella e PNG veri, in cache, mai nel repository) e lancia `demo-ossatura --app-note`: telefono dimostrativo con 17 app note presenti in `data/icone-kora.txt` (solo demo; prova `shell-finto-app-note`). Dati sempre inventati; nel sito e nel manuale utente la riga sui titolari di nomi e icone. `tutto` 92 OK / 0 Fail. Sito ripubblicato dopo l'approvazione del committente; pagine in linea identiche a quelle generate.
- Lezione: le immagini pubbliche devono mostrare ciò che l'app mostra davvero; le scelte d'aspetto si chiedono al committente e gli si fanno vedere PRIMA di pubblicare.
- Osservazione del revisore, non fatta: la scelta dell'insieme di app nel finto sta in variabili globali del file (`finto.c`), da spostare in `PhFinto` se un giorno due telefoni finti con opzioni diverse convivono nello stesso processo.

### 9.4 Sito ricostruito e pubblicato (27 nov 2026)

- Dopo «il sito è aggiornato a metà» (immagini con icone nuove e widget vecchi) e «rifai il sito da zero»: tutte le schermate partono dalla disposizione della vetrina (`desktop.png` tolta, resta `desktop-widgets.png`); `sito/index.html` riscritta dai manuali 2.3 con la sezione «Widgets» (catalogo di 16 voci, quattro schede di dettaglio), galleria di sei immagini, requisiti, scaricamento `v2.3`, stato e limiti; immagini incorporate in WebP (pagina ~0,9 MB). Veste grafica invariata.
- Revisore: ogni frase verificata su manuali e codice, tre correzioni di testo fatte. Pubblicato dopo l'OK del committente; le cinque pagine in linea sono identiche a quelle generate e i tre scaricamenti rispondono.
- Limite noto delle immagini: il contenuto delle finestre di app è un segnaposto (il telefono dimostrativo non ha app vere).

## 10. YASDE 2.4: mouse vero, tasti con la posizione, secondo telefono (29 nov 2026) — approvato dal committente il 29 nov, in corso

**Obiettivo:** (1) dentro YASDE mouse e tastiera arrivano alle app come con un mouse e una tastiera veri, così le pagine e le app che distinguono «dito» da «mouse» si comportano come in DeX (caso che l'ha fatto emergere: un desktop remoto aperto in Chrome non riceveva i tasti); (2) un menu nella barra del titolo per collegare un secondo telefono e passare dall'uno all'altro.

**Misurato dal vivo il 29 nov (sola lettura, Chrome del telefono dentro YASDE 2.3, Android 17):**
- il clic sinistro arriva alla pagina come dito, destro e centrale come mouse: a ogni cambio di pulsante la pagina cambia modo di funzionare (visto una ventina di volte in due minuti);
- il movimento senza pulsanti non arriva mai;
- tutti i tasti arrivano senza la posizione fisica (campo vuoto), lettere comprese;
- Android non disegna un suo puntatore per il mouse che iniettiamo (nessun controllore di puntatore attivo): la freccia «in più» vista dal committente è quella del desktop remoto, ferma all'ultimo clic destro perché il movimento non parte;
- un secondo `adb` collegato al telefono non ha disturbato la sessione di YASDE.
- NON misurato: i tasti con la pagina in modo «mouse» (il committente ha chiuso la prova prima); il comportamento con il movimento continuo (serve un componente di prova).

### 10.1 Decisioni del committente (29 nov 2026)
- **Mouse:** il sinistro diventa un vero pulsante del mouse, come già destro e centrale; si manda anche il movimento senza pulsanti. Sostituisce «mouse = un dito» della specifica 4.10 e completa la decisione 2.7.
- **Touchscreen del PC:** il dito sul touchscreen del tablet resta un dito (scorre le pagine come oggi). Proposta della sessione principale, da confermare con l'OK.
- **Specchio del telefono:** mouse vero anche lì, da rivedere se alla prova dà fastidio. Proposta, da confermare con l'OK.
- **Tastiera come su un PC** (committente, 29 nov): «i tasti restino come un PC, senza dover ad esempio premere combo strane come dover tener premuto un pulsante». Quindi: si scrive subito dopo un clic normale, senza gesti preparatori; Maiusc, Ctrl e Alt arrivano come tasti veri (premuti e rilasciati quando lo fa l'utente) e valgono anche sui clic (Maiusc+clic, Ctrl+clic); un tasto tenuto premuto resta premuto nell'app. Il tasto Super resta fuori: di norma lo prende il desktop del PC prima di YASDE.
- **Lettere accentate:** restano com'è oggi (passano dagli appunti). Il committente usa una tastiera US: limite noto, nessun intervento.
- **Menu dei telefoni:** «la barra in alto, la barra che contiene il nome dell'app e i tasti per il fullscreen min-max e close», a sinistra. «Per il momento lasciamo questa singola voce di menu». «Uno esclude l'altro: un telefono attivo alla volta, ma con la possibilità di passare da uno all'altro».

- **Telefono all'avvio** (committente, 29 nov): con più telefoni abbinati l'app parte con quello usato più di recente; nessuna impostazione del «telefono preferito».
- **Schermate nuove dei manuali** (committente, 29 nov): d'accordo a farle (menu dei telefoni aperto, scheda «Connect another phone» con «Cancel», barra del titolo con il pulsante), dall'app vera e mostrate a lui prima di pubblicarle.

### 10.2 Che cosa cambia per chi usa l'app
- Nelle finestre delle app il mouse è un mouse: effetti al passaggio, menu e selezioni come in DeX. Conseguenza visibile: in un browser trascinare col sinistro seleziona il testo invece di scorrere la pagina (si scorre con la rotella, come in DeX). Con il dito sul touchscreen del tablet tutto resta come oggi.
- La tastiera si usa come su un PC: un clic nella finestra e si scrive. Invio, Backspace, frecce, Tab e le combinazioni portano la posizione fisica del tasto; Maiusc, Ctrl e Alt sono tasti veri e valgono anche insieme ai clic; un tasto tenuto premuto resta premuto.
- Nella barra del titolo, a sinistra, un pulsante di menu con: l'elenco dei telefoni abbinati (quello attivo segnato; clic su un altro = cambio) e «Connect another phone» (apre la scheda di abbinamento). Al cambio: le finestre del telefono attivo si chiudono, quel telefono torna com'era (stesso ripristino della chiusura di YASDE), poi si collega l'altro con il suo desktop (sfondo, icone, widget: il profilo è già uno per telefono). In schermo intero il menu sta nella striscia che si espande dal bordo alto.

### 10.3 Passi
Protocollo alla versione 4; i contratti (`docs/protocollo.md`, header) li scrive la sessione principale prima di tutto.
1. **Contratti.** TOCCO: nel campo dei pulsanti un bit nuovo «il gesto viene da un mouse» (senza quel bit vale la regola di oggi: così il dito del touchscreen e un PC non aggiornato restano come sono). Messaggio nuovo «puntatore» (movimento senza pulsanti e uscita dal contenuto), scartabile quando la coda è piena. TASTO: un campo in più con la posizione fisica (se manca, il telefono la ricava da una tabella). Per il secondo telefono: scelta del telefono per numero di serie e cambio di telefono nel contratto di `collegamento` e dei servizi della shell; in `telefoni.toml` l'ultimo telefono attivo.
2. **Telefono, `telefono/video/`** (un programmatore): `Gesti` e `Iniettore` con sinistro da mouse, stato del passaggio del puntatore (entra, muove, esce; esce sempre prima di una pressione e a ogni chiusura, pausa o cambio di misura), posizione fisica nei tasti e nel testo; prove sulla JVM per ogni regola nuova.
3. **PC, input** (`src/componente/`, `src/shell/comune/`, `src/shell/ossatura/`, `src/shell/superficie/`, `src/shell/finestra-app/`; in sequenza dove i file coincidono): distinguere mouse e touchscreen alla pressione, mandare il movimento senza pulsanti solo sul contenuto della finestra sotto il puntatore e mai in pausa, mandare la posizione fisica del tasto; mandare Maiusc, Ctrl e Alt come tasti e il loro stato insieme a clic, movimento e rotella (campo in più nei messaggi, deciso nei contratti); mandare le lettere come tasto premuto e tasto rilasciato quando il carattere è lo stesso che darebbe una tastiera US in quella posizione, altrimenti come testo, come oggi (tastiere non US, caratteri composti).
4. **PC, secondo telefono** (`src/config/`, `src/collegamento/`, `src/shell/connessione/`, `src/shell/ossatura/`): menu nella barra del titolo, abbinamento di un telefono in più, cambio di telefono. Parte delicata (chiusura in parallelo del collegamento in corso): la scrive o la rivede la sessione principale.
5. **Manuali:** tecnico capitoli 7 (protocollo), 10 (input), 5 (abbinamento) e quello della shell; utente capitoli 3 (collegamento) e 8 (input). Poi `build.py` e `build.py --controlla`.
6. **Prove sul telefono vero** (una alla volta, con il committente): movimento continuo senza doppio puntatore; il desktop remoto in Chrome riceve lettere, Invio, frecce, Ctrl+C, Maiusc+clic e un tasto tenuto premuto, subito dopo un clic normale; nelle altre app niente è peggiorato (scorrere un elenco, toccare, tenere premuto, zoom con Ctrl + rotella, tasto destro e centrale); specchio; cambio tra due telefoni, se il committente ne ha un secondo da abbinare.
7. Revisore su ogni pezzo; `tutto`, `veloce`, `telefono`; AppImage 2.4 definitiva; poi repository, release e sito.

### 10.4 Rischi
- Con il movimento continuo Android potrebbe comunque disegnare un suo puntatore nel video: oggi non lo fa, ma si vede solo con il componente di prova. Se compare, ci si ferma e si decide con il committente.
- Il cambio da dito a mouse vale per tutte le app: qualche app può reagire in modo diverso al trascinamento. Per questo la prova 6 guarda anche le app comuni.
- Cambio di telefono: è il punto dove un errore lascerebbe un telefono con il pannello spento o senza blocco. Il ripristino del primo telefono deve essere finito e verificato prima di collegare il secondo.
- Secondo telefono vero per la prova: il committente non ne ha uno (29 nov). Il cambio si prova con il telefono finto e, dal vivo, solo abbinando di nuovo lo stesso telefono; il passaggio tra due telefoni veri resta tra le cose mai provate dal vivo.
- **Ambiente di compilazione:** sul server non esiste più (eliminato il 25 nov). Per compilare va ricreato con `strumenti/prepara-server.sh`: serve la richiesta esplicita del committente.

### 10.5 Finito quando
`tutto`, `veloce` e `telefono` puliti; revisori APPROVATO; manuali allineati al codice; le prove del passo 6 viste dal committente; AppImage 2.4 consegnata, poi repository, release e sito.

### 10.6 Difetto segnalato dal committente (29 nov 2026): appunti di testo
«La clipboard testuale non funziona tra PC e telefono» (YASDE 2.3, visto mentre si lavorava alla 2.4). Da chiarire con il committente: in quale verso (PC → telefono, telefono → PC o entrambi) e con quali app. Poco dopo il committente ha aggiunto: «forse era un problema temporaneo», dando la precedenza al resto: NON è un difetto confermato. Misurato in sola lettura (Android 17): la shell ha i permessi degli appunti e il canale `appunti` del componente è vivo. Punti deboli letti nel codice, da tenere d'occhio: Ctrl+C/Ctrl+V nella 2.3 partono con Ctrl solo come stato (la 2.4 lo cambia); nessun ordine garantito tra il testo mandato al telefono e il tasto Ctrl+V; sotto Wayland un testo copiato sul telefono mentre YASDE non ha il fuoco può non arrivare al PC e non si riprova; il canale degli appunti, se cade, non si riapre fino alla sessione successiva; i messaggi di servizio del componente non si conservano. La prova dal vivo del passo 6 comprende copia e incolla nei due versi, dal menu dell'app e con Ctrl+C/Ctrl+V: se fallisce si corregge prima della consegna. **Esito (29 nov 2026, committente, con la 2.4):** «Per quanto riguarda la clipboard funziona. Forse prima si è trattato di un problema temporaneo». Segnalazione chiusa; i punti deboli elencati sopra restano come note per il futuro, senza lavoro in programma.

### 10.7 Prova dal vivo del 29 nov 2026: desktop remoto in Chrome
- La 2.4 manda il mouse come mouse (misurato: la pagina va nel modo «mouse» e ci resta) e, dopo ogni clic, la posizione del puntatore.
- **Causa del difetto residuo, misurata:** con un servizio di accessibilità attivo sul telefono (sul telefono del committente: il gestore di password) Chrome trattiene i movimenti del mouse senza pulsanti e non li passa alle pagine; la pagina del desktop remoto, non vedendoli, attiva da sola la cattura del puntatore, che con un mouse iniettato non può funzionare. Con il servizio disattivato la pagina riceve i movimenti e non attiva la cattura. È un comportamento di Chrome (letto nel suo codice, versione 158), non di YASDE.
- **Decisione del committente (29 nov 2026):** «se funziona bene per me il primo va bene». NON è un limite di YASDE né della pagina (parole sue: «sia YASDE sia [la pagina] sono ok, è l'accessibilità che interferisce con il corretto funzionamento»): nei manuali va scritto come impostazione del telefono da tenere spenta, non come problema o limite di YASDE; il committente tiene spento il servizio di accessibilità del gestore di password e gli lascia la compilazione automatica di Android. Con il servizio spento ha usato il terminale del desktop remoto dentro YASDE 2.4: «funzionava». La funzione «cattura del puntatore» (movimenti relativi quando un'app la chiede) NON si fa in questa versione; se un giorno servisse, prima va provato che Android consegni movimenti relativi iniettati a una finestra che ha chiesto la cattura.
- Ancora da provare dal vivo: tastiera nel desktop remoto, copia e incolla, menu dei telefoni, altre app.
- **Menu dei telefoni, prova dal vivo (29 nov 2026, committente, con la 2.4):** «La connessione ad altri telefoni sembra funzionare (anche se non ho un secondo telefono)». Visto dal vivo: il menu e la scheda «Connect another phone». Mai provato dal vivo: l'abbinamento e il passaggio tra due telefoni veri (resta provato solo con il telefono finto).
- **Consegna della 2.4 (29 nov 2026):** schermate rifatte con il pulsante del menu nella barra del titolo, più `phone-menu` e `connect-another`, approvate dal committente («schermate ok»). Facendole è emerso che il menu dei telefoni si apriva centrato sul pulsante e usciva dal bordo sinistro: corretto (allineato al lato sinistro), approvato dal revisore, AppImage ricostruita. Sito aggiornato alla 2.4.
- **Consegnata (29 nov 2026):** release `v2.4` su GitHub (AppImage, archivio dei sorgenti di terze parti, impronte) e sito pubblicato alla 2.4, verificato online (versione, collegamenti di scaricamento, pagine). AppImage definitiva anche nella home del committente.

## 11. Temi da file (29 nov 2026, proposto dal committente) — approvato dal committente il 29 nov, in corso

### 11.1 Obiettivo
L'aspetto di YASDE (accento, bordi, aloni, vetro) si sceglie tra più **temi**. Ogni tema è un piccolo file di testo: chiunque può aggiungerne quanti ne vuole senza toccare l'app.

### 11.2 Decisioni del committente (29 nov 2026)
- I temi si caricano da file precostituiti, in numero libero.
- La scelta sta nel **menu ☰** in alto a sinistra.
- Ogni tema **porta con sé i suoi colori di sfondo**: scegliendo un tema il desktop prende la sfumatura di quel tema (sostituisce la decisione precedente dello stesso giorno, «il tema non cambia mai lo sfondo»). Dopo, lo sfondo si può sempre cambiare da «Change wallpaper…».

### 11.3 Decisioni tecniche della sessione principale
- **Formato TOML, non JSON**: è lo stesso formato dei file che YASDE usa già (`preferenze.toml`, profili dei telefoni) e il lettore c'è già, provato. Per JSON servirebbe scrivere un lettore nuovo, senza vantaggi per chi scrive un tema.
- **Dove stanno i file**: i temi di fabbrica sono dentro il programma (approvato dal committente: «temi di default hardcoded»), scritti nello stesso formato dei file; quelli aggiunti dall'utente in `~/.config/YASDE/themes/` (un file `.toml` per tema). L'app non crea la cartella: la legge se c'è.
- **Sfondo del tema**: nel file ci sono i due colori e la direzione della sfumatura. Quando si sceglie un tema dal menu, lo sfondo del telefono in uso diventa quella sfumatura, anche se prima c'era un colore o una foto scelti dall'utente (la foto non si cancella: si riseleziona da «Change wallpaper…»). Un telefono nuovo (senza profilo salvato) parte con la sfumatura del tema in uso; un telefono già conosciuto tiene il suo sfondo finché non si sceglie un tema mentre è lui quello in uso. Riaprire l'app non riapplica lo sfondo del tema: uno sfondo scelto dopo resta.
- **Che cosa c'è in un tema**: un nome, lo sfondo e un elenco di colori con nome (accento, testi, bordi, alone dei widget, filo della barra, vetro di finestre e pannelli chiaro o scuro, ombre). Sono i valori cambiati a mano nel mockup del 29 nov.
- **Che cosa un tema NON può cambiare**: forme, misure, disposizione, caratteri, e i colori «di dato» dei widget (anello della batteria, linea del meteo, sveglia).
- **File sbagliato o incompleto**: i valori mancanti o illeggibili si prendono dal tema predefinito; un file del tutto illeggibile non compare nel menu. L'app non si blocca mai per un tema.
- **La scelta vale per tutta l'app** (non per telefono), si salva in `preferenze.toml` e si applica subito, senza riavviare. Se il file scelto sparisce si torna al predefinito.
- **Temi di fabbrica**: «Default» (l'aspetto di oggi, resta quello di partenza), «Electric Blue» (finestre e pannelli chiari), «Electric Blue Dark» (finestre e pannelli scuri).

### 11.4 Che cosa cambia per chi usa l'app
Nel menu ☰, sotto i telefoni, una voce «Theme» con l'elenco dei temi trovati; quello in uso ha la spunta. Un clic e l'aspetto cambia subito, sfondo compreso.

### 11.5 Passi
1. Contratto: descrizione del file di tema e funzioni di lettura (pezzo `config`); preferenza «tema» in `preferenze.toml`.
2. Stile: i colori oggi scritti fissi nei fogli di stile (aloni dei widget, filo della barra, ombre) diventano valori con nome; un punto solo applica il tema scelto (pezzo `shell-comune`). Con «Default» l'app deve restare identica a oggi, pixel per pixel.
3. Menu ☰: sezione «Theme» (pezzo `shell-ossatura`).
4. I tre temi di fabbrica, dentro il programma (pezzo `config`).
5. Manuali: capitolo delle impostazioni nel manuale utente (con un file d'esempio commentato), capitoli tecnici, schermata nuova del menu.
6. Prove, revisore, AppImage, prova del committente.

File toccati: `src/config/`, `src/shell/comune/`, `src/shell/ossatura/`, i fogli di stile dei pezzi della shell (solo i colori fissi), `src/shell/desktop/` (sfondo), `pacchetto/`, `data/en/`, `docs/sources/`.

### 11.6 Rischi
- **«Default» diverso da oggi** dopo lo spostamento dei colori: si confrontano le schermate del manuale prima e dopo.
- **Tema illeggibile fatto a mano** (testo chiaro su vetro chiaro): l'app controlla il formato, non il gusto; nel manuale si spiega come tornare a «Default».
- **Sfondo dell'utente sostituito**: scegliere un tema toglie dal desktop la foto o il colore scelti prima; lo dice il manuale, e la foto resta disponibile in «Change wallpaper…».

### 11.7 Finito quando
- Dal menu ☰ si passa tra i tre temi e l'aspetto cambia subito, sfondo compreso, e resta al riavvio.
- Uno sfondo scelto dopo aver messo il tema resta, anche al riavvio.
- Un file nuovo messo in `~/.config/YASDE/themes/` compare nel menu alla riapertura del menu.
- Un file rotto non blocca l'app e non rovina l'aspetto.
- Con «Default» le schermate sono uguali a quelle della 2.4.
- L'utente può sempre scegliere uno sfondo suo dopo aver messo un tema (confermato dal committente).

Contratto: `src/config/tema.h`. Fase 1 (lettura dei temi e stile) e fase 2 (menu ☰, scelta salvata, sfondo del telefono in uso, manuali).
- Manuali aggiornati; AppImage provata dal committente.

Fuori richiesta, solo segnalato: rendere scelti dal tema anche i colori «di dato» dei widget.

### 11.8 Stato (29 nov 2026, sera)
- Fase 1 (temi da file, stile) e fase 2 (menu ☰, scelta salvata, sfondo del tema) approvate dal revisore; manuali aggiornati e rivisti; versione portata a 2.5. `tutto` 96 su 96, `veloce` e pacchetto riusciti. Niente ancora registrato su GitHub.
- AppImage 2.5 costruita e avviata in uno schermo invisibile (schermata di connessione con «Default» e con «Electric Blue Dark» letto dalle preferenze). In prova dal committente con il telefono vero: menu, sfondo che segue il tema, sfondo proprio che resta, tema proprio da file.
- Mai provato con un telefono vero: tutto il comportamento dello sfondo (provato con i finti). Il clic sul menu dentro l'AppImage non è stato provato dalla sessione.
- Da fare dopo l'OK del committente: schermata `phone-menu` del manuale da rifare (il menu ora ha i temi) e da mostrargli prima di pubblicarla; commit e push (serve `.nomi-vietati`, che non è nella copia di lavoro); sito e README alla 2.5; release con AppImage e archivio dei sorgenti.
- La schermata di connessione segue lo sfondo del tema (scelta della sessione, detta al committente).
- Limite già presente, non dei temi: un telefono che si ricollega entro circa 1 s da un cambio di sfondo può rileggere il profilo senza lo sfondo nuovo (salvataggio differito); annotato nel manuale tecnico.

### 11.9 Importazione di un tema dal menu (29 nov 2026 sera, chiesta dal committente dopo la prova della 2.5)
Richiesta: «Dal menu manca la funzione di importazione di un tema esterno».
- Nel menu ☰, sotto l'elenco dei temi, la voce «Import theme…»: apre il selettore di file del sistema (filtro `*.toml`).
- Il file scelto si controlla con le stesse regole dei temi (al massimo 64 KiB, file normale, `name` valido). Se non è un tema valido: avviso a comparsa in inglese, nulla viene copiato.
- Se è valido si copia in `~/.config/YASDE/themes/<id>.toml` (qui l'app crea la cartella: lo ha chiesto l'utente con il suo gesto) con la scrittura sicura già usata per i file di configurazione. L'id viene dal nome del file (minuscole, i caratteri non ammessi diventano `-`, al massimo 48); se coincide con un tema di fabbrica prende un suffisso; se esiste già un tema dell'utente con quell'id lo SOSTITUISCE (serve a reimportare un file corretto).
- Il tema importato compare nel menu e viene applicato subito, come se fosse stato scelto (aspetto, scelta salvata, sfondo del telefono in uso).
- Scelte della sessione, da dire al committente: applicazione immediata; sostituzione di un tema con lo stesso nome di file; nessuna voce per cancellare un tema (non chiesta: si toglie il file dalla cartella).
- Manuali: capitolo delle impostazioni (utente) e della shell (tecnico).

## 12. Schermo del telefono e chiamate (29 nov 2026 sera, difetto segnalato dal committente provando la 2.5)

Segnalazione: «Quando uso WhatsApp da YASDE lo schermo del telefono resta acceso; deve SEMPRE rimanere spento quando YASDE è in funzione, a meno che non sia l'utente ad accenderlo dalla barra in basso».

Fatti letti dal telefono (registro del 29 nov, 21:21–21:36): il pannello è stato riacceso due volte dal NOSTRO componente, tutte e due per una chiamata WhatsApp IN USCITA fatta da una finestra di YASDE (regola «chiamata in arrivo o in corso → pannello acceso»); durante la chiamata (7 minuti) lo spegnimento chiesto dal PC è rifiutato per regola; finita la chiamata nessun input dal PC è arrivato dopo il tempo di attesa, e il pannello è rimasto acceso. Non è un guasto: è la regola delle chiamate, che non distingue chi ha fatto la chiamata.

Decisioni del committente (29 nov 2026):
- **Chiamata fatta da YASDE: il pannello resta spento.** Una chiamata che arriva da fuori lo accende (come oggi), così si può rispondere dal telefono.
- **Tocco, tasto o sblocco del telefono: il pannello si accende, come oggi** (regola «in mano»).

Decisioni tecniche della sessione:
- «Fatta da YASDE» = chiamata che comincia SENZA squillo (in uscita) mentre il pannello è spento da noi: con il pannello spento l'utente non può comporla dal telefono (toccarlo lo riaccenderebbe prima). Vale per le chiamate telefoniche e per quelle delle app (WhatsApp).
- Una chiamata che squilla (in arrivo) accende il pannello come oggi e, finché dura, lo spegnimento resta rifiutato come oggi.
- Durante una chiamata fatta da YASDE lo spegnimento chiesto dal PC NON è più rifiutato (se l'utente tocca il telefono a metà chiamata il pannello si accende; al primo input dal PC si rispegne).
- Solo lato telefono (`telefono/pannello/`), più `docs/protocollo.md` §2.9 e i manuali. Si prova con le prove su JVM della decisione; dal vivo la prova la fa il committente (non si fanno chiamate dal suo telefono).

### 12.1 Stato (29 nov 2026, notte)
- Lato telefono fatto e approvato dal revisore (tre giri): `ChiamataPannello.java` (macchina a stati pura), regola a livello («chiamata protetta e pannello spento → si riaccende»), `PANNELLO_IMPOSTA 0` che registra lo stato della chiamata prima di decidere. `docs/protocollo.md` §2.9 e manuali aggiornati.
- Prova sul telefono vero (`prova_pannello.py`, via cavo, chiamate simulate): 91 controlli su 91, impostazioni identiche prima e dopo, nessun resto.
- Mai provato: una chiamata VERA avviata da una finestra di YASDE. La prova la fa il committente la mattina del 30 nov con la nuova AppImage 2.5.
- Limite già presente, non corretto (non chiesto): un dispositivo di input collegato al telefono a pannello già spento non viene ascoltato fino allo spegnimento successivo (`InputFisico` legge l'elenco una volta).

## 13. Stato alla consegna della seconda AppImage 2.5 (29 nov 2026, notte)
- Dentro: temi da file con menu ☰ (§11), «Import theme…» (§11.9, approvato dal revisore al secondo giro), pannello spento per le chiamate fatte da YASDE (§12, approvato al terzo giro; prova sul telefono vero 91 su 91 con chiamate simulate). `tutto` 96 su 96, `veloce` e pacchetto riusciti; manuali allineati (`build.py --controlla`).
- AppImage in `~/YASDE-2.5-x86_64.AppImage` (impronta che comincia con bfc4ed2a), avviata in uno schermo invisibile: parte, e applica all'avvio un tema dell'utente letto da `themes/`.
- Mai provato: il selettore di file di «Import theme…» (mai aperto, nemmeno nelle prove); una chiamata VERA avviata da una finestra di YASDE (la prova il committente la mattina del 30 nov); il clic sul menu dentro l'AppImage dalla sessione.
- Comportamento da sapere: due importazioni lanciate di fila girano insieme e vale quella che finisce per ultima.
- Da fare dopo l'OK del committente: schermate del manuale (menu ☰ con temi e «Import theme…») da mostrargli prima di pubblicarle; commit e push (serve `.nomi-vietati`); sito e README alla 2.5; release con AppImage e archivio dei sorgenti. Cartella di lavoro delle prove fuori dal repository: `~/Documenti/YASDE-prove-temi/` (registri, schermate, AppImage): da togliere a lavoro chiuso, con il consenso del committente.

## 14. YASDE 2.5 consegnata (30 nov 2026)
- Il committente ha provato l'AppImage 2.5 con una videochiamata vera avviata da una finestra di YASDE: lo schermo del telefono resta spento. Approvata.
- Immagini pubbliche viste e approvate dal committente prima della pubblicazione: schermate del sito rifatte con il tema Electric Blue Dark (`sito/schermate/`, sua richiesta), `phone-menu.png` del manuale rifatta, `theme-electric-blue-dark.png` nuova nel capitolo delle impostazioni.
- Sito e README alla 2.5. Rivisti dal revisore (testi, script, immagini, ricerca di dati personali): approvati.
- Resta mai provato dalla sessione: il selettore di file di «Import theme…».
- Osservazione del revisore lasciata aperta: nel sito la nota «Phone setting to know» sta ancora sotto «New in 2.5».

## 15. Spegnere lo schermo del telefono durante una chiamata (30 nov 2026, difetto segnalato dal committente) — FATTO, YASDE 2.5.1

Segnalazione: «Quando c'è una chiamata in corso non si riesce a forzare lo spegnimento dello schermo del telefono da YASDE» (avviso «The phone did not turn the physical panel off — A call is in progress» durante una chiamata WhatsApp al quinto minuto).

Causa: non è un guasto, è la regola del §12. Una chiamata «protetta» (in arrivo con squillo, oppure cominciata mentre lo schermo del telefono era acceso, anche acceso dalla barra) rifiuta lo spegnimento chiesto dal PC finché dura, anche dopo la risposta. Solo le chiamate fatte da YASDE a schermo spento lo permettono.

### 15.1 Regola nuova
- **In conversazione, lo spegnimento chiesto dal PC si esegue sempre** (interruttore della barra o primo input dal PC con il telefono «in mano»), qualunque sia l'origine della chiamata. Da quel momento la chiamata vale come una chiamata fatta da YASDE: lo schermo non si riaccende da solo e alla fine non parte alcun avviso.
- **Mentre squilla resta com'è**: lo schermo si accende e lo spegnimento è rifiutato, così si vede chi chiama e si può rispondere dal telefono.
- Resta com'è: toccare il telefono, premere un tasto o sbloccarlo riaccende lo schermo; un nuovo squillo durante la chiamata (avviso di chiamata) lo riaccende.
- Conseguenza da sapere: dopo aver risposto a una chiamata in arrivo, al primo movimento di mouse o tasto sul PC lo schermo del telefono si spegne (è la regola «sempre spento mentre si usa YASDE»).

### 15.2 Passi
1. `telefono/pannello/`: `ChiamataPannello.java` (lo spegnimento accettato in conversazione toglie la protezione) e il punto di `Pannello.java` che decide; prove su JVM (`ProvaChiamata`) e sul telefono con chiamate simulate (`prova_pannello.py`).
2. `docs/protocollo.md` §2.9 e manuali (capitolo tecnico del pannello, manuale utente dove parla delle chiamate), rigenerati e controllati.
3. Prove `telefono-pannello`, `tutto`, `veloce` sul server; revisore.
4. Versione 2.5.1 (numero deciso dal committente): AppImage al committente per la prova con una chiamata vera; dopo il suo OK, commit, push, release, sito e README.

Nessuna modifica al PC né ai messaggi del protocollo: cambia solo la decisione sul telefono.

### 15.3 Rischi
- Lo spegnimento automatico al primo input dal PC ora agisce anche dopo la risposta a una chiamata in arrivo: voluto (15.1), ma è un cambio di comportamento visibile.
- Uno squillo più corto di un secondo continua a non essere visto (limite già scritto nel §12).

### 15.4 Finito quando
- Con una chiamata in corso (in arrivo o cominciata a schermo acceso) l'interruttore della barra spegne lo schermo del telefono senza avviso, e lo schermo resta spento fino a un tocco sul telefono o a un nuovo squillo.
- Mentre squilla, lo schermo resta acceso.
- Prove e manuali a posto, revisore APPROVATO, prova dal vivo del committente riuscita.

### 15.5 Stato (30 nov 2026): consegnata come YASDE 2.5.1
- Piano approvato dal committente il 30 nov («meglio poterlo forzare a spento, se poi serve basta toccare il display»); numero di versione 2.5.1 deciso da lui.
- Fatto solo lato telefono: `ChiamataPannello` (`spegnereAmmesso()` = non sta squillando; `spegnimentoRiuscito()` toglie la protezione), chiamato da `Pannello.spegni()` a spegnimento riuscito. Protocollo §2.9 e manuali allineati. Revisore: APPROVATO al secondo giro (codice) e al terzo (correzione della prova).
- Prove: `tutto` 96 su 96, `veloce`, `telefono` e pacchetto riusciti. Sul telefono vero via cavo (`prova_pannello.py`, chiamate simulate): 100 controlli passati, 3 falliti, tutti sulla frequenza (prove 2 e 11) perché sul telefono la frequenza minima era già 120 Hz prima della prova: il rimedio giustamente non scatta; lo stesso fallimento c'è con il componente della 2.5. Impostazioni identiche prima e dopo, nessun resto.
- La prova 4b finisce riaccendendo il pannello: senza, la prova 5 collegava la sua tastiera a pannello già spento (limite noto di `InputFisico`, §12.1) e falliva.
- Prova dal vivo del committente (30 nov): chiamata cominciata a schermo acceso, lo schermo si spegne dalla barra. Approvata.
- Aperto: la frequenza minima a 120 Hz trovata sul telefono (scelta dell'utente o resto di YASDE? chiesto al committente); la prova potrebbe dire «non verificabile» invece di «FALLITA» in quel caso (osservazione del revisore, non fatta).
- Ambiente: dopo il blackout del 30 nov sul server è bastato reinstallare `podman` e `loginctl enable-linger` per l'utente (senza, podman non trova `/run/user/<uid>` nelle sessioni ssh); `/media/YASDE` era intatta.

## 16. Appunti dal PC al telefono (24 dic 2026): fatto, YASDE 2.5.2
Difetto segnalato dal committente («non funziona più la clipboard dal PC a YASDE», come in 10.6). Trovato nel codice: una copia fatta sul PC prima che il telefono fosse collegato andava persa in silenzio ma risultava consegnata, quindi neppure ricopiarla la faceva partire. Che sia la causa del caso visto dal committente è probabile, non dimostrato (l'app non registra nulla sugli appunti).
- Correzione: la copia resta in attesa nella shell (solo l'ultima) e parte quando i servizi dicono che il canale appunti è pronto (`PH_SRV_EV_CANALE_APPUNTI`, `ph_srv_appunti_pronti`); un solo mittente alla volta.
- Resta com'era: lo stesso testo già consegnato non si rimanda, perché su Wayland il ritorno del focus è indistinguibile da una copia nuova. Limite noto: una scrittura che fallisce per una caduta in quell'istante si perde.
- Revisore: approvato. `tutto` 102 su 102 con l'esito previsto, `veloce` compilato. Provato dal committente sul suo telefono («la clip adesso sembra andare»).
- L'ambiente sul server era di nuovo vuoto: ricreato il 24 dic 2026 con `strumenti/prepara-server.sh`.

## 17. YASDE 2.5.2 (24 dic 2026)
- Contenuto: appunti dal PC (§16) e desktop vuoto al primo avvio (decisione del committente: «al primo avvio di yasde il desktop dev'essere vuoto»): `ph_cfg_telefono_predefinito` non mette piu' widget; i profili gia' salvati restano come sono. Revisore: approvato.
- Numero 2.5.2 e pubblicazione (release e sito) approvati dal committente. `tutto` 102 su 102 con l'esito previsto, `veloce`, `telefono` e pacchetto riusciti.
- Aperto: Chrome del telefono «funziona male» il 24 dic, poi a posto dopo aver rifatto `~/.config/YASDE`; nel confronto fra le due cartelle nessuna impostazione lo spiega. Causa non trovata.
