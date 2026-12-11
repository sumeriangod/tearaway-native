# Tearaway Native

[Scarica per Windows su GitHub](https://github.com/sumeriangod/tearaway-native/releases/latest)

Port PC nativo non ufficiale di Tearaway Unfolded per PS4 **EU CUSA00562 1.04** e **USA CUSA01607 1.04**. Il codice x86-64 del gioco gira sul PC tramite le librerie di sistema del port e il renderer Vulkan derivato da shadPS4. Servono i file della propria copia del gioco.

La build richiede Windows 10 (1903) o successivo, una CPU x86-64 con AVX e LZCNT e un driver grafico con supporto Vulkan 1.3.

## Primo avvio su Windows

1. Estrai lo ZIP di Tearaway Native e apri **tearaway.exe**.
2. Vai in **Play → Install game…** e scegli il pacchetto completo **EU 1.04** o la cartella estratta completa **EU 1.04** o **USA 1.04**. La cartella deve contenere **eboot.bin**, **sce_module** e **sce_sys**.
3. Quando compare **Ready to play**, premi **Play**.

Se installi entrambe le versioni, puoi scegliere quella attiva dalla pagina **Play**. I salvataggi USA usano la cartella **CUSA01607** e quelli europei la cartella **CUSA00562** nel profilo scelto. La versione USA offre inglese USA, francese canadese, spagnolo latinoamericano e portoghese brasiliano e conserva la propria impostazione della lingua.

La pagina **DLC** importa i tre add-on estratti da **CUSA01607** per la versione attiva. Il gioco li carica al prossimo avvio della partita.

In **About → Save backups** puoi creare una copia datata di **savedata** e ripristinarla a gioco chiuso. Prima del ripristino il launcher conserva i salvataggi correnti in un backup separato. **About → Export diagnostics** salva un report di testo con i dettagli della sessione e i dati personali filtrati.

Lo ZIP Windows include il manifest per RecompLauncher. La preparazione accetta gli stessi file di gioco e usa la cartella dati assegnata da RecompLauncher per l’installazione, le impostazioni e i salvataggi. [Integrazione RecompLauncher](docs/release.md#recomplauncher)

## Avvio dalla cartella del progetto

Con la cartella di gioco estratta e l’immagine già preparata, aprire PowerShell nella cartella del progetto ed eseguire il comando seguente. Sostituire il percorso di `--app0` con quello della propria copia.

```powershell
.\build\cmake\clang64\bin\tearaway.exe .\build\image\CUSA00562-1.04\boot.bin --app0 "C:\Games\Tearaway\CUSA00562" --user .\user --tear-game
```

Il programma cerca `content.bin` accanto a `boot.bin`. Per riprendere una partita, usare la stessa cartella `--user` dell’avvio precedente. Ogni cartella conserva salvataggi e impostazioni. I nuovi profili usano `tearaway.ini`. Il programma legge e aggiorna il precedente file di impostazioni se è già presente.

Per compilare il programma con l’ambiente MSYS2 CLANG64 configurato, eseguire `.\tools\build.ps1`. Questo comando prepara l’immagine dalla versione europea estratta.

```powershell
python scripts/prepare_image.py "C:\Games\Tearaway\CUSA00562" --out build/image/CUSA00562-1.04
```

## Simboli del controller

Nel launcher, **Controls → Controller prompts** offre **Auto**, **Xbox** e **PlayStation**. La scelta si applica al prossimo avvio del gioco. In **Auto** i suggerimenti seguono il pad assegnato al giocatore 1, anche se lo cambi durante la partita. Se Steam Input presenta il tuo pad PlayStation come Xbox, puoi selezionare **PlayStation** per vedere i simboli originali.

## Touchpad su Xbox

| Azione richiesta dal gioco | Comando |
| --- | --- |
| Premere il touchpad, ad esempio per aprire un regalo | Premi **Back** su Xbox 360 o **View** sui pad Xbox più recenti. |
| Scorrere il dito | Tieni premuto **Back/View** e dai un colpo alla **levetta destra** nella direzione indicata. Per la raffica di vento, spingila verso l’alto. |
| Ripetere lo swipe | Lascia tornare la levetta al centro, poi spingila di nuovo. Puoi tenere premuto **Back/View**. |

Per inviare solo lo swipe, puoi anche inclinare la levetta e premere **Back/View** mentre è inclinata. Sui controller che SDL riconosce con un touchpad, come DualShock 4 e DualSense, si può scorrere direttamente sulla superficie.

## Luce guida con il mouse

Ogni volta che il gioco abilita la Luce guida, puoi usare il mouse come alternativa a **R2 + levetta destra**. Tieni premuto il **tasto destro** e muovi il mouse per puntare la luce.

Per esempio, nella scelta del messaggero, trascina il francobollo sulla busta e rilascia il tasto destro per lasciarlo.

## Trofei

La pagina **Trophies** del launcher mostra i 35 trofei condivisi dalle versioni EU e USA anche senza chiave. Il catalogo è disponibile in italiano e inglese. Segue la lingua scelta in **Gameplay → Game language** e usa l’inglese come ripiego.

Quando il gioco assegna un trofeo, il port mostra un avviso in partita e registra lo sblocco nel profilo locale. La chiave trofei è facoltativa e permette di leggere i testi originali dal pacchetto completo del gioco.

## Menu del port in gioco

Per chiudere il gioco, apri il menu del port e scegli **Gameplay → Exit to Desktop**.

Premi **F1** oppure premi insieme le due levette (**L3 + R3**, scorciatoia predefinita) per aprire il menu. In **Gameplay**, **Presentation rate** regola i fotogrammi mostrati dal renderer. A 30 FPS il gioco mantiene il suo ritmo interno. In **Graphics**, **Render scale** riduce la risoluzione della scena 3D e mantiene l’HUD alla risoluzione di uscita del gioco. La scala e il filtro anisotropico si applicano al riavvio. FSR 1 può ricostruire la scena 3D quando la scala è ridotta o adattare l’immagine a una finestra più grande quando la scala è al 100%.

Con **Upscaling → FSR 3.1 (Experimental)** il renderer Vulkan ricostruisce la scena prima dell’HUD usando la profondità e il flusso ottico tra fotogrammi. **Render scale** controlla la risoluzione in ingresso. Al 100% FSR 3.1 applica l’antialiasing temporale a risoluzione nativa. L’impostazione corrisponde a `upscaler=fsr3` in `tearaway.ini`. [Riferimento in The Last Guardian Definitive](https://github.com/tabnul/the-last-guardian-definitive/blob/master/port/docs/upscaling.md)

Su Windows con una RTX compatibile, **Graphics → Upscaling** offre i preset sperimentali **DLSS Quality**, **Balanced**, **Performance** e **Ultra Performance** nel launcher e nel menu in gioco. NVIDIA sceglie la risoluzione interna per il livello selezionato. In `tearaway.ini` i valori di `upscaler` sono `dlss`, `dlss_balanced`, `dlss_performance` e `dlss_ultra_performance`. Le modifiche a DLSS dal menu di gioco si applicano al riavvio. Se il livello selezionato è indisponibile, il renderer Vulkan usa FSR 3.1 e mostra la modalità effettiva nelle opzioni di gioco.

**Anti-aliasing → SMAA** applica un filtro all’immagine finita per attenuare le scalettature sui bordi.

Lo ZIP Windows include il bridge precompilato `tearaway_dlss.dll`. Dopo aver estratto lo ZIP, apri **Graphics → Install DLSS** per scaricare `nvngx_dlss.dll` dalla release ufficiale NVIDIA v310.9.16. Il launcher verifica SHA-256 e firma digitale prima di installare il runtime accanto a `tearaway.exe` e conserva le copie già presenti. [Release NVIDIA](https://github.com/NVIDIA/DLSS/releases/tag/v310.9.16)

Per aggiungere DLSS alla build di sviluppo CLANG64, esegui `.\tools\build-dlss.ps1 -SdkRoot <cartella-SDK-NVIDIA>` con Visual Studio 2022 Build Tools e il Vulkan SDK installati. Lo script copia il bridge, il runtime del tuo SDK e la licenza NVIDIA accanto all'eseguibile della build. [Creazione dello ZIP Windows](docs/release.md#windows-package)

## Grafica e crediti

Al primo avvio con cache vuota, il renderer prepara gli shader e le pipeline del catalogo per la GPU in uso. Il catalogo usa il codice degli shader presente nella copia 1.04 installata, con gli offset dell'eseguibile adattati al formato ELF della USA. Il risultato viene conservato nella cache locale. Le varianti fuori catalogo vengono compilate quando servono.

Le modifiche ai geometry shader per foglietti e fiori sono descritte in [Foglietti e fiori](docs/FOGLIETTI_E_FIORI.md).

Il runtime di partenza è quello di saulob. Il renderer deriva da shadPS4. [Progetto di origine](https://github.com/saulob/alienation-pc) · [shadPS4](https://github.com/shadps4-emu/shadPS4) · [Licenza](LICENSE)
