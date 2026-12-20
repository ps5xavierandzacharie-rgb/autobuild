# Autobuild

Gemaakt door **ikbenyfer**. (Heette eerst YF Auto Decorator; het bestand heet nog steeds `yf.auto-decorator.geode`, zodat updaten en je instellingen blijven werken.)

Geode-mod voor Geometry Dash (Windows en Android) die je eigen levels automatisch decoreert, in de leveleditor.
Gemaakt voor **GD 2.2091** en **Geode 6.1.0** of nieuwer.


## Installeren en updaten

1. Installeer [Geode](https://geode-sdk.org) voor Geometry Dash 2.2091 (Windows of Android, 32 en 64 bit).
2. Download `yf.auto-decorator.geode` bij [Releases](https://github.com/ikbenyfer/yf-auto-decorator/releases/latest) en zet het in `Geometry Dash\geode\mods`.
3. Daarna hoef je dat nooit meer te doen: klik in het hoofdmenu op de rode knop naast de Geode-knop en kies **Update**. De mod haalt de nieuwe versie op, controleert het bestand en herstart het spel als je dat wilt.

## Ranks en keys

Zonder key ben je **Player**. Met **Insert Key** in hetzelfde menu krijg je een andere rank:

- **Beta Playtester** krijgt nieuwe onderdelen als eerste. Een beta-key werkt alleen voor de speler voor wie hij gemaakt is.
- **Dev** kan in het devmenu keys maken en aan- of uitzetten, en kiezen welke rank een onderdeel mag gebruiken. Een dev-key werkt alleen op de eerste computer waarop hij gebruikt wordt. Wijzigen kan alleen met schrijfrechten op deze repository, via een ingelogde [GitHub CLI](https://cli.github.com).

Alle onderdelen en alle versies zijn open voor iedereen. De knop **Update** haalt de nieuwste versie.

## Deco Blocks

Vooraan in het bouwmenu staan het **Deco Block**, het halve blok en twee slopes met het logo. Ze zijn onzichtbaar tijdens het spelen en hebben geen hitbox. Zet ze neer waar je decoratie wilt.

- **Only Background** maakt alleen de achtergrond en decoreert verder alleen je Deco Blocks. Alle andere blokken blijven zoals ze zijn.
- **Deco Style**: selecteer eerst een of meer Deco Blocks en geef ze een eigen stijl. Zonder selectie geldt de keuze voor nieuwe Deco Blocks.
- **No hitbox**: decoreert ook blokken zonder hitbox. **Layer**: de editorlaag waar de decoratie op komt.
- **Song ID** in Build Level: bouwt op de beat van een eigen nummer en downloadt het als dat nodig is.
- **Main Game Song** in Build Level: bouwt op een van de 22 nummers van het spel zelf.
- **NCS** en **Saved** naast Song ID: kies een nummer uit de NCS-lijst of uit je opgeslagen nummers.
- **Main Game Song**: heb je een nummer vervangen met de mod **Jukebox** (een NONG), dan volgt het level dat nummer. Die nummers zijn blauw.
- **Betere beat sync**: klikken vallen op geluiden die je echt hoort, ook bij shuffle en bij nummers waarvan het tempo een beetje schuift. De snelheid van elk deel volgt het tempo en de drukte van het nummer.
- **Platformer** (tab in Build Level): levels in platformermodus, elke keer een ander en met dezelfde seed steeds hetzelfde, met alle 10 moeilijkheden. Elke kamer wordt eerst uitgespeeld in een simulatie van het spel; wat daar niet te halen is, krijg je niet.
  - **Rooms**: 3 tot 100 kleine kamers van één scherm met een portaal naar de volgende. Elke kamer heeft één idee, een eigen kleur, een naam en een nummer (geïnspireerd op How to Platformer van TheArmyAnts).
  - **Obby** en **Only Up**: met orbs en pads, en je kiest zelf hoeveel checkpoints er komen (0 mag ook).
  - **Boss Fight**: kom langs de aanvallen en raak de knop aan het eind van elke ronde.
  - **Ship Boss**: vlieg met een ship om de baas heen en ontwijk lasers uit zijn ogen en handen, vuisten en kristallen (geïnspireerd op Kristal van akreik).
  - 16 thema's, bewegende platforms en spikes die mee versierd worden, en automatische muziek uit het spel of van Newgrounds.
- **Boss fight** in Extras: het level eindigt met een baas, of het hele level is een gevecht. Elk thema heeft een eigen baas, die op de beat lasers uit zijn ogen schiet en blokken gooit. Met **New boss** krijg je elke keer een nieuwe baas; met een seed steeds dezelfde.
- **Daily Challenge** in het menu van de mod: elke dag (UTC) krijgt iedereen met dezelfde versie van de mod hetzelfde nieuwe level, met een andere moeilijkheid en een ander thema.
- **Use triggers** in Build Level: effecten op de beat, zoals pulsen, zoom, kantelen, schudden, glitch en bewegende blokken. Met **Trigger Effects** kies je welke. Ze veranderen alleen hoe het level eruitziet.
- Wave-delen gebruiken steile slopes; in de makkelijke levels ook brede.
- Demons hebben in ship, UFO en swing spikes op alle muren, en in de wave is de weg naar een coin smaller dan de gewone weg.
- **Extras**: *Show route* (stippen laten een weg door het level zien), *Gets harder* (het level begint makkelijker en eindigt op de gekozen moeilijkheid) en *Random name*.

## Nieuwe levelbouwer

Gebruikt elke orb, pad, portal en vorm, plus slopes, en maakt elke keer een ander level. Elke vorm is aan en uit te zetten, ook de cube. Het level begint met de vorm, mini en snelheid uit de levelinstellingen.

In Build Level kies je verder de lengte (bijvoorbeeld `1:30`, hoogstens 5 minuten), de ruimte tussen de vormen (0% = meteen wisselen), hoeveel frame perfects je wilt op 60, 120 en 240 FPS, en met **Orbs & Portals** welke orbs, pads en portals mee mogen doen. **Remove Level** stopt ook het genereren.

**Smooth gamemode changes** (onder **Space**) laat je in de lucht van vorm wisselen, zonder eerst terug naar de grond te gaan.

**Surprise Me** bouwt een level met alles willekeurig. Elk level krijgt 3 coins, elk op een eigen, veel moeilijkere zijroute (een smalle tunnel of een keten van orbs); is daar geen plek voor, dan komt er geen coin, zodat je elke coin kunt overslaan; uit te zetten bij **Orbs & Portals**.

Bij **Orbs & Portals** kies je bovenin een vorm, zodat je orbs, pads en portals per vorm uitzet. Zonder **Ship Firework** staan er in de ship alleen orbs die je moet raken. **End at song** maakt het level zo lang als de song, en je kunt kiezen bij welke seconde de song begint.

**Deco Spikes** staan naast de Deco Blocks. Met **Spikes** aan krijgen gewone spikes ook de stijl; hun vorm en hitbox blijven gelijk.

Een beta-versie verlaten: rode knop in het hoofdmenu, dan **Leave Beta**.

## Feedback

Iedereen kan in hetzelfde menu op **Feedback** klikken. De tekst komt als issue in deze repository (daar heb je een gratis GitHub-account voor nodig) en alle devs zien hem in het devmenu bij **Feedback**.

In `online/config.json` staan alleen hashes van keys, nooit de keys zelf of spelersnamen. Nieuwe onderdelen in `src/Online.cpp` beginnen zonder rank en zijn dan alleen voor beta playtesters.

## Installeren

1. Sluit Geometry Dash.
2. Zet `yf.auto-decorator.geode` in `<Geometry Dash>\geode\mods`.
3. Start het spel. De mod *Node IDs* (`geode.node-ids`) is verplicht.

## Gebruiken

1. Open je level in de editor en klik op de ronde blauwe knop met de spiraal, linksboven naast ongedaan maken.
2. Kies een thema met de pijlen of met **Search Themes** (33 thema's, zoals Slaughter, Tidal Wave, Jungle, Castle, Arcade en Circus, waaronder Aqua, Candy, Halloween, Christmas, Desert, NULL en Nullscapes), zet de schuiven goed en klik op **Generate Decoration**.
3. Sla je level gewoon op. De decoratie bestaat uit normale GD-objecten.

| Knop | Wat het doet |
| --- | --- |
| Analyze | Telt blokken, spikes, slopes, structuren, gaten en secties |
| Preview | Laat het resultaat zien zonder iets te plaatsen |
| Generate Decoration | Plaatst de decoratie en vervangt eerder gegenereerde decoratie |
| Regenerate | Hetzelfde met een nieuwe seed |
| Undo Decoration | Draait de laatste generatie terug |
| Remove Generated | Haalt alleen gegenereerde objecten weg, ook na opnieuw openen |
| Objects | Objecten van deze stijl aan- of uitzetten |
| Presets / Save Preset | Eigen instellingen laden en opslaan |
| Backups | Opent de map met back-ups |

Dezelfde seed, instellingen en hetzelfde level geven altijd hetzelfde resultaat.
**Full sky** staat standaard aan: de mod tekent dan een volledige lucht en past de achtergrond- en grondkleur aan de stijl aan.
Zet het uit om je eigen achtergrond te houden. Met **Background** op 0% komt er helemaal geen achtergrond.
Klik op een gekleurd vakje om een kleur van het palet aan te passen.

## Zelf een level laten bouwen

Maak een nieuw, leeg level en klik in het menu op **Build Level**. Elke moeilijkheid heeft een eigen knop, van Easy tot Extreme Demon.
Eén klik bouwt een speelbaar level, decoreert het en kiest er muziek bij. Elke klik geeft een ander level.

- Kies de lengte (0:30 tot 3:00) en welke vormen mee mogen doen: ship, ball, UFO en wave. De cube doet altijd mee.
- Elk level wordt voor het plaatsen door een simulator uitgespeeld. Lukt dat niet, dan wordt het niet geplaatst.
- Staan er al eigen blokken in het level, dan bouwt de mod niets. Een eerder gebouwd level wordt na een vraag vervangen.
- **Remove Level** haalt het gebouwde level weer weg. Gebouwde objecten staan in de groepen 9959 en 9960.
- **Auto Music** kiest een van de 21 nummers uit het spel, passend bij de stijl en de drukte van je level. Werkt ook voor eigen levels.

## Wat er gemaakt wordt

- **Achtergrond:** lucht, zon of planeet, en drie lagen met diepte en mist ertussen. Er zijn 16 scènes, zoals stad, bergen, bos, vulkaan, fabriek, ruimte en gevangenis. Per sectie van het level wisselt de scène.
- **Blokken:** uitgewerkte binnenkant (panelen, baksteen, kristal, printplaat, lavascheuren, ribben, aarde), randen met druipers, gras of sneeuw, en licht en schaduw.
- **Zwevende blokken** krijgen pilaren, kettingen of licht.
- Staat er al een achtergrond in je level, dan blijft die plek vrij.

Geen enkel object is breder of hoger dan het spel aankan. Grotere objecten verdwijnen tijdens het spelen aan de rand van het scherm.

## Veiligheid

- Bestaande objecten worden nooit verplaatst, veranderd of verwijderd.
- Er komen alleen decoratieobjecten in, altijd met *No Touch* aan. De mod controleert elk object nog een keer bij het plaatsen.
- Blokken en spikes die door triggers bewegen, worden overgeslagen.
- Voor elke generatie wordt een back-up gemaakt. Lukt dat niet, dan gebeurt er niets.
- Gegenereerde objecten zitten in twee groepen uit 9961-9996 en gebruiken 18 vrije kleurkanalen (vanaf 999 omlaag).

Een back-up terugzetten: importeer het `.gmd`-bestand met de mod *GDShare*. Het level komt er als kopie bij.

## Goed om te weten

- *Ctrl+Z* maakt objecten ongedaan, maar niet de kleuren van Full sky. Undo Decoration en Remove Generated doen dat wel, zolang je de editor niet sluit.
- Undo Decoration weigert als je na het genereren zelf iets hebt veranderd. Gebruik dan Remove Generated.
- Standaard komen er hooguit 40.000 objecten bij (instelbaar). In grote levels wordt de decoratie dan dunner, verdeeld over het hele level.

## Uitbreiden

Eigen presets staan als JSON in de configmap van de mod, in `presets`. Daar passen `Midnight_Gold.json` en `Toxic_Lab.json` als voorbeeld.
Extra objecten gaan in `objects.json` in dezelfde configmap; zie `src/PresetStorage.cpp` voor de velden. ID's die het spel niet kent, worden overgeslagen.

## Zelf bouwen

Nodig: Geode SDK in `C:\GeodeSDK` (of `GEODE_SDK`), LLVM/clang-cl en Visual Studio Build Tools.

    build.bat               -> build\yf.auto-decorator.geode
    build.bat dev           -> versie met zelftest in het spel
    tests\run-tests.bat     -> tests van analyse en generator

De objectenlijst `src/ObjectTable.inc` is gemaakt met `tools/gen_database.py` uit `tools/objects-2.2091.tsv`, een lijst die uit het spel zelf is gelezen.

## Delen

Deze mod is grotendeels met AI geschreven. De Geode Index wijst zulke mods meestal af. Zelf gebruiken mag gewoon.
