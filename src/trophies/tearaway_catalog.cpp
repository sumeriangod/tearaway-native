#include "trophies/tearaway_catalog.h"

namespace aln::trophies {
namespace {

struct CatalogEntry {
    int id;
    Grade grade;
    const char* english_name;
    const char* english_hint;
    const char* italian_name;
    const char* italian_hint;
};

// NPWR08735_00 has one base group with no hidden trophies. IDs and grades from https://api.psray.net/trophies/3612
constexpr CatalogEntry kCatalog[] = {
    {0, Grade::kPlatinum, "A finished collection", "Earn the 34 other trophies in the base game.",
     "Collezione al completo", "Ottieni gli altri 34 trofei del gioco base."},
    {1, Grade::kBronze, "An errand completed", "Help with any one of the optional requests.",
     "La prima commissione", "Porta a termine una richiesta facoltativa."},
    {2, Grade::kBronze, "A model to build", "Find a papercraft pattern for the first time.",
     "Un modello da costruire", "Trova il tuo primo progetto di modellismo di carta."},
    {3, Grade::kBronze, "Cut and keep", "Make ten cut-out decorations at the crafting mat.",
     "Ritagli in serie", "Realizza dieci decorazioni sul piano da ritaglio."},
    {4, Grade::kBronze, "Dressed in paper", "Give your messenger at least eleven decorations.",
     "Un abito di carta", "Aggiungi almeno undici decorazioni al tuo messaggero."},
    {5, Grade::kBronze, "A charge on pigback", "While mounted on a pig, defeat ten Scraps.",
     "Carica col maiale", "Sconfiggi dieci nemici mentre cavalchi un maiale."},
    {6, Grade::kBronze, "Rodent delivery", "Aim a gopher throw at a Scrap.",
     "Consegna di un roditore", "Centra un nemico lanciandogli addosso un geomide."},
    {7, Grade::kBronze, "A roll of fifteen", "Use the camera for fifteen shots of the paper world.",
     "Quindici scatti", "Fotografa il mondo di carta quindici volte."},
    {8, Grade::kBronze, "Topple the pile", "Knock over a pile containing five Scraps.",
     "La pila crolla", "Fai cadere una pila di cinque nemici."},
    {9, Grade::kBronze, "Portrait of the other", "Aim your camera at the Other Messenger and take a picture.",
     "Ritratto dell’altro", "Inquadra l’altro messaggero e scatta una foto."},
    {10, Grade::kBronze, "Snapshot in flight", "Take a self-portrait as you fly on the paper plane.",
     "Autoritratto in volo", "Scatta un autoritratto mentre voli sull’aeroplanino di carta."},
    {11, Grade::kBronze, "A cut-out cup", "Make a paper trophy when a resident in The Tear asks for one.",
     "Una coppa di carta", "Crea un trofeo di carta quando te lo chiede un abitante nello Squarcio."},
    {12, Grade::kBronze, "Squirrel relay", "Let squirrels toss your messenger from one to the other.",
     "Staffetta tra scoiattoli", "Lascia che gli scoiattoli si passino il tuo messaggero."},
    {13, Grade::kBronze, "Crossed lines", "Lure a Scrap on stilts into hitting one of its own with a shot.",
     "Fuoco incrociato", "Induci un nemico sui trampoli a colpire un altro nemico con uno sparo."},
    {14, Grade::kBronze, "Into the pad", "Send a Scrap into your controller with a throw.",
     "Dentro al controller", "Lancia un nemico dentro al controller."},
    {15, Grade::kBronze, "Four visitors", "Pet four different kinds of creature while they are inside the controller.",
     "Quattro carezze", "Accarezza quattro tipi di creatura all’interno del controller."},
    {16, Grade::kBronze, "Ten springs", "Keep bouncing on a gopher for ten hops in a row.",
     "Dieci rimbalzi", "Rimbalza su un geomide per dieci salti consecutivi."},
    {17, Grade::kBronze, "Double spring", "Bounce off one bouncer Scrap and then another while staying airborne.",
     "Doppia molla", "Rimbalza su due nemici saltatori di fila senza atterrare."},
    {18, Grade::kBronze, "Five in one throw", "Catch five enemies with one projectile sent out from the controller.",
     "Cinque in un tiro", "Colpisci insieme cinque nemici con un solo proiettile lanciato dal controller."},
    {19, Grade::kSilver, "Two hundred down", "Defeat a total of two hundred Scraps.",
     "Duecento a terra", "Accumula duecento nemici sconfitti."},
    {20, Grade::kSilver, "A shelf of patterns", "Fill your collection with twenty-five papercraft patterns.",
     "Scaffale di modelli", "Porta la tua collezione a venticinque progetti di carta."},
    {21, Grade::kSilver, "A sepia snack", "Use the sepia filter to capture a squirrel at the moment it eats an acorn.",
     "Merenda in seppia", "Usa il filtro seppia per fotografare uno scoiattolo mentre mangia una ghianda."},
    {22, Grade::kSilver, "Chapter by chapter", "Add at least one photograph from every chapter.",
     "Un capitolo, uno scatto", "Scatta almeno una foto per capitolo."},
    {23, Grade::kSilver, "Monochrome ride", "Use black and white to photograph a gopher on an elk's back.",
     "Cavalcata in bianco e nero", "Scatta in bianco e nero la foto di un geomide in groppa a un alce."},
    {24, Grade::kSilver, "A yellow portrait", "Find Yellow Head and get a picture with the camera.",
     "Ritratto in giallo", "Trova Yellow Head e fotografalo."},
    {25, Grade::kSilver, "Message delivered", "Reach the end of the main story.",
     "Messaggio recapitato", "Arriva al finale della storia."},
    {26, Grade::kSilver, "A sweep of light", "Clear five hundred bits of scrap paper with the Guiding Light.",
     "Una passata di luce", "Spazza via cinquecento pezzetti di carta usando la Luce guida."},
    {27, Grade::kSilver, "A new palette", "Give each part of the messenger a new color.",
     "Palette rinnovata", "Applica un nuovo colore a ogni parte del messaggero."},
    {28, Grade::kSilver, "Homeward ride", "Bring the lost gopher back home in one piece.",
     "Passaggio verso casa", "Riporta a casa il geomide smarrito sano e salvo."},
    {29, Grade::kSilver, "The pattern archive", "Find enough papercraft patterns to complete the collection.",
     "Archivio cartaceo", "Completa la collezione dei progetti di carta."},
    {30, Grade::kGold, "The last Scrap", "Defeat every Scrap tracked by the game.",
     "L’ultimo nemico di carta", "Sconfiggi tutti i nemici di carta conteggiati nel gioco."},
    {31, Grade::kGold, "Unwrapped surprises", "Find all the presents concealed around the world.",
     "Sorprese scartate", "Trova tutti i regali nascosti nel mondo di carta."},
    {32, Grade::kGold, "Every request answered", "Finish every optional request you can do for the world's residents.",
     "Tutte le commissioni", "Porta a termine tutte le richieste facoltative degli abitanti."},
    {33, Grade::kGold, "The full itinerary", "Give the lost gopher a ride to each of her destinations.",
     "Itinerario al completo", "Accompagna il geomide smarrito in tutte le tappe del suo itinerario."},
    {34, Grade::kGold, "Every page complete", "Bring the game's overall completion to 100 percent.",
     "Ogni pagina completa", "Porta al 100% il completamento complessivo del gioco."},
};

} // namespace

TrophySet TearawayTrophyCatalog(int ps4_language) {
    const bool italian = ps4_language == kItalianTrophyLanguage;
    TrophySet set;
    set.np_comm_id = kTearawayTrophySetId;
    set.title = "Tearaway Unfolded";
    set.detail = italian ? "Trofei del gioco base" : "Base game trophies";
    set.groups = 1;
    for (const CatalogEntry& entry : kCatalog) {
        set.trophies.push_back({entry.id, entry.grade, false, entry.id == 0 ? kNoTrophy : 0, 0,
                                italian ? entry.italian_name : entry.english_name,
                                italian ? entry.italian_hint : entry.english_hint});
    }
    return set;
}

} // namespace aln::trophies
