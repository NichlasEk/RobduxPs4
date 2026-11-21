# Helgtest på fysisk PS4 · 21–22 november 2026

## 0.25: interaktiva helgtester utan tidsgräns

0.24 avslutade normalt sin 900-sekunders observationsloop efter 692 bildrutor.
Därefter gav native `_exit` SIGSYS. Stoppet som sammanföll med inmatning av
användarnamn var alltså testets timer följd av ett avslutningsfel.

Från 0.25 anger helgpaketet `client-observation-seconds=0`, vilket uttryckligen
betyder körning tills appen stängs. Positiva värden 1–900 behåller den begränsade
observationsloopen för automatiska tester. Minneskarantänen är oförändrad.

## 2026-11-21: 0.22 aktiverade inte vakten på konsolen

0.22 installerades och hela app.pkg lästes tillbaka med rätt SHA-256. Process 228
startades via remote och reservstarten konsumerades. Aktiveringsfilen fanns i app0
(en separat FTP-läsning gav `1\n`), men native `access()`-kontrollen lämnade vakten
avstängd: ingen vaktlogg och debuggeravläst `enabled == 0`. Fjärrstängningen observerade att
processen försvann, men kärnloggen visar en submitDone-timeout under suspend
för PID 228 (0xa0d0c00a). Det är en separat avslutningsbrist, och körningen
räknas inte som en kontroll av skyddad heap.

0.23 använder native `open(O_RDONLY)` och `close` för aktiveringsfilen. 106
tester och emulatorns A/B/A/saknad/reservstart passerade. Kontrollera vaktloggen
på fysisk PS4 före slutsatser om minnesgränser.

0.23 är installerad och hela konsolens app.pkg matchar SHA-256
`793d7ff7be32882a5e156e1b0aecdd7620427bc3dea3d5a54a15c3cfee5b5836`.
De två säkerhetskopierade PRX-filerna är oförändrade. Process 231 har startats
remote; vaktloggen bekräftade aktivering redan i menyn före reservstarten.
Sista observationen blev 317 shaders efter 178 sekunder i AppBridge. Därefter
SIGSEGV i RBX Worker A: RIP 0x5826f0, native malloc vid delning av en fri chunk;
chunkens storleksvärde var 0x24cc07f40, en pekarliknande adress. Ingen
gränsvakt hade larmat. Detta utesluter inte skrivning efter free, dubbel free,
allocatorfel eller en överhoppad gräns. Kärnlogg: `klog-023-crash.log`.

0.24 utökar diagnostiken med en FIFO-karantän, högst 32 MiB eller 4096
frigjorda block. Vid återanvändning kontrolleras både gränser och fyllnadsmönster.
Dubbel free och realloc efter free stoppas också under karantäntiden.
106 hosttester passerade, inklusive avsiktlig dubbel free och skrivning efter free.
Det är fortfarande en diagnostikversion, inte en konstaterad kraschfix.

0.24 installerades via BGFT task 1169 och hela installerade `app.pkg` lästes
tillbaka med SHA-256
`c618142575f753ddeb9573541936d4413727be58bd52461fe11a0646060714a8`.
Process 234 körde med karantänen bekräftat aktiv. Den passerade de tidigare
kraschpunkterna 317 och 360 shaders, kompilerade alla 682 fångade shaderindata
och länkade grafikprogrammen utan vaktlarm. Presentationsräknaren ökade från 0
till minst 454 och inmatningsräknaren från 1 till 186 under fortsatt
övervakning. En begärd framebuffer från fysisk PS4 visar Roblox riktiga
inloggningssida med `Create Account` och `Sign In`; bilden finns lokalt som
`build/remote-control/frame-024.ppm`. Detta verifierar fysisk rendering i
diagnostikbygget. Det bevisar ännu inte att karantänen är en lämplig permanent
fix eller att gameplay är stabilt.

En read-only debuggeravläsning under den stabila körningen visade 4096
karantänposter, 297696 byte och huvudindex 1623. Karantänen hade alltså redan
kontrollerat och släppt minst 1623 äldre block utan att hitta ändrade
fyllnadsmönster. En enkel skrivning efter free inom de senaste 4096
frigöringarna är därför mindre sannolik; fördröjd återanvändning kan i stället
ha minskat allocatorns samtidiga free/coalescing-belastning eller ändrat
minneslayouten. Det är en hypotes, inte en fastställd rotorsak.

Vid återupptagen avläsning ökade samma körnings presentationsräknare från 522
till 533, fortfarande utan vaktlarm. Kodgranskning visar en ytterligare viktig
skillnad: `evict()` anropar real free medan vaktens gemensamma lås hålls.
0.23 släppte däremot låset före real free. 0.24 ändrar alltså både
återanvändningstid, minneslayout och samtidighet mellan frigöringar. Den rena
karantänloggen avgör inte vilken förändring som hjälpte; huvudindex är dessutom
ett ringindex, inte en total räknare över frigöringar.

Nästa isolerade jämförelse bör behålla gränsvakterna och serialisera real free
som i 0.24 men utan karantän. Jämför uppstartstid, shader/programantal,
presentationer och eventuella kraschregister med den bevarade exakta 0.24-filen.
Behåll 0.24 som återställningspaket och avbryt inte användarens pågående test
för att ersätta det. Ett lyckat enstaka prov räcker inte för att bevisa rotorsak.

## 2026-11-21: heapdiagnostik efter 0.20

0.20-process 225 kraschade efter sista observationen 360 kompilerade shaders och
187 sekunder i AppBridge. SIGSEGV vid 0x5829ee, skrivning till 0x170, motsvarar
`__bin_chunk` i exakt 0.20-ELF: ogiltig länk i en fri chunk. Detta är ännu en
upptäckt av skadad native heap, inte bevis för var den första felaktiga skrivningen sker.
Loggar: `build/remote-control/klog-020-run.log` och `hw020-client.log`.

682 shaderindata fångades i en separat emulatorprofil. En ASan-byggd glslang och
ASan/UBSan-byggd Cordial-översättare körde dem två gånger: 1364 kompileringsförsök,
två förväntade avslag, inga sanitizerfel. SDK:ns exakta `malloc.lo` kördes också
med hostad minnesbackning: åtta trådar, 2,4 miljoner blandade små allokeringar,
calloc/realloc/free och innehållskontroller passerade. Detta är hostkontroller;
det utesluter inte en konsolspecifik minnesskada eller fel i andra runtime-delar.
Källor och rapporter stannar i ignorerade `build/`.

0.21 installerades/hashverifierades men startades aldrig på fysisk PS4. En
API-granskning visade att minnesvakten även måste hantera SDK:ns aligned-allokeringar
för att inte exponera skyddade pekare för musls chunk-headerlogik. Den versionen
är därför ersatt av kandidat 0.22 före fysisk körning.

0.22 har explicit aktiverade native-gränsvakter, inklusive memalign/posix_memalign,
calloc/realloc och malloc_usable_size. Loggen innehåller storlek och kodplatser,
inte användardata. Vakten är diagnostik; den byter minneslayout och är inte en
belagd kraschfix. Under-/överskrivning, blandat ursprung, omallokering, alignment,
överflöden och fyra samtidiga trådar verifieras av `native_heap_guard_test`.
106 hosttester passerade. Fel skrivs till `/data/cordial-heap-guard.log` före abort.

## 2026-11-21: 0.20, uppstartsmätning och senare heapkrasch

0.19-process 222 passerade Lua-initiering men gav senare SIGBUS i `RBX Worker A`.
Kärnloggens RIP 0x581f34 matchar `__bin_chunk` i just 0.19: en `hlt` efter en
misslyckad kontroll av grannchunkens storlek. Stacken går via native strängfrigöring
i `format_vsnprintf`. Det visar upptäckt heapkorruption, inte vilken kod som skrev fel.
Kärnlogg: `build/remote-control/klog-020-preflight.log`. Ingen kvarvarande dump hittades.

0.20 har en begränsad observatör runt AppBridge-starten som rapporterar
uppstartsmarkörer, loggstorlekar och antal shaderkompileringar varannan sekund,
maximalt 120 prover. Inga sessionsdata skrivs ut. Nativebygge, 624 paketfiler,
105 hosttester och isolerad shadPS4-start passerade. I emulatorn passerade AppBridge
på cirka sex sekunder; observatören räknade 617 shaderkompileringar i sista provet.

0.20 installerades via worker-BGFT task 1161. Full installerad hash matchade
`dc49b879707457fd5946b52626bfa9011eb621cf6b8a407e1b32e88917c730d6`.
Process 225 startades via remote. Native libc:s trådlåsningssentinel var 1 både i
menyn och under uppstarten. Därmed är saknad initial trådlåsning inte belagd här.
På fysisk PS4 ökade shaderantalet från 0 till 144 under AppBridge:s första 67 sekunder:
svartskärmen är inte bevis på fullständig deadlock. Fysisk bild och avslutad startup
är ännu inte verifierade i detta prov. Se `build/remote-control/hw020-client.log`.

En direkt registerinsamling kunde inte börja: debuggerns eventanslutning kräver
lokal port 755 och användaren har inte bind-rättighet till privilegierade portar.
Ingen debugger-attach skickades. Stackskanningarna är fortfarande kandidater,
inte registerbaserat verifierade backtraces. Konsolens kraschbacktrace är separat evidens.

## 2026-11-21: fjärrkedjan verifierad med 0.19

0.19 lägger till engångskommandon via FTP för helgmenyn. Ingen ändring av
Roblox-startens svartskärmsfel ingår. Nativebygge och extraktionskontroll av
624 filer passerade. Ett isolerat shadPS4-prov valde A/B/A/saknad modul,
gick tillbaka och startade reservklienten via samma kommandofiler; startup-provet
passerade. Emulatorns bildresultat är inte fysisk grafikverifiering.

På fysisk PS4 avinstallerades endast RBDX00002 via verifierade AppInstUtil-exporter
i ShellCore, sedan installerades 0.19 via Receiver BGFT task 1159. Hela det
installerade paketet lästes tillbaka och matchade SHA256
`feb9f5def1774ea253b91ccba19f706ca066e316da0d897df0a84a4c35f71e5c`.
0.18 finns kvar lokalt som återgång, och dess hash matchade den gamla installationen.
Två externa PRX-filer säkerhetskopierades och var oförändrade efter installationen.
Privata aktivitets-/sessionskataloger (0700) kunde inte läsas genom FTP; deras
innehåll är därför inte backupverifierat. Ingen savedata-radering eller ändring av
katalogernas rättigheter utfördes. Användaren uppgav 200 GB ledigt på konsolen;
FTP kunde inte mäta ledigt utrymme.

Fjärrstart gav process 219 och `MENU ready build=0.19`. Fjärrval A och tillbaka
gav `drawn=65` och en ny menylogg. Native stängning avslutade processen och
asynkron Receiver-aktivering återställde HTTP på både 12801 och 12802.
En andra fjärrstart gav process 222. Workerns tillfälliga systembit återställdes
och lästes tillbaka efter båda starter. Dessa processnummer gäller denna session.

Se [fjärrverktygens instruktioner](../remote/README.md). Journaler och full
paketverifiering ligger lokalt i `build/remote-control/`. Receiver 0.24 håller
bara en BGFT-task per process; nästa paketbyte kräver en ny verifierad
Receiver-installationssession. Okända anropsutfall får inte återförsökas blint.


Kan vi installera Robdux en gång och sedan byta både Cordial och Roblox? Vi provar en del i taget. Horse Trials är speltestat med tangentbord i shadPS4. Helgens mått på framgång är vad vi faktiskt ser på TV:n med en handkontroll.

## Testa 0.18 på fysisk PS4

0.17 loggade JNI_THROWABLE med meddelandet "storage filesystem query failed". Cordials LocalStorage.getAllocatableBytes kastade detta när statvfs misslyckades. 0.18 returnerar noll garanterat tillgängliga byte vid mätfel och loggar STORAGE_SPACE med returkod och felkod. Klienten kan fortfarande reagera på låg lagringskapacitet. Den faktiska fria kapaciteten på konsolen är ännu inte verifierad.

Installera `/data/pkg/Robdux-Helgtest-0.18.pkg` och tryck kryss.

## Testa 0.17 på fysisk PS4

0.16 passerade katalogkontrollerna och nådde Lua-starten. En worker avbröt när android/util/Log saknades vid formatering av ett Throwable. I 0.17 registreras getStackTraceString(Throwable). Den returnerar tom sträng för null och det sparade undantagsmeddelandet för ett Throwable. VM:n har inga Java-stackramar. Meddelandet skrivs även som JNI_THROWABLE i startloggen för att identifiera det ursprungliga felet.

Installera `/data/pkg/Robdux-Helgtest-0.17.pkg` och tryck kryss.

## Testa 0.16 på fysisk PS4

0.15 passerade resurskatalogerna. Den nya kraschen skedde vid libroblox+0x249fca8 efter en stackreservation på 0x114e8 byte. I 0.16 får Orbis-gästtrådar en standardstack på 2 MiB, både med null-attribut och med nyinitialiserade attribut. Klientens uttryckliga stackstorlekar respekteras. Installera `/data/pkg/Robdux-Helgtest-0.16.pkg` och tryck kryss. Fysisk start behöver verifieras.

## Testa 0.15 på fysisk PS4

0.14 passerade /app0 men fick rc=-1 och errno=1 från lstat("/app0/assets"). I 0.15 gäller kernel-stat-reserven även /app0/assets och underkataloger. Sökvägar med föräldrakomponenten .. omfattas inte. Paketeringen kontrollerar att resurskatalogen saknar symboliska länkar. Installera `/data/pkg/Robdux-Helgtest-0.15.pkg` och tryck kryss.

## Testa 0.14 på fysisk PS4

0.13-loggen visade lstat("/") med rc=0 följt av lstat("/app0") med rc=-1 och errno=1. I 0.14 används kernel stat som reserv även för den exakta monteringsroten /app0. Installera `/data/pkg/Robdux-Helgtest-0.14.pkg`, tryck kryss och kontrollera att ASSET_STAT passerar /app0 samt de följande katalogerna. Hela Roblox-starten på fysisk PS4 återstår att verifiera.

## Testa 0.13 på fysisk PS4

Installera `/data/pkg/Robdux-Helgtest-0.13.pkg` och tryck kryss. Emulatorns debugger visade att klienten först kör lstat på /, sedan /app0 och /app0/assets. Loggen omfattar nu även /. Om konsolens native lstat misslyckas för exakt / används kernel stat för samma rotkatalog. Rotkatalogen kan inte vara en symbolisk länk. Hårdvarans ursprungliga returvärde är ännu obekräftat.

## Testa 0.11 på fysisk PS4

Installera `/data/pkg/Robdux-Helgtest-0.11.pkg` och tryck kryss. Loggrader med `ASSET_STAT` visar klientens faktiska stat- och lstat-resultat för paketerade resurser under AppBridge-initieringen. Jämför sökväg, returkod, errno och filtyp med shadPS4. Emulatorn rapporterade katalogtyp för content, content/ och ExtraContent/. Alla 105 värdtester och emulatorns starttest gick igenom.

## Testa 0.10 på fysisk PS4

Installera `/data/pkg/Robdux-Helgtest-0.10.pkg` och tryck kryss i helgmenyn. Den paketerade klienten använder `/data/robdux-weekend-activity-v2` för arbetskatalog, klientlagring och cache. Katalogen återanvänds vid nästa start. Första startens loggrad ska visa den sökvägen och `new=1`. Den tidigare arbetskatalogen finns kvar.

Vid samma krasch, jämför även markörerna `content`, `extra-content` och `prior-crashes` mellan singleton och OTA-registrering. En start som lyckas med den nya katalogen motiverar ett separat test av vilka tidigare data som påverkade felet.

## Testa 0.09 på fysisk PS4

Installera `/data/pkg/Robdux-Helgtest-0.09.pkg`, öppna Robdux Helgtest och tryck kryss en gång. Låt konsolen stå efter eventuell krasch.

I `/data/cordial-client-probe.log` visar `PLAYER_START` om spelarloggen gick att läsa. Varje `PLAYER_STAGE` anger första synliga radnumret för ett känt startmeddelande. Noll betyder att markören saknades i den del som lästes. Jämför `before-bridge-init`, `after-bridge-init` och `before-lua` mellan PS4 och shadPS4. Om samtliga saknas är det fortfarande öppet om klienten gjort andra loggval eller följt en annan startväg.

## Testa 0.08 på fysisk PS4

Installera `/data/pkg/Robdux-Helgtest-0.08.pkg`, öppna Robdux Helgtest och tryck kryss en gång. Låt konsolen stå om appen kraschar.

I `/data/cordial-client-probe.log` visar rader med `PLAYER_START` vilka startmeddelanden Cordial kunde läsa ur den aktuella körningens spelarlogg. I shadPS4 gav både `after-bridge-init` och `before-lua` utfallet `readable=1 controllers=1 coordinator=1 lua=0`. Efter Lua-starten blev även `lua=1`. En nolla betyder att meddelandet saknades i den läsbara delen vid mätningen. Kontrollera även `opened`, `readable`, `bytes` och `error` innan resultatet tolkas.

## 0.06 på fysisk PS4

Efter kryss registrerades speltrådens rör och onSurfaceCreatedNative returnerade. Samtliga efterföljande Activity-anrop för ytan och fokus slutfördes. Även nativeGameGlobalInit, nativeUpdateAdapterInit och nativeAppBridgeV2InitWithParams returnerade. Under nativeAppBridgeStartLuaAppDM fick tråden cordial-guest SIGSEGV vid läsning av adress noll. Klientens senaste loggrad för denna callback är BEGIN. I shadPS4 finns även END för samma bygge.

Konsolrapport 000001BC gäller RBDX00002. Kärnloggen, klientloggen och dumpen sparades lokalt i build. Med tre oberoende loggade returadresser för fönster, skrivning och väntan matchades bibliotekets bas i denna körning till 0x200b00000. Felplatsen är libroblox.so + 0x61dc1e8. Spårningen identifierar ännu inte var det förväntade objektet skulle ha skapats.

## Rörkommandot på fysisk PS4 med 0.05

Efter kryss fick huvudtråden ett giltigt fönster och skrev en byte till fd 28. Speltråden hade anropat registrering av läsänden fd 27 och gick in i poll med obegränsad väntetid. Två FTP-avläsningar slutade vid huvudtrådens väntan på svar. I emulatorn läste speltråden byten och signalerade samma villkorsvariabel. 0.05 loggade inträde i registreringen, inte dess utfall.

0.06 använder ett poll-anrop utan väntetid för att validera filbeskrivaren före registrering i PS4-helgprofilens looper. Den loggar utfallet av kontrollen, genomförd registrering, antal registrerade fildeskriptorer och första väckningsresultat. Kontrollera om speltråden läser kommandot och om onSurfaceCreatedNative returnerar efter kryss på fysisk PS4.

## Svart skärm med 0.04

0.04 passerade initieringen av huvudtrådens händelseloop på fysisk PS4. I två FTP-avläsningar var klientloggen identisk och slutade vid `BEGIN client Activity callback onSurfaceCreatedNative`. `onResumeNative` hade returnerat. Vulkan hade öppnat VideoOut men loggen visade ingen presentation från Roblox. Anledningen till att ytan inte blir klar är ännu okänd.

0.05 lägger till begränsad spårning i klientloggen före och under just detta anrop. Fas 2 visar konvertering från Java-ytan till ett nativt fönster, läsning och skrivning via fildeskriptorer, looperregistrering och villkorsvariabler. Jämför tråd-ID, väntande objekt och resultat med 0.05-körningen i shadPS4. På TV:n väljer man kryss i menyn även för detta prov.

## 0.03 på konsol och nästa prov med 0.04

På fysisk PS4 syntes menyn i 0.03. Kryss valde den inbyggda klienten. Konsolen laddade libSceRandom med returkod 0, körde Roblox-konstruktorerna och JNI_OnLoad och öppnade Vulkan-skärmen i 1280×720. Första loggade fel var `FAIL Activity main-thread looper prepare`. 0.03 skilde inte mellan ett fel i trådens lagring och ett fel när väckningspipen skapades eller konfigurerades. Finaliseringen kördes efter felet. Kärnloggen gav därefter SIGSYS och en anropsadress som i just denna ELF pekar på `_exit@plt`.

0.04 använder PS4:ans eventflagga för att väcka helgklientens Android-händelseloop och läser trådnyckeln med samma PS4-API-familj som skapade den. Filer som appen registrerar kontrolleras fortsatt för läs- och skrivberedskap. För nästa konsolprov, starta 0.04 och välj kryss. Kontrollera `PASS Activity main-thread looper prepared`, därefter `BEGIN client main looper observation` och återkommande `OBSERVE` i klientloggen.

## Krasch på fysisk PS4 med 0.02

Konsolens installerade PKG matchade den lokala 0.02-filen enligt full SHA-256. Felhistoriken registrerade CE-34878-0 för RBDX00002. Kärnloggen angav `PRX_NOT_RESOLVED_FUNCTION` (0xa0020101). Stacken gick från registreringen av libc-funktioner till initiering av `AT_RANDOM` i `auxiliary.cpp`. Returadressen 0x466755 motsvarade instruktionen efter anropet till `sceRandomGetRandomNumber` i den installerade versionens ELF. Konsolens kraschrapportering raderade sin dump när rapporten stängdes.

I 0.03 öppnar startaren menyresursen med fopen och loggar om den hittas. Före klientstart laddar den systemmodulen för slumptal och loggar returvärdet. För hårdvaruprovet, kontrollera `/data/cordial-client-probe.log` efter menyval och att klienten passerar den tidigare felplatsen. Paketet har samma testtitel-ID.

## Kandidat 0.02 för TV-testet

Installera `/data/pkg/Robdux-Helgtest-0.02.pkg` och starta **Robdux - Helgtest** (RBDX00002). Denna testversion väljer modul med handkontrollen. Fyrkant laddar A, triangel laddar B. Efter bokstaven går cirkel tillbaka till menyn. För att följa trestartsprovet kan du även stänga appen och öppna den igen mellan bokstäverna. Cirkel i huvudmenyn provar den saknade modulen. Kryss i huvudmenyn startar den paketerade Roblox-klienten även om väljaren i `/data` är trasig. Options följer klientväljaren vid start.

Modulerna ligger i `/data/robdux-weekend/`. Startaren jämför varje modul med referensen i paketet innan den anropar PS4:ans modulladdare. På TV:n ritar modulens exporterade funktion bokstaven. Startloggen med sökväg, returvärde och ritad bokstav är `/data/robdux-weekend.log`.

624 paketfiler verifierades efter extraktion. I shadPS4 gav handkontrollens menyval A → B → A, sedan felbild vid saknad modul och därefter start av klienten från `/app0`. Fysisk installation, bild och speltest fylls i nedan. PKG SHA-256 är `8626b8d54fb54cd41da27ca040a553a17af063c004581df35cf07e3a6b0d78f5`.

## Före helgen · bygg och packa på datorn

- [ ] Utgå från den speltestade committen `c79bedd3`. Bygg en separat testtitel med ett ledigt titel-ID så att den gamla `RBDX00001` och dess data finns kvar. Den gamla 0.01-PKG:n föregår stödet för externa klientfiler.
- [ ] Förbered **en test-PKG** med en startmeny, en inbyggd reserv och dagens Cordial med den kända Roblox-versionen. Menyn ska kunna starta reservläget även om ett externt val misslyckas.
- [ ] Bygg två små PS4-moduler, A och B, med samma gränssnitt. Varje modul ska själv rita sin bokstav på TV:n. Låt startaren visa sin byggversion och logga vald sökväg, faktiskt laddad modul och eventuell felkod. Då kan vi skilja ett ändrat menyval från ett riktigt modulbyte.
- [ ] Förbered den speltestade Roblox-versionen som extern klient enligt [filförteckningen](EXTERNAL_CLIENT.md). Spara SHA-256 för PKG, moduler och klientfiler i ett lokalt manifest. Prova start, felväg och återställning i shadPS4. Lägg de exakta filnamnen som ska överföras bredvid manifestet.
- [ ] Kontrollera att konsolens testplats är ledig. Spara eventuellt befintligt klientval så att det kan återställas. Håll privata klientfiler och inloggning lokala.

## Lördag · samma PKG, tre starter

Installera testpaketet en gång. Starta först den inbyggda reserven och kontrollera att den syns på TV:n. Lägg sedan modulerna i varsin versionskatalog i testets område under `/data`. Läs tillbaka filerna och jämför hashvärdena med manifestet. Stäng appen helt mellan varje rad.

| Start | Ändring medan appen är stängd | Vad vi ska se på TV:n |
| --- | --- | --- |
| 1 | Välj extern modul A | A och startarens byggversion |
| 2 | Byt valet till extern modul B | B och samma byggversion |
| 3 | Byt tillbaka till A | A igen och samma byggversion |
| 4 | Välj en avsiktligt saknad testmodul | Läsbart fel och möjlighet att starta reserven |

Spara ett foto eller en loggrad per start samt konsolens firmware och paketets hash. Om extern laddning misslyckas, spara felkoden, återgå till reserven och anteckna om A hann börja köra. Ett lyckat A → B → A visar att egna små moduler kan bytas och återställas. En senare körning med hela Cordial-kärnan behövs för att bekräfta att även dess grafik, ljud och inmatning fungerar efter ett byte.

## Söndag · samma Roblox-version från två platser

Det här provet kan köras med Cordial inbyggt i testpaketet även om lördagens externa modul fick problem.

1. Starta den paketerade klienten. Öppna Horse Trials och gå till stallgården. Anteckna om världen laddas och om gång, kamera och E-interaktionen fungerar med handkontrollen.
2. Stäng appen. Lägg samma verifierade klient under `/data/robdux/clients/horse-baseline/`. Kontrollera manifestet efter överföringen. Skriv `horse-baseline` i en tillfällig fil och byt sedan namn på den till `/data/robdux-active-client`.
3. Starta igen. Kontrollera i loggen att klientroten är `/data/robdux/clients/horse-baseline`. Gör om samma runda. Om spelet fastnar, anteckna sista fungerande steg och spara loggen.
4. Stäng appen och återställ utgångsläget. Saknades väljaren från början, ta bort testets väljare så att nästa start använder `/app0`. Fanns ett tidigare val, återställ det. Starta och kontrollera den förväntade sökvägen.
5. Om baslinjen fungerar och en andra kompatibel Roblox-version finns tillgänglig, verifiera APK-signaturen och filerna, lägg versionen i en egen katalog och prova samma byte och återgång. Först då har vi testat ett verkligt Roblox-versionsbyte.

## Fyll i efter testet

| Prov på fysisk PS4 | Resultat, filversion och logg eller foto |
| --- | --- |
| Reservstart och återställning efter saknad modul | |
| Cordial-testmodul A → B → A med samma PKG | |
| Paketerad → extern Roblox-klient → ursprungligt val | |
| Horse Trials med handkontroll på stallgården | |
| Byte till annan Roblox-version och tillbaka, om provat | |
