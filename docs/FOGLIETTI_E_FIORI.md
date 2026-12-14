# Tearaway Unfolded su Windows — foglietti e fiori di carta

Nella scena della pianta del primo livello si vedevano le ombre dei foglietti, ma il terreno dietro la pianta sembrava vuoto. Una prima correzione ha fatto ricomparire i foglietti in piedi. Nel campo degli scoiattoli restavano alcuni foglietti dove avrebbero dovuto esserci fiori rosa con il centro giallo. Una seconda correzione ha ripristinato i petali. Entrambe sono state verificate l’8 dicembre 2026 sulla build Windows della versione PS4 europea 1.04 (`CUSA00562`), con una GeForce RTX 3080 Ti.

## Perché si vedevano solo le ombre

Il gioco invia alla GPU una lista di punti. Per ogni punto, un *geometry shader* genera i triangoli della carta. Nella scena della pianta i due passaggi a colori generavano i triangoli, ma usavano la matrice di proiezione sbagliata. Tutti i triangoli del gruppo esaminato venivano scartati durante il *clipping*, prima che la GPU potesse colorare un pixel. Il passaggio delle ombre leggeva la matrice corretta.

La cache del ricompilatore riutilizzava lo stesso shader anche quando lo stadio precedente occupava uno slot Vulkan in più. Il geometry shader `b7ac6cf8` cercava così la matrice nello slot 29 quando serviva il 30. Per `352844f7` accadeva lo stesso con gli slot 33 e 34. Ora il ricompilatore distingue le varianti con offset diversi anche quando lo shader usa soltanto il buffer interno delle costanti o i registri utente. [Modifica in specialization.h](../gpu/shadps4/shader_recompiler/specialization.h)

Nel gruppo di 984 punti, i contatori GPU mostrano l’effetto della sola correzione degli slot.

| Geometry shader | Triangoli generati | Dopo il clipping, prima della correzione | Dopo il clipping, con la correzione |
|---|---:|---:|---:|
| `b7ac6cf8` | 19.680 | 0 | 7.291 |
| `352844f7` | 7.872 | 0 | 2.978 |

![Foglietti sullo sfondo della scena della pianta, prima e dopo la correzione degli slot](../private/runs/confronto_foglietti_pianta.png)

## Perché alcuni fiori diventavano foglietti

Il gioco conserva il tipo di vegetazione nei quattro bit bassi di un byte. Con l’animazione attiva, `0x12` (18) indica un fiore e `0x11` (17) un foglietto. Gli *export shader* leggono il byte in formato normalizzato a 8 bit con segno (`SNORM8`), moltiplicano per 127 e troncano il risultato a intero. Sulla RTX 3080 Ti, la conversione precedente restituiva `17,999998` per il byte 18. Il troncamento selezionava quindi la geometria del foglietto.

La correzione in `EmitUnpackSnorm4x8` calcola la normalizzazione scomponendo `1/127` in `1/128 + 1/(127 × 128)` e combinando i termini con una moltiplicazione e somma fusa (FMA). Il byte 18 torna a valere 18. Nel gruppo di 984 punti, 33 elementi seguono ora il ramo che disegna il fiore. [Modifica nel backend SPIR-V](../gpu/shadps4/shader_recompiler/backend/spirv/emit_spirv_bitwise_conversion.cpp)

![Il campo degli scoiattoli illuminato, prima e dopo la correzione dei fiori](../private/runs/confronto_fiori_campo.png)

## Cache e verifiche

- La build rigenera automaticamente gli shader e le pipeline precedenti. `ShaderBinaryVersion` è passata da 13 a 15 e `PipelineKeyVersion` da 8 a 10. [Versioni della cache Vulkan](../gpu/shadps4/video_core/renderer_vulkan/vk_pipeline_serialization.cpp)
- Il test di regressione copre il cambio di slot per il buffer delle costanti e per i registri utente. La suite di interfaccia shader ha superato tutti i 62 controlli. [Test di regressione](../tests/shader_interface_tests.cpp)
- Sulla GPU, per ciascuno dei due export shader rigenerati, tutti i 256 valori possibili su ciascuno dei quattro canali coincidono bit per bit con il riferimento CPU. [Procedura e risultati del test locale](../private/analysis/plant_snorm_probe/README.md)
- La prova in gioco con la build finale e la cache già popolata mostra i foglietti in piedi e, sotto il fascio di luce vicino al ceppo degli scoiattoli, i petali rosa con il centro giallo. Le immagini e i dati di prova sono conservati nella cartella locale `private/`. [Fotogramma originale a 1920 × 1080](../private/runs/plant_flowers_fixed_final_field_detail_lit.png)

## Le ombre nel frutteto

Accanto ai fiori bianchi, ruotando la telecamera, le ombre dei quattro foglietti a sinistra del personaggio potevano spostarsi di lato e restare ferme nella posizione sbagliata. La mappa delle ombre occupa una superficie da 2048×2048. La porzione che il terreno legge cambia con l’inquadratura.

Due porzioni da 704×720 e 720×720 hanno la stessa altezza e lo stesso passo di riga in memoria. La cache Vulkan poteva riutilizzare la prima per la seconda. Con le coordinate normalizzate, la differenza di larghezza spostava il punto di lettura dell’ombra. Ora la cache distingue le due larghezze quando la superficie di origine può fornire entrambe le immagini. Il test `OrchardShadowWidth` copre le variazioni in entrambe le direzioni.

## Il falò del primo livello

I foglietti in piedi si vedono anche lungo il bordo del falò. Dopo l’incontro al pozzo, si distinguono bene illuminando il terreno accanto al tronco. [Falò acceso](../private/runs/capitolo1_verifica/falo_acceso.png) · [Foglietti illuminati](../private/runs/capitolo1_verifica/foglietti_al_falo_illuminati.png)

Dopo aver guidato i nemici nel pozzo, una partita sulla RTX 3080 Ti si è interrotta. Windows ha registrato un timeout del motore grafico (`LiveKernelEvent 141`). Vulkan ha segnalato `VK_ERROR_DEVICE_LOST` mentre il renderer leggeva il contatore di un semaforo. L’ultimo gruppo di comandi rimasto in sospeso conteneva una copia da una texture BC4 di 35 × 32 pixel allo strato 295 di un’immagine di 32 × 32 pixel. Il driver non ha restituito l’indirizzo dell’istruzione in errore. [Traccia del gioco](../private/runs/capitolo1_verifica/game.log#L147041) · [Eventi Windows](../private/runs/capitolo1_verifica/timeout_windows.txt)

La cache confrontava le dimensioni in blocchi da quattro pixel arrotondando per difetto. Riconosceva così la texture larga 35 pixel come parte di quella larga 32 e chiedeva a Vulkan di copiare l’intera larghezza. Il validatore Khronos ha riprodotto l’errore `VUID-vkCmdCopyImage-dstOffset-00150` con i parametri della traccia. La correzione verifica larghezza e altezza effettive del livello di dettaglio prima di riutilizzare la texture. Il test copre anche due immagini con lo stesso numero di blocchi compressi ma bordi diversi e un’immagine compatibile con un blocco parziale sul bordo. [Verifica Vulkan](../private/runs/capitolo1_verifica/vulkan_bc4_validation.txt) · [Correzione nella cache](../gpu/shadps4/video_core/texture_cache/image_info.cpp) · [Test di regressione](../tests/gpu_crash_trace_tests.cpp)

Con la build corretta ho ripetuto l’incontro al pozzo, poi ho puntato la luce accanto al falò per 50 secondi consecutivi con la stessa inclinazione del controller. I foglietti erano visibili. Ho raggiunto i nemici dall’altra parte della piazza e liberato i due abitanti sul piedistallo, che hanno risposto al salvataggio. La copia fuori limite è confermata dal validatore. Il mancato blocco in questa partita la rende la causa più probabile del timeout osservato. [Foglietti durante la prova](../private/runs/falo_mip_corretto/foglietti_al_falo_build_corretta.png) · [Dialogo dopo il punto del blocco](../private/runs/falo_mip_corretto/dopo_il_blocco.png)
