# Robdux på fysisk PS4 via remote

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
