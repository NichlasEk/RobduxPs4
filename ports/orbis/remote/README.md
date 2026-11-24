# Robdux på fysisk PS4 via remote

## Trådprover och permanent återkopplingsport

På utvecklingsdatorn finns `robdux-debug-callback.service`, aktiverad vid boot.
Den vidarebefordrar endast anslutningar från PS4 `192.168.32.229` till
`192.168.32.88:755` vidare till `127.0.0.1:1755`. Socat kör som `nichlas` med
enbart `CAP_NET_BIND_SERVICE`, `NoNewPrivileges=yes` och skrivskyddat system.
Python har inga permanenta extra rättigheter. Ändrade LAN-adresser kräver en
medveten uppdatering av `/etc/systemd/system/robdux-debug-callback.service`.

```sh
systemctl status robdux-debug-callback.service
python3 ports/orbis/remote/sample-registers.py --pid CURRENT_PID \
  --elf build/EXACT_PACKAGE/client_probe.elf --output build/NEW_SNAPSHOT.json
```

Samplern verifierar titel, aktuella mappningar och tre kodfingerprints mot den
angivna egna ELF-filen. Den pausar kort, läser trådregister/returadresser och
kopplar alltid loss i `finally`. Inga brytpunkter eller kodändringar används.
Med ps4debug-NG 1.3.2 skickas ingen interrupt-notis för SIGSTOP; att invänta
den gav timeout i den äldre samplern. Registeranropen måste fortfarande lyckas.
Proverna visar var trådarna befann sig, inte exakta CPU-procent eller FPS.
Protokollbeteendet kontrollerades mot
[ps4debug-NG 1.3.2](https://github.com/Pharaoh2k/ps4debug-NG/blob/1.3.2/debugger/source/debug.c).

Återgång för reläet: `sudo systemctl disable --now robdux-debug-callback.service`.
Det ändrar varken debuggern på konsolen eller systemets generella portpolicy.
Fysisk callback genom reläet och nekad vidarebefordran från annan källadress
verifierades 2026-11-22.

Kör från Cordial-repot. Verktygen använder den befintliga debuggern och
Receiver-klienten i syskonrepot `Doom3-Ps4`. Cordials Linux-MCP kan inte styra
PS4-systemets paketinstallation eller dess native helgmeny, därför används
konsolens egna fjärrverktyg här.

## Den aktuella konsolsessionen

`build/remote-control/shell-session.json` och `worker-session.json` gäller bara
samma obrutna konsol-/processlivstid. Efter omstart: upptäck processer på nytt,
verifiera titel, firmware 9.60, modulkartor och kodfingerprints, initiera Receiver
LNC/BGFT och skapa en ny verifierad worker/RPC-session. Återanvänd aldrig gamla
PID/adresser efter omstart. Anslut inte tomt till payload-port 9090.

```sh
python3 ports/orbis/remote/launch-robdux.py --pid VERIFIED_WORKER_PID --stub VERIFIED_RPC_ADDRESS
python3 ports/orbis/remote/menu-command.py a
python3 ports/orbis/remote/menu-command.py back
python3 ports/orbis/remote/menu-command.py fallback
python3 ports/orbis/remote/close-robdux.py --session build/remote-control/shell-session.json
python3 ports/orbis/remote/resume-receiver.py --session build/remote-control/shell-session.json --worker-session build/remote-control/worker-session.json
```

Menykommandon: `a` = fyrkant, `b` = triangel, `back` = cirkel,
`fallback` = kryss, `configured` = Options. Ett kommando skickas via tillfällig
FTP-fil och rename. Menyn förbrukar det en gång och accepterar bara en knapp
som är giltig på aktuell skärm. Kontrollera `/data/robdux-weekend.log` efteråt.
Detta är menystyrning, inte verifierad Roblox-gameplayinput. Skicka inte
menykommandon medan klienten kör: de kan ligga kvar till nästa meny.

`replace-robdux.py` är begränsat till RBDX00002. Det kräver en journal med
hashverifierad lokal återgång, aktuell installerad hash och full återläsning av
kandidaten i `/data/ps4remote/`. Befintlig app måste vara avslutad. Verktyget
journalför före avinstallation och varje installationssteg och återförsöker
inte okända utfall. Det raderar inte sparfiler. Avsluta med BGFT-status och
full hash av `/user/app/RBDX00002/app.pkg`; ett lyckat API-anrop räcker inte.

Receiver 0.24 håller en installationstask per process. `release-install-slot.py`
kan frigöra vår workers lokala slot efter att BGFT rapporterat hela överföringen
och installerat paket har hashverifierats. Verktyget verifierar workeridentitet,
nativekod och förväntat taskvärde före en jämförd fyrabytesändring av `ownedTask`.
Det raderar eller avbryter ingen plattformstask. Detta verifierades efter task 1161.
Nycklar, sessiondata, paket och debuggerjournaler ska stanna lokalt.

Efter att workern återaktiverats: kör `collect-launch.py <startjournal>` för en
framgångsrik start vars resultat ännu inte hämtats. Resultatanropet frigör LNC:s
asynkrona slot. Två ohämtade resultat gjorde att nästa start returnerade
`0x80020023` (EAGAIN); efter hämtning av båda resultaten startade 0.20.
Resultatanropet får inte upprepas vid okänt utfall.

For an explicitly requested restoration of an earlier exact package, use
`replace-robdux.py --operation restore` with a new verified preflight. This
selects a separate one-shot restore journal without overwriting the earlier
replacement journal. All title, rollback, staging, process and task checks still
apply; an existing restore journal still blocks a retry.

`collect-launch.py` also accepts `launch_not_observed` after a successful native
submission. A submitted ticket exists even if the process exits quickly or
startup is rejected asynchronously. The worker must be awake and identity/code
checks must pass. Collection remains one-shot; this does not authorize relaunch.

`summarize-menu-profile.py <directory>` summarises the two native menu timing
logs without reading session files. See [measurement limits](../graphics/MENU_PROFILE.md).

## Starta debuggern via GoldHEN BinLoader

En lokal kopia av ps4debug-NG 1.3.2 finns i
`artifacts/ps4-probe/ps4debug-ng-1.3.2.bin`. SHA-256 är
`28829f48465d3dfdf97afc15f01edafd8802f8213c44635af6f21e0e8b48c8f6`.
Kopian hämtades från den fastlåsta upstream-releasen med devkitets
`prepare_payload.py` och verifierades före överföringen.

När debuggerport 744 avvisar anslutningen och GoldHENs BinLoader är igång,
kör från Cordial-repot:

```sh
python3 /home/nichlas/ps4-remote-devkit/tools/ps4remote/probe/debug_client.py load
python3 /home/nichlas/ps4-remote-devkit/tools/ps4remote/probe/debug_client.py version
```

`load` verifierar payloadens SHA-256 och skickar sedan hela filen till
192.168.32.229:9090. Gör ingen tom portkontroll mot 9090. `version` verifierar
att debuggern faktiskt kör på port 744. Överföring och verifiering journalförs
i `artifacts/ps4-probe/jobs/`. Detta flöde verifierades på firmware 9.60
2026-11-23. Upptäck aktuella processer och mappningar efter starten innan
processpecifika operationer. Om payloadkopian saknas kan samma fastlåsta
release hämtas med:

```sh
python3 /home/nichlas/ps4-remote-devkit/tools/ps4remote/probe/prepare_payload.py
```

## Förbered lagringstest via debuggern

Kontrollera aktuella processer efter payloadstart:

```sh
python3 /home/nichlas/ps4-remote-devkit/tools/ps4remote/probe/debug_client.py processes
```

Verifiera titel-ID med `inspect` innan ett processpecifikt test. Robdux använder
RBDX00002, Receiver RMTT00001. PID ska hämtas från den aktuella körningen.
Den tidigare sparade worker-sessionen kan tillhöra en avslutad process.
Receiver-hälsa kontrolleras från Doom3-Ps4 med
`python3 tools/ps4remote/receiver-client.py health`. En öppen TCP-port innebär
inte att HTTP-tjänsten svarar. Vid kontrollen 2026-11-23 svarade debuggern,
Receiver var PID 68, HTTP-hälsokontrollen på 12801 fick timeout och workerport
12802 avvisade anslutning. Robdux körde inte. Inget lagringstest hade utförts.

Testet ska köras i Robdux process med verifierad kod från installerat paket.
Montera befintliga RobduxCacheV2 och mät kvoten. Skapa unika testfiler och
variera namn, mode och open-flaggor ett i taget. Behåll exklusiv skapning för
att undvika att skriva över befintliga filer. Efter lyckad skapning, skriv
flera block, synkronisera, läs tillbaka och jämför innehållet. Mät kvoten igen,
ta bort endast testets egna filer och kontrollera att utrymmet återkommer.
Journalför resultat och städa endast den montering som testet självt öppnade.
