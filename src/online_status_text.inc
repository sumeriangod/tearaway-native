/* Runtime status labels. Identify the language of an installed string by its key and UTF-8 fingerprint. */
static const char *const kTexts[][4] = {
    {"Online: conectando", "Online: conectado", "Online: indisponível", "Online: desativado"}, /* pt-BR */
    {"線上：連接中", "線上：已連接", "線上：無法使用", "線上：已關閉"}, /* zh-TW */
    {"Online: forbinder", "Online: forbundet", "Online: ikke tilgængelig", "Online: slået fra"}, /* da */
    {"Online: Verbindung wird hergestellt", "Online: verbunden", "Online: nicht verfügbar", "Online: deaktiviert"}, /* de */
    {"Online Connecting", "Online Connected", "Online Unavailable", "Online Off"}, /* en */
    {"online: conectando", "online: conectado", "online: no disponible", "online: desactivado"}, /* es */
    {"Verkko: yhdistetään", "Verkko: yhdistetty", "Verkko: ei käytettävissä", "Verkko: pois päältä"}, /* fi */
    {"En ligne : connexion", "En ligne : connecté", "En ligne : indisponible", "En ligne : désactivé"}, /* fr */
    {"online: connessione", "online: connesso", "online: non disponibile", "online: disattivato"}, /* it */
    {"オンライン：接続中", "オンライン：接続済み", "オンライン：利用不可", "オンライン：オフ"}, /* ja */
    {"온라인: 접속 중", "온라인: 접속됨", "온라인: 사용 불가", "온라인: 꺼짐"}, /* ko */
    {"online: conectándose", "online: conectado", "online: no disponible", "online: desactivado"}, /* es-419 */
    {"Online: verbinden", "Online: verbonden", "Online: niet beschikbaar", "Online: uitgeschakeld"}, /* nl */
    {"Online: kobler til", "Online: tilkoblet", "Online: utilgjengelig", "Online: slått av"}, /* no */
    {"Online: łączenie", "Online: połączono", "Online: niedostępne", "Online: wyłączone"}, /* pl */
    {"Online: a ligar", "Online: ligado", "Online: indisponível", "Online: desativado"}, /* pt-PT */
    {"Онлайн: подключение", "Онлайн: подключено", "Онлайн: недоступно", "Онлайн: выключено"}, /* ru */
    {"Online: ansluter", "Online: ansluten", "Online: inte tillgänglig", "Online: avstängt"}, /* sv */
};

static const struct {
    uint32_t key;
    uint8_t language;
    uint64_t fingerprint;
} kStatusLanguages[] = {
    {0x18f2e804u, 0, 0x51cfa8d71daec752ULL},
    {0x18f2e804u, 1, 0x661023b621de0cc4ULL},
    {0x18f2e804u, 2, 0x1bf72c0243cf7c6fULL},
    {0x18f2e804u, 3, 0x64ffbe5c5bc5c201ULL},
    {0x18f2e804u, 4, 0x7ed0c9f57fb96fc6ULL},
    {0x18f2e804u, 5, 0xc894849b33503080ULL},
    {0x18f2e804u, 6, 0x54cff69338692099ULL},
    {0x18f2e804u, 7, 0xe20f312bc8f3fcbeULL},
    {0x18f2e804u, 8, 0x8d20378a592edca3ULL},
    {0x18f2e804u, 9, 0xc73b4d829c25f458ULL},
    {0x18f2e804u, 9, 0xa755b19ca34fd8e2ULL},
    {0x18f2e804u, 10, 0xc23b955877bb6121ULL},
    {0x18f2e804u, 11, 0xa95095c81ddb8ecbULL},
    {0x18f2e804u, 12, 0x313e8b76c35005c8ULL},
    {0x18f2e804u, 13, 0x04b9400a98cf3e1fULL},
    {0x18f2e804u, 14, 0x70d1dfb214cd2990ULL},
    {0x18f2e804u, 15, 0x060a66723bcb370bULL},
    {0x18f2e804u, 16, 0xc7b8a290485c1bdcULL},
    {0x18f2e804u, 17, 0xa7ebfe909ac3973bULL},
    {0x31bd96beu, 0, 0x407f68cbca02d02eULL},
    {0x31bd96beu, 1, 0xe67c65a5c1a513d7ULL},
    {0x31bd96beu, 2, 0xf8ace70c40959200ULL},
    {0x31bd96beu, 3, 0x442506950590d6c3ULL},
    {0x31bd96beu, 4, 0x254bc5c5de9ee785ULL},
    {0x31bd96beu, 5, 0x9bfb822491ad944cULL},
    {0x31bd96beu, 6, 0xec9b3220092665f0ULL},
    {0x31bd96beu, 7, 0x8a0bcc370e184d84ULL},
    {0x31bd96beu, 8, 0xcd0944a77e958952ULL},
    {0x31bd96beu, 9, 0x27fd343bc79c2939ULL},
    {0x31bd96beu, 10, 0xa42d3b215460cb03ULL},
    {0x31bd96beu, 11, 0xeb5e97a2b2f12477ULL},
    {0x31bd96beu, 12, 0x2edb9caa09b036dfULL},
    {0x31bd96beu, 13, 0xa3999886cff018e6ULL},
    {0x31bd96beu, 14, 0xaa90090c78d2a56bULL},
    {0x31bd96beu, 15, 0x5890571639cd987cULL},
    {0x31bd96beu, 16, 0x2c8259bafab89098ULL},
    {0x31bd96beu, 17, 0xd38ca86998920516ULL},
    {0x5fa8e43fu, 0, 0x12b4c60acc616c40ULL},
    {0x5fa8e43fu, 1, 0x0d66c14b6b9e27e8ULL},
    {0x5fa8e43fu, 2, 0x66ba633db22d7544ULL},
    {0x5fa8e43fu, 3, 0x7a7310bb8dff09bbULL},
    {0x5fa8e43fu, 4, 0x94374ed2179157b1ULL},
    {0x5fa8e43fu, 5, 0x7207ea0ddb01abe3ULL},
    {0x5fa8e43fu, 6, 0x9d2ae165e0095c6dULL},
    {0x5fa8e43fu, 7, 0x017e3737161bc7f5ULL},
    {0x5fa8e43fu, 8, 0x254ee54b226fa45dULL},
    {0x5fa8e43fu, 9, 0x0bb4656645b566e6ULL},
    {0x5fa8e43fu, 10, 0xaaf53ed669bebdc3ULL},
    {0x5fa8e43fu, 11, 0x91774fc9d859d3daULL},
    {0x5fa8e43fu, 12, 0x80ef31c8b3555377ULL},
    {0x5fa8e43fu, 13, 0x48b3fb7470fee525ULL},
    {0x5fa8e43fu, 14, 0x598a2d8f56914ee2ULL},
    {0x5fa8e43fu, 15, 0x94f73a057c252334ULL},
    {0x5fa8e43fu, 16, 0xbe818d7e2a5cdf6dULL},
    {0x5fa8e43fu, 17, 0x117d98eb61fbd7e3ULL},
    {0x6b03db9du, 0, 0xc26b7db4e204df4fULL},
    {0x6b03db9du, 1, 0x936f3d44ec7b2c28ULL},
    {0x6b03db9du, 2, 0x8c0f18183ad84690ULL},
    {0x6b03db9du, 3, 0x1c3502d7395f632cULL},
    {0x6b03db9du, 4, 0xc2034c3f0e69957dULL},
    {0x6b03db9du, 5, 0x7d48da50414e6a7aULL},
    {0x6b03db9du, 6, 0x9fb0e83be58527bcULL},
    {0x6b03db9du, 7, 0x0d072cf7f5c8edbaULL},
    {0x6b03db9du, 8, 0x6b95ed1ad9d8b827ULL},
    {0x6b03db9du, 9, 0x091da146cff831b3ULL},
    {0x6b03db9du, 9, 0x42061a95ca179aa8ULL},
    {0x6b03db9du, 10, 0x38a074486e3196a3ULL},
    {0x6b03db9du, 11, 0xa3495f00a9b4c3bbULL},
    {0x6b03db9du, 12, 0xf9bfe7c8a4749477ULL},
    {0x6b03db9du, 13, 0x846cc8e68b7cbb7aULL},
    {0x6b03db9du, 14, 0x3c70b68c1cf61ff7ULL},
    {0x6b03db9du, 15, 0x9a64a36971e5dbfeULL},
    {0x6b03db9du, 16, 0xde27000ac8af7a43ULL},
    {0x6b03db9du, 17, 0xefee18819bcaaf07ULL},
    {0xa4f15affu, 0, 0x93095d889c7d66ceULL},
    {0xa4f15affu, 1, 0xfb65bf2898bf5470ULL},
    {0xa4f15affu, 1, 0x90a0dee0338b3efaULL},
    {0xa4f15affu, 1, 0x28435997c9f8c868ULL},
    {0xa4f15affu, 2, 0x9ab21096cd04df6aULL},
    {0xa4f15affu, 3, 0xbc928619f66ab1ddULL},
    {0xa4f15affu, 4, 0xf89fc0eabaffa0c9ULL},
    {0xa4f15affu, 5, 0xa4780c997a91c665ULL},
    {0xa4f15affu, 6, 0x4615cf3279e4525cULL},
    {0xa4f15affu, 7, 0x2adbe8bdf39cc066ULL},
    {0xa4f15affu, 8, 0x3a78ce5196694714ULL},
    {0xa4f15affu, 9, 0x26879abc09cc2819ULL},
    {0xa4f15affu, 9, 0xe0617809655392beULL},
    {0xa4f15affu, 10, 0x742ffd8e49f3bd76ULL},
    {0xa4f15affu, 10, 0x7cf9cca87a737132ULL},
    {0xa4f15affu, 12, 0xa610687e71e10161ULL},
    {0xa4f15affu, 13, 0x865046548d62f46bULL},
    {0xa4f15affu, 14, 0xa49f2a5482a0e53dULL},
    {0xa4f15affu, 15, 0x56429803e49c0d3dULL},
    {0xa4f15affu, 16, 0x51fb7f1dabb5ea7fULL},
    {0xa4f15affu, 17, 0x9ad5bfabb672adc0ULL},
    {0xdcb0d29bu, 0, 0x164a892ab51913e3ULL},
    {0xdcb0d29bu, 1, 0x3fb269296eb41b87ULL},
    {0xdcb0d29bu, 2, 0x2738befde7cd09b2ULL},
    {0xdcb0d29bu, 3, 0xb59ee5761a1ff086ULL},
    {0xdcb0d29bu, 4, 0x9ac482b3a5443ea1ULL},
    {0xdcb0d29bu, 5, 0xafdc5a47e1a7ee68ULL},
    {0xdcb0d29bu, 6, 0x21ad13845f15a1b2ULL},
    {0xdcb0d29bu, 7, 0x973d8933b9a2f6deULL},
    {0xdcb0d29bu, 8, 0xb719b13d6687c14eULL},
    {0xdcb0d29bu, 9, 0xfb8fb86ccc5d9191ULL},
    {0xdcb0d29bu, 9, 0xdecd0a8b37ad4a4eULL},
    {0xdcb0d29bu, 10, 0x0a2a0df200108ac1ULL},
    {0xdcb0d29bu, 12, 0x8b7b75c5fab64501ULL},
    {0xdcb0d29bu, 13, 0xaf73500b06b98d2cULL},
    {0xdcb0d29bu, 14, 0x1fb4641bd3417a42ULL},
    {0xdcb0d29bu, 15, 0xe7e3148c59b1088eULL},
    {0xdcb0d29bu, 16, 0x46392aa175cc66c0ULL},
    {0xdcb0d29bu, 17, 0xd08eb780907bffdaULL},
};
