# Robdux Bridge för Android

**Implementerad och verifierad mot fysisk PS4 den 27 december 2026.**
Se [README.md](README.md) för användning och bygginstruktioner.

![En mobil och en spelkonsol förbundna med ett turkost ljusspår](app/src/main/res/drawable-nodpi/bridge_banner.webp)

## Idén

Efter en omstart av PS4 ska jag kunna ta fram mobilen, välja min konsol
och starta Robdux ABI-brygga v6 utan att slå på datorn. Mobilen och PS4:an
finns på samma lokala nätverk. När jag öppnar Robdux på konsolen ska jag
kunna gå direkt vidare till spelet.

Det avgörande är att **bryggan faktiskt blir aktiv**. En fil som kopierats
via FTP ligger kvar på disken men säger ingenting om vad som körs.

## Så ska appen kännas

1. **Första gången** visas en tom lista och knappen **Lägg till PS4**.
   Fälten för namn och IP-adress är tomma. Jag väljer själv ett namn,
   till exempel *Vardagsrummet* eller *Sovrummet*.
2. **Nästa gång** är senast vald konsol markerad. Namn och IP-adress syns
   tillsammans ovanför knappen **Starta bryggan**. Har jag flera PS4:or
   räcker ett tryck på en annan konsol för att byta.
3. **När jag trycker på Starta** gäller åtgärden bara den valda konsolen.
   Knappen spärras medan försöket pågår. Appen ska undvika dubbelstart.
4. **Efteråt** visar appen ett tydligt resultat. Om den saknar bekräftelse
   ska den säga det. Jag ska kunna försöka igen utan att skriva in adressen.

Det ska gå att ändra namn, uppdatera en IP-adress och ta bort en konsol.
Appen ska ha svensk och engelsk text. Inga adresser ska följa med i APK:n,
i skärmbilder för publicering eller i säkerhetskopior. Profilerna hör hemma
på telefonen. Appen ska inte leta efter konsoler eller starta något i bakgrunden.

## Vad resultatet betyder

| Text i appen | När den får visas |
| --- | --- |
| Aktiv | Den valda konsolen har bekräftat att rätt brygga är aktiv. |
| Redan aktiv | Bryggan var igång redan före försöket. Ingen ny start behövdes. |
| Kunde inte nå konsolen | Appen saknar kontakt med vald PS4. Visa vilken konsol det gäller. |
| Kunde inte bekräfta start | Kontakten lyckades men appen saknar ett säkert besked om bryggans status. |

En tidigare lyckad start får aldrig presenteras som aktuell status efter
en omstart. Varken en öppen nätverksport eller en överförd fil räcker som
bekräftelse.

## Vad som finns lokalt

<img src="app/src/main/res/drawable-nodpi/bridge_mark.webp" alt="Robdux Bridge-ikon" width="104">

- Ett fristående Android-projekt i `ports/orbis/bridge-android/` i samma
  repo som PS4-porten. Gradle-konfigurationen har kontrollerats.
- En genererad ikon och en bred illustration i blått och turkos.
- Utkast till konsolprofiler, lokal lagring, validering av privata
  IPv4-adresser och kontroll av v6-filens storlek och SHA-256.
- Ett ofärdigt FTP-försök i `Transfer.kt` och `BridgeSession.kt`.
  Det löser en annan uppgift och ingår inte i målet för appen.

Gränssnittet är ofärdigt. Ingen APK har byggts, signerats, installerats
eller publicerats. Inget startförsök har gjorts från telefonen. Den
[publicerade PS4-versionen 1.17](https://github.com/NichlasEk/RobduxPs4/releases/tag/ps4-v1.17.0)
är fristående från Android-prototypen.

## När arbetet återupptas

Första frågan är om konsolen kan erbjuda en uttryckligen godkänd start
och en tillförlitlig bekräftelse för just Robdux-bryggan. Den delen är
olöst. Bekräfta det innan mer tid läggs på filöverföring.

- [ ] Kontrollera att en ren installation saknar sparade namn och adresser.
- [ ] Lägg till två konsoler, byt mellan dem och starta om appen. Kontrollera
      att rätt val återställs och att ändring och borttagning fungerar.
- [ ] Prova tappad nätverkskontakt, dubbeltryck och utebliven bekräftelse.
      Inget av fallen får visa en felaktig grön status.
- [ ] Verifiera hela flödet på en egen fysisk PS4 efter omstart med datorn
      avstängd. Kontrollera även att den andra konsolen förblir orörd.
- [ ] Testa den signerade APK:n på Android före publicering i samma
      GitHub-repo. Publicera APK och kontrollsumma när huvudfunktionen är
      verifierad.
