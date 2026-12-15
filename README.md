# Profession Services

Önálló AzerothCore/Playerbots szervermodul. A modul a szerver meglévő SOAP parancsvégrehajtását használja; külön HTTP-kiszolgálót nem indít.

Fejlesztési változat: **0.1.0-RC1**. Alapértelmezésben kikapcsolt. A kiadás és a telepítés külön folyamat.

## Viselkedés

- `boost`: a kiválasztott szakma tiszta értéke és maximuma **450/450**, Grand Master ranggal. Két receptmód: `trainer`, `all`.
- `recipes-all`: kizárólag meglévő, tisztán 450/450-es, Grand Master szakmán működik. Szakmaszintet nem emel.
- Új elsődleges szakmához szabad natív szakmahely szükséges. Meglévő szakma és másodlagos szakma nem igényel új helyet.
- A Grand Master natív karakterszint-követelménye megmarad. A specializáció külön szintkövetelménye is érvényes.
- Alapértelmezésben megmarad a specializáció. Választás kérhető, ha az kompatibilis a meglévővel. Ütközéskor a kérés elutasított; automatikus szakmaváltás vagy felejtés nincs.
- A meglévő receptek megmaradnak. Az `all` katalógus a betöltött WotLK adatok trainer-, recepttárgy-, küldetés-, kutatás- és discovery-forrásait veszi figyelembe, a faji, kaszt-, frakció-, szint- és előfeltétel-korlátokkal.
- Csak normál játékosklienssel belépő emberi karakter kezelhető. Random/addclass/alt botok, botfiókok és aktív SelfBot is kizárt. Bizonytalan botazonosítás esetén nincs végrehajtás.
- A natív normál profession achievementek megmaradnak. A szolgáltatással elért 450 a kapcsolódó realm-first achievementre tartós kizárást hoz létre, core-módosítás nélkül.

Támogatott szakmák: first-aid, blacksmithing, leatherworking, alchemy, herbalism, cooking, mining, tailoring, engineering, enchanting, fishing, skinning, jewelcrafting, inscription.

## Parancsok

SOAP/konzol példák; játékbeli parancsnál `.` előtag szükséges. A cél neve helyett a karakter numerikus GUID-ja is megadható.

```text
profession capabilities --format json
profession catalog --format json
profession preview boost Testchar --profession engineering --recipes trainer --specialization gnomish --account 9 --format json
profession boost Testchar --profession engineering --recipes trainer --specialization gnomish --account 9 --plan-hash <64-hex> --request-id order-123 --format json
profession recipes-all Testchar --profession engineering --account 9 --request-id order-124 --format json
profession status --request-id order-123 --format json
profession cancel --request-id order-123 --format json
```

A `boost` receptmódja kötelező. Nincs `--rank` vagy tetszőleges spell-paraméter. A `recipes-all` módja mindig `all`. A `--account` és a previewból kapott `--plan-hash` használata javasolt; a sorba állított kérés ezektől függetlenül rögzíti a feloldott tulajdonost, karakterpéldányt és tervet.

Minden válasz egy JSON objektum. A `planned*` mezők tervezett hatások; tényleges tanítást kizárólag a tartós `completed` / `no_changes` nyugta igazol. A sikeres nyugta külön sorolja a megtanult recepteket, képességeket, specializációkat, a kapott achievementeket és a realm-first kizárásokat.

Az alapértelmezett minimum biztonsági szint 3, a meglévő RBAC- és célfiók-védelmek mellett. Az azonosító az eredeti hitelesített parancskiadóhoz és realmhez tartozik. Azonos request ID és tartalom a meglévő nyugtát adja vissza; más tartalom `REQUEST_ID_CONFLICT` hibát kap. Más parancskiadó nem kérdezheti le vagy törölheti ezt a kérést.

## Végrehajtás és mentés

A kérés tartósan sorba áll, és a következő normál játékosbelépés után, a world szálon fut. Online karakterre is sorba állítható. A sorba állítás nem lépteti ki a játékost. Veszélyes belépési állapotban a kérés a következő belépésig vár.

A modul újra ellenőrzi a jogosultságot, a botazonosságot, az accountot, a létrehozási időt, a katalógust és a teljes tervet. Változás esetén nem vásárol helyette új tervet: a kérés elutasított. A GUID újrafelhasználása vagy a tulajdonosváltás így nem irányít át régi megrendelést.

A skill, az új permanens spellek, a natív achievement-/criteria-/title-változások, a realm-first kizárások és a végső nyugta **egyetlen InnoDB tranzakcióba** kerülnek. A modul saját prepared statement poolja nem hívja a játékos teljes `SaveToDB` műveletét, és nem törli a core többi piszkos állapotjelzőjét. Egy karakternek realmenként legfeljebb egy aktív kérés lehet.

Bizonyítottan visszagörgetett hibánál a játékos memóriaképe is visszaáll. Bizonytalan COMMIT vagy nem bizonyítható visszaállítás esetén `reconciling` szükséges: a belépést mentés nélkül megszakítjuk, hogy a normál autosave ne írja felül a bizonytalan adatbázis-eredményt. Ez kivételes hibaág, nem a normál kiszolgálás módja. Ilyenkor `unusedProven=false`; külső rendszer nem oldhat fel foglalást pusztán időtúllépés alapján.

Újraindításkor csak a saját realm befejezetlen `applying` kérései állnak vissza `queued` állapotba. A tranzakcióval elmentett `completed` / `no_changes` marker nem játszódik újra. Egy realmhez egy aktív worldserver írófolyamat támogatott.

Részletek: [üzemeltetés](docs/OPERATIONS.md), [ellenőrzés](docs/TESTING.md), [forrásverziók](compatibility.json).

## Beépítés

1. A modult helyezd az ellenőrzött saját fork `modules/mod-profession-services` könyvtárába, a támogatott mod-playerbots mellett.
2. Külön telepítési eljárásban alkalmazd a [characters migrációt](data/sql/db-characters/updates/2026_12_15_00_profession_services.sql). Ez csak négy saját táblát hoz létre; core táblát nem alakít át.
3. Fordítsd újra a worldservert a szokásos statikus modulkonfigurációval.
4. A kiadási és szerveres elfogadási kapuk után engedélyezd a modult a saját konfigurációjában.

Ez a repository nem tartalmaz kliensadatot, karaktermentést, kapcsolatjelszót, portált vagy deploy-konfigurációt.

## Licenc és források

GPL-2.0-or-later; lásd [LICENSE](LICENSE). A WoW 3.3.5a azonosítók és a natív adatmodell forrása az AzerothCore projekt. A modul meglévő AzerothCore és saját Playerbots fork API-kra épül; ezek licence és szerzői megjelölése megmarad. A függő projektek forrása és pontos commitja a `compatibility.json` fájlban szerepel.
