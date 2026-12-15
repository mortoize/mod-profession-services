# Üzemeltetési szerződés

## Aktiválás

`ProfessionServices.Enable=0` az alapérték. A migrációt a cél characters adatbázisra, külön engedélyezett telepítés során kell alkalmazni. A modul nem telepít sémát magától. A meglévő `CharacterDatabaseInfo` és `PlayerbotsDatabaseInfo` kapcsolatot használja, saját prepared statement kapcsolatokkal. A migráció v1 verziót jelöl; ismeretlen vagy hiányzó séma esetén nincs alkalmazás.

`ProfessionServices.MinimumSecurity`: 2 vagy 3, alapérték 3. A SOAP hitelesítésből származó realm/account/security kontextust használjuk. Az argumentumok nem helyettesíthetik a hitelesített szereplőt. A státuszlekérés és a sorban álló kérés törlése kikapcsolt modul mellett is elérhető.

`profession capabilities` adja vissza az engedélyezési, séma- és katalógusállapotot. Hibás vagy hiányzó botadatbázis nem jelent emberi jogosultságot. A szolgáltatást csak egészséges katalógussal szabad külső vásárlási folyamatba bekötni.

## Katalógus

A modul indításkor a betöltött trainer-, spell-, skill-line- és item-adatokból, illetve a world adatbázis megszerzési tábláiból épít katalógust. A receptekhez tényleges acquisition-bejegyzést követelünk; az item_template puszta jelenléte nem elegendő. A kizárásokat a preview tételesen jelzi. A nem tanítható, automatikus skill-ability és nem recept jellegű bejegyzések nem kerülnek crafting receptként a csomagba.

A kiegészítő szakmaképességek külön `plannedAbilities` / `learnedAbilities` listába kerülnek. Nincs automatikus specializáció mindkét ágról. A cél szakma felfelé és lefelé mutató spell-előfeltételei sorrendben oldódnak fel; hiányzó vagy körkörös előfeltétel kimarad.

A katalógus hash a rendezett, duplikációmentes acquisition-listákhoz kötött. World-adatok futás közbeni reloadja helyett a modul első változatánál ellenőrzött worldserver-újraindítás szükséges; a korábbi hashhez kötött várakozó kérés változott katalógussal elutasított lesz.

Ha a szakmai achievementek lehetséges függőségi körében egyedi mail/item jutalom jelenik meg, a modul lezárja a katalógust `ACHIEVEMENT_MAIL_REQUIRES_REVIEW` hibával. Így egy külön natív mail-tranzakció nem kerülhet a modul atomikus mentésén kívülre. Az alap WotLK normál profession achievementek és title jutalmak a natív útvonalon működnek.

## Helyreállítás

Állapotok: `queued`, `applying`, `completed`, `no_changes`, `cancelled`, `rejected`, `failed`. A `reconciling` nézet az olyan végrehajtást jelöli, amelynek kimenetele még nem bizonyított. A sorban állás nem befejezés; a transport szintű SOAP-siker sem helyettesíti a JSON nyugtát.

Csak `queued` kérés törölhető. Törlés után a nyugta `unusedProven=true`. A hiba utáni `failed` állapot csak bizonyított adatbázis-visszagörgetés és memóriavisszaállítás után írható. Adatbázis-elérhetetlenség, ismeretlen COMMIT, timeout vagy elveszett SOAP-válasz önmagában nem bizonyít fel nem használt szolgáltatást.

A befejezés markerét a karakterhatásokkal együtt mentjük. Elveszett COMMIT-nyugtánál egy zároló lekérdezés ellenőrzi a markert. Ha ez sem dönthető el, a modul mentés nélkül megszakítja az érintett belépést. Nem írjuk rá egy esetleg már befejezett tranzakcióra, hogy sikertelen volt.

Újraindításkor az `applying` marker befejezetlen tranzakciót jelent: a befejezett tranzakció ugyanis ugyanabban az adatbázisban `completed` vagy `no_changes` állapotot is írt volna. A saját realm ilyen kérései újból sorba állnak, auditbejegyzéssel. A már befejezett kérések változatlanok. Egy realmet párhuzamosan több worldserver nem írhat.

A `profession_service_jobs` / `profession_service_events` előzményeket és a realm-first kizárásokat meg kell őrizni az idempotencia élettartama alatt. Kérésazonosítót nem használunk újra más tartalomhoz. A modul eltávolítása vagy letiltása nem visszatérítés és nem a már megtanult szakma visszavonása.

## Kiadás

Elfogadás előtt a feature ág ellenőrzött jelöltje készül. Elfogadás után saját `main` merge, integrált ellenőrzés, verziózott privát GitHub Release, csomag/SHA256 és visszatöltéses ellenőrzés következik. Core-, Playerbots-, portal- és deploy-kiadás nem része ennek a modulnak.
