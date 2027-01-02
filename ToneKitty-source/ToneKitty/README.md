# ToneKitty

30 amps (25 guitar, 5 bass), 25 cabs (19 guitar, 6 bass) with two movable mics, 22 pedals, 238 presets, a NAM A2 capture player and a gang of cats who react to your playing.

## Getting a Windows build
1. Make a new empty repository on GitHub.
2. Upload everything in this folder, keeping the folder structure. **`.github/workflows/build.yml` must be there**, it does the building.
3. Open the **Actions** tab and wait for the green tick.
4. Open the finished run and download **ToneKitty-Windows**. Follow `INSTALL.txt` inside.

## Getting top-rated captures of the real gear
The most downloaded captures live on TONE3000. Their makers let you use them freely, but only the maker may pass the files on, so they can't be built into ToneKitty. (Please don't upload downloaded captures to a public GitHub repository either.) Instead:

1. Pick an amp and press **Captures** (for a drive pedal: right-click it).
2. **Get captures of the real one** lists hand-picked pages for that amp, or opens the whole list with the most downloaded first. TONE3000 needs a free account to download.
3. Download what you like. ToneKitty watches your Downloads folder for 15 minutes and loads new captures, or zips of them, into that amp by itself.

**A pack recorded at several gain settings becomes a whole amp.** ToneKitty reads the gain setting from the file names ("GAIN 3", "Gain 7.5", "MAX"), so turning GAIN walks through real recordings. If the pack holds more than one channel (say RED - MODERN and ORANGE - VINTAGE), you choose under **Captures** which one is the normal channel and which is the boost or lead switch. For the Rectifur, start with the *Dual Rectifier Rev G 1998 full gain pack*.

**Cabs:** press **Load IR** on the Cabs tab to get impulse responses of the real cab the same way. Packs are kept per cab, and you switch between them in that menu.

You can also load or drop `.nam` files and `.zip` packs yourself. A2 and older A1 files both work. If a capture already includes a speaker, ToneKitty notices and keeps its own cab off for that amp; untick that under **Captures** if it guessed wrong. Captures are copied into ToneKitty's own folder, so you can clean out Downloads.

## The knobs up top
- **GATE** is the one noise control. It listens to your clean guitar and closes before and after the amp, so with the strings muted you get silence even with loud interference. To set it automatically: **...** menu, **Set my gate**, hands off the strings for 3 seconds. Your setting stays put when you change presets (you can switch that off in the same menu). Fully left is off.
- Delay and reverb always run after the gate, in any slot, so their tails ring out.
- **TUNE** transposes chords and single notes up to 12 semitones either way.
- **DOUBLE** adds a second take on the other side.
- Right-click any knob for **MIDI learn** (use an expression pedal on the Whammeow treadle or the wah).
- The **...** menu has quality, metronome, tempo-synced delays, automatic input level and window size.

## Amps
These run real captures of real hardware. At each capture's own setting you hear that capture; turning Gain moves between captures and trims the input the way the pot would, and the tone knobs apply the difference the real tone circuit would make.

| ToneKitty | Inspired by | Real capture inside |
|---|---|---|
| Fur-ender Twin Reverpurr | Fender Twin Reverb | Fender TwinVerb, Tim R |
| Fur-ender Basscat '59 | Fender '59 Bassman | Sovtek MIG50 (Bassman circuit), Mikhail K |
| Fur-ender Mewluxe Purrverb | Fender Deluxe Reverb | Fender Princeton, GuitarML |
| Meowshall Purrplexi 100 | Marshall Super Lead 1959 | Magnatone Super Fifty-Nine (plexi circuit), Tim R |
| Meowshall JCM-9 Lives | Marshall JCM800 2203 | Marshall JVM crunch and OD1, Phillipe P |
| Pawx AC Purrty | Vox AC30 Top Boost | Vox AC15, Phillipe P |
| Mewsa Boopie Dual Rectifur | Mesa/Boogie Dual Rectifier | Mesa Mini Rectifier, GuitarML, corrected for the missing speaker load |
| Mewsa Boopie Mark IIC Purr | Mesa/Boogie Mark IIC+ | Mesa Mark IIB and Mark IIC+, GuitarML |
| Purrvey Fifty-One Fuzzy | Peavey 5150 | Peavey 5150 block letter, Helga B; 5150 II, Tim R |
| Soldameow Slow Blink 100 | Soldano SLO-100 | Jet City (Soldano design), Tim R |
| Ginger Rockerfurb 100 | Orange Rockerverb 100 | Orange Rockerverb (Axe-Fx), Tom C |
| Feedmeow BE-Hungry 100 | Friedman BE-100 | Ceriatone King Kong, George B |
| Bogpurr Catnipstasy | Bogner Ecstasy | Bogner Ecstasy Blue circuit, GuitarML; King Kong, George B |
| Diezelpaw VH-Fur | Diezel VH4 | nearest relative: Peavey JSX Ultra, Helga B |
| MEWGL Powerhairball | ENGL Powerball | ENGL Savage (Axe-Fx), Tom C |
| Hisswatt Dr. Paw 103 | Hiwatt DR103 | nearest relative: Laney GH100S clean, Phillipe P |
| Dumblepuss Overfed Special | Dumble Overdrive Special | Dumble-style kit amp, GuitarML |
| Meowland Jazz Chorpuss 120 | Roland JC-120 | none available, component model |
| Clawney Ironpurr 120 | Laney Ironheart 120 | Laney GH100S, Phillipe P |
| Purrvv Purrnerator 120 | Revv Generator 120 | Revv G4, GuitarML; power amp, Sascha S |
| Purrvey 6505 Lives Plus | Peavey 6505+ | Peavey 6505+, Helga B |
| EVHiss 5150 III Claws | EVH 5150III (red channel) | EVH 5150 III, Helga B |
| Driftpaw Purrple Nightmare | Driftwood Purple Nightmare | Driftwood Purple Nightmare, Tudor N |
| KSPurr Furious Ceres | KSR Ceres | KSR Ceres, Jason Z |
| ToneKitty The Djentlecat | original djent amp | Yerasov Meshuggah, Roman A |

The Mini Rectifier was recorded straight off the amp with no speaker connected, which hides the big low end and sharp top a Rectifier gets from its cab. Those are put back, more so on the MODERN switch. It is still a stand-in for the bigger amps: for the real thing, load the pack mentioned above.

No shareable capture exists for the VH4 or the DR103, so those two start from the closest relative and are voiced towards the real thing. For any amp marked otherwise, a capture you load yourself (**Captures** button) will always beat my stand-in.

The amp shelf is sorted by how much dirt an amp makes:
- **Clean**: Twin Reverpurr, Mewluxe Purrverb, Dr. Paw 103, Jazz Chorpuss 120
- **Crunchy**: Basscat '59, Purrplexi 100, JCM-9 Lives, AC Purrty, Rockerfurb 100, Overfed Special
- **Chonky**: everything heavier
- **Bass**: the five below, each tagged clean, crunchy or chonky

### Bass amps
Voiced from published control ranges and circuit type; no bass amp captures were available to measure against.

| ToneKitty | Inspired by | Pairs with |
|---|---|---|
| Ampaw S-Vee-Tabby | Ampeg SVT | Ampaw SV-Tuna Fridge 8x10 |
| Ampaw Purrtaflex B-15 | Ampeg Portaflex B-15 | Ampaw Purrtaflex 1x15 |
| Catlien-Kruegerr 800 Arr-Bee | Gallien-Krueger 800RB | Catlien-Kruegerr Neo-Nap 4x10 |
| Aguilpurr DB-Fur 751 | Aguilar DB 751 | Aguilpurr Deep Nap 2x12 |
| Darkclaws Microtabbies 900 | Darkglass Microtubes 900 | Darkclaws Void Box 2x12 |

Picking a bass amp from the shelf also switches to its cab, and picking a guitar amp switches back.

Clawney Ironpurr extras: **Pre Boost**, **Watts** (turn down for earlier power-amp breakup at the same loudness), **Dynamics**, **Tone** and **EQ Shift**.

The Djentlecat extras: **Tight** (low cut before the gain), **Chug** (tuned thump on each palm mute), **Clank** (pick attack), **Gate** (its own fast gate).

## Pedals
| ToneKitty | Inspired by |
|---|---|
| ISPaw Decimewtor | ISP Decimator |
| MX-Purr Dyna Chomp | MXR Dyna Comp |
| Cry Kitty Waaah | Cry Baby wah |
| Ibanyaz Tabby Screamer | Ibanez Tube Screamer |
| Klawn Catnaur | Klon Centaur |
| Bossy Cat Mews Driver | Boss Blues Driver |
| Furtone O.C. Kitty | Fulltone OCD |
| Horizon Nap Pawcision Drive | Horizon Precision Drive |
| ProClaw RAT Catcher | ProCo RAT |
| Bossy Cat Dis-Paw-tion | Boss DS-1 |
| Bossy Cat Heavy Mewtal | Boss HM-2 |
| Electro-Hairmonix Big Fluff | EHX Big Muff |
| Dunpaw Furr Face | Dunlop Fuzz Face |
| Bossy Cat EQ-Kitty | Boss GE-7 |
| MX-Purr Phase 9 Lives | MXR Phase 90 |
| Bossy Cat Chorpuss | Boss CE-2 chorus |
| Electro-Hairmonix Electric Mewstress | EHX Electric Mistress |
| MX-Purr Carbon Copycat | MXR Carbon Copy |
| Strymeow Nine-Timeline | Strymon TimeLine style delay |
| Strymeow Big Pspsps | Strymon BigSky style reverb |
| DigiKitty Whammeow | DigiTech Whammy |
| ToneKitty Meowdulator | original: turns notes into meows |

Drive pedals with a **REAL CAPTURE** tag run captures of the real pedal: Tabby Screamer (TS9 captured across its whole DRIVE knob, GuitarML), Pawcision Drive (Phillipe P), RAT Catcher (GuitarML), Dis-Paw-tion (DS-1 at gain 6 and max, Keith B), Heavy Mewtal (HM-2 at three settings, Peter N), Big Fluff (Little Big Muff, GuitarML). **The Catnaur is a full circuit model of the Klon Centaur**, built from the values in Jatin Chowdhury's open-source KlonCentaur project, because the shareable Klon-type captures had defects you could hear as a whine on bright notes. Every part of it moves with GAIN, clean path included, like the real one. The Mews Driver, O.C. Kitty and Furr Face are circuit models, because no freely shareable captures of those turned up.

**Your own pedal captures:** right-click any drive pedal to get or load captures, or drop `.nam` files or a `.zip` on it. Pick up to 8 settings of the same pedal at once and DRIVE moves between them. If the file names say the gain (like `gain 6` or `drive@3`), each lands at that spot on the knob; otherwise they are spread from cleanest to dirtiest. Level and Tone keep working. Tone3000 has large sets for the OCD, Blues Driver, Fuzz Face and more.

**Pedal order:** a pedal you add drops into its usual place by itself: Whammeow and Meowdulator first (they need to hear a clean string), then wah, compressor, fuzz, overdrive, distortion, EQ, gate, phaser and flanger. Chorus, delay and reverb go after the amp. All presets follow that order too. Drag pedals anywhere you like afterwards; **...** menu, **Sort my pedals into the usual order** puts them back.

**Meowdulator:** pick a note or chord and let it ring for one full meow; holding on stretches the "ow". Fast picking gives one finished meow after another. SENS sets how hard you have to pick, LENGTH how long a meow takes, KITTEN how small the cat is, BEND how much the pitch slides. It always listens to your clean guitar, wherever you put it.

## Cabs
| ToneKitty | Inspired by |
|---|---|
| Mewsa Boopie Oversized Loaf 4x12 | Mesa oversized 4x12 |
| Meowshall 1960-Eh? 4x12 | Marshall 1960A |
| Meowshall Wicker Catbed 4x12 | Marshall basketweave 4x12 |
| Fur-ender Twin Reverpurr 2x12 | Fender Twin 2x12 |
| Fur-ender Mewluxe 1x12 | Fender Deluxe 1x12 |
| Fur-ender Basscat 4x10 | Fender Bassman 4x10 |
| Pawx Blue Collar 2x12 | Vox 2x12 Blue |
| Ginger Purr-C 4x12 | Orange PPC412 |
| Catzilla Fatboi 2x12 | Zilla Fatboy 2x12 |
| Bogpurr Slant-Eared 4x12 | Bogner 4x12 |
| Diezelpaw Rear-Loafed 4x12 | Diezel 4x12 |
| MEWGL Pro-Hairball 4x12 | ENGL Pro 4x12 |
| Feedmeow Double Dinner 4x12 | Friedman 4x12 |
| Hisswatt Fe-Fane 4x12 | Hiwatt/Fane 4x12 |
| Dumblepuss EV-Purr 1x12 | Dumble EV 1x12 |
| Meowland Jazz Chorpuss 2x12 | Roland JC 2x12 |
| Scratchless Odd-Socks 2x12 | Matchless 2x12 |
| Purrvey Fifty-One Fuzzy 4x12 | EVH/Peavey 4x12 |
| Soldameow Slow Blink 4x12 | Soldano 4x12 |
| Ampaw SV-Tuna Fridge 8x10 | Ampeg 8x10 (bass) |
| Ampaw Purrtaflex 1x15 | Ampeg B-15 1x15 (bass) |
| Catlien-Kruegerr Neo-Nap 4x10 | GK style 4x10 with horn (bass) |
| Aguilpurr Deep Nap 2x12 | Aguilar style 2x12 with horn (bass) |
| Darkclaws Void Box 2x12 | modern sealed 2x12 (bass) |
| ToneKitty Big Dog 2x15 | original: Lulu-sized 2x15 (bass) |

## The kitties
They live around whatever gear is on screen, dance and mosh when you play, stop when you stop, and fall over and glare if you clip. Play for about two and a half minutes without a long break and everyone joins one big circle pit around the amp. There is exactly one Bobbi, one Lulu and one stinky grey cat nobody wants to stand next to. When Lulu gets bored she chases her own tail until she is too dizzy to stand. After a full minute of silence the whole gang falls asleep, each in its own way, and your next note scares them all awake. The **...** menu sets how many kitties show up (A few, Just right, Full pile). Click one to boop it.

## Mics
The cabs are built from recordings of real speakers with the mic at the cap, 5 cm out and 12 cm out. Dragging a mic from the centre towards the edge gets darker and warmer, and so does backing it away with Distance.

## Presets
Sorted by genre. Each one is a parody-named starting point built from the kind of rig that style (or that record) is known for. They were checked by playing a riff in the right tuning through every preset and comparing drive and tonal balance with captures of real mic'd amps. They were not matched against the original recordings, so expect to nudge Gain and Bass for your own pickups.

### Purrfect Basics
- **Crispy Clean Kitty**: starting point: sparkling clean
- **Edge of the Couch**: starting point: edge of breakup
- **Everyday Crunch**: starting point: crunch rhythm
- **Mean Meow Rhythm**: starting point: tight modern metal
- **Solo Zoomies**: starting point: singing lead
- **Iron Claw**: forged-steel British high gain, pre boost on

### Classic Rock Cats
- **Back in Black Fur**: two-guitar Aussie hard rock (1980)
- **Hairball to Hell**: Aussie highway anthem (1979)
- **Thunderstruck Under the Bed**: fast single-note Aussie intro (1990)
- **Whole Lotta Fluff**: UK blues-rock giant riff (1969)
- **Smoke on the Water Bowl**: the first riff you learned (1972)
- **La Purrange**: Texas boogie (1973)
- **Don't Fear the Vacuum**: spooky arpeggios (1976)
- **Bohemian Catsody**: layered UK arena lead (1975)
- **Hotel Cat-ifornia**: harmonised 70s lead
- **Sultans of String**: clean fingerstyle quack (1978)
- **(I Can't Get No) Catisfaction**: 1965 fuzz riff
- **Treats for Nothing**: cocked-wah MTV riff (1985)
- **Purradise City**: top-hat stadium closer (1987)
- **Walk This Whisker**: strutting Boston funk-rock riff (1975)
- **More Than a Feline**: layered mid-forward arena rhythm (1976)
- **Won't Get Fleaed Again**: windmill power chords (1971)
- **Baba O'Meowley**: big open power-chord entrance (1971)
- **Stairway to Kitten**: the solo, not the intro (1971)
- **Sweet Home Ala-paw-ma**: southern twang riff (1974)
- **Free Purrd**: the endless southern solo (1973)
- **Carry On Wayward Stray**: Kansas-sized riff rock (1976)
- **Black Catty**: southern stomp boogie (1977)

### Blues & Rock 'n' Roll Cats
- **Pride and Purr**: Texas shuffle (1983)
- **Slow Napping in a Warming Room**: smooth modern blues (2006)
- **Overfed and Singing**: fusion lead
- **Johnny B. Good Kitty**: 50s rock and roll (1958)
- **Little Whisker**: rotary-ish clean chords (1967)
- **Wicked Game of String**: drippy tremolo-bar ballad (1989)
- **The Krill Is Gone**: singing minor blues with short notes (1969)
- **Cross-Toes**: live power-trio blues burner (1968)
- **Red Mouse**: slow late-60s blues (1967)
- **Still Got the Fleas**: crying ballad lead (1990)
- **Lonely Tom**: fuzzy garage-blues octave riff (2011)
- **Eur-paw**: endless-sustain Latin rock lead (1976)
- **Texas Fluff**: big-string Texas instrumental

### Prog & Psychedelic Cats
- **Comfortably Plump**: soaring prog solo (1979)
- **Shine On You Lazy Kitty**: four-note prog intro (1975)
- **Sunspot of Your Love**: late-60s power trio woman tone
- **Purrple Haze**: psychedelic fuzz (1967)
- **Voodoo Chonk**: wah and fuzz jam (1968)
- **Meal Time**: clocks, then that giant solo (1973)
- **21st Century Scratchoid Kitty**: snarling proto-prog fuzz (1969)
- **Tomcat Sawyer**: Canadian power-trio shimmer crunch (1981)
- **Set the Controls for the Heart of the Sunbeam**: space-rock drift (1968)
- **Pull Me Under the Bed**: prog-metal radio epic (1992)
- **Lateral-puss**: spiralling odd-time art metal (2001)
- **Jam-bean**: talkbox-and-gallop art metal (2006)

### Punk & Pop-Punk Cats
- **Basket Cat**: punk plexi (1994)
- **All the Small Kittens**: pop-punk chug (1999)
- **Blitzkrieg Hop**: four chords, no brakes (1976)
- **Anarchy in the Litter Box**: sneering 70s UK wall (1976)
- **London Clawing**: choppy UK punk stabs (1979)
- **Dammit, Cat**: fast pop-punk octave hook (1997)
- **What's My Cage Again**: bouncy pop-punk arpeggio to crunch (1999)
- **Self-Groom**: loud-quiet SoCal punk (1994)
- **American Kitty-ot**: huge modern punk plexi (2004)
- **The Kibble**: sunny power-pop crunch (2001)
- **Sugar, We're Goin' Meow**: mid-2000s emo-pop (2005)
- **Welcome to the Black Purrade**: theatrical emo anthem (2006)

### Glam & Arena Rock Cats
- **Purruption**: brown-sound tapping (1978)
- **Pawnama**: party brown sound (1984)
- **Sweet Kitten O' Mine**: top-hat intro lead (1987)
- **Welcome to the Jungle Gym**: sunset-strip rhythm (1987)
- **Livin' on a Chair**: talkbox-era stadium rock (1986)
- **Pour Some Kibble on Me**: huge stacked glam (1987)
- **Pawtograph**: chiming arena hook (1983)
- **Rock You Like a Furricane**: German arena crunch (1984)
- **The Final Cat-down**: Swedish stadium fanfare solo (1986)
- **Kickstart My Cat**: motorbike glam riffing (1989)
- **Hot for Treat-cher**: blistering brown shuffle (1984)
- **Nothin' But a Good Nap**: party rock crunch (1988)
- **Cherry Pie-thon**: greasy sunset-strip groove (1990)
- **Alone Again, Unless You're Holding Tuna**: harmonised power-ballad lead (1987)

### Grunge Cats
- **Smells Like Tuna Spirit**: Seattle verse-chorus (1991)
- **Come As You Purr**: watery grunge clean (1991)
- **Even Meow**: funky Seattle crunch (1991)
- **Black Hole Nap**: swirly drop-D psych (1994)
- **Cat in the Box**: sludgy talkbox groove (1990)
- **A-Lives (All Nine)**: soaring Seattle anthem (1991)
- **Would Chew?**: brooding harmonised grunge (1992)
- **Them Fishbones**: lurching 7/8 riff (1992)
- **Litterium**: quiet verse, big-fuzz chorus (1991)
- **Heart-Shaped Litter Box**: raw mid-90s noise (1993)
- **Outshed**: drop-D sludge in 7 (1991)
- **Plush Mouse**: jazzy-chord grunge ballad crunch (1992)
- **Itch Me, I'm Sick**: fuzz-pedal worship (1988)

### Alternative & Indie Cats
- **Cherub Fluff**: fuzz wall (1993)
- **Creepurr**: quiet-loud alt (1992)
- **Everlounge**: drop-D drive (1997)
- **Under the Fridge**: warm clean funk (1991)
- **Seven Kitten Army**: octave stomp (2003)
- **Mr. Bitey-Side**: jangly indie (2003)
- **Last Bite**: garage crunch (2001)
- **Plug In Tabby**: fuzz-factory riff (2001)
- **Where the Streets Have No Mice**: dotted-eighth chime (1987)
- **Every Breath You Shed**: muted add9 pop (1983)
- **Song Mew**: woo-hoo! rat-pedal blast (1997)
- **Where Is My Mouse?**: surf-tinged loud-quiet classic (1988)
- **Buddy Howly**: crunchy nerd-pop (1994)
- **Bullet with Butterfly Treats**: despite all my rage (1995)
- **Paranoid Cat-droid**: jagged art-rock breakdown (1997)
- **Do I Wanna Nose?**: slinky desert-indie riff (2013)
- **Supermassive Black Fur**: falsetto fuzz-funk (2006)
- **Boys Don't Fur-y**: bright post-punk jangle (1979)
- **Just Like Catnip**: dreamy layered new wave (1987)
- **Take Me Meow-t**: danceable angular indie (2004)
- **Boulevard of Broken Dishes**: lonely-road crunch chorus (2004)

### Classic Heavy Metal Cats
- **Off The Rails**: the runaway-train riff (1980)
- **Breaking the Vase**: British twin-lead metal (1980)
- **Run to the Sills**: galloping NWOBHM (1982)
- **Ace of Spayeds**: filthy speed rock (1980)
- **Holy Clawver**: epic mid-tempo heavy metal (1983)
- **Electric Feline**: twin-guitar steel (1982)
- **The Paw-trooper**: galloping harmony charge (1983)
- **Hairballs to the Wall**: Teutonic stomp (1983)
- **Mr. Meowley**: mystic organ-metal swagger (1980)
- **Heavy Metal (Food Bowl)**: forged British steel, modern take

### Thrash Cats
- **Master of Puppies**: scooped downpicked thrash (1986)
- **Enter Sandbox**: black-album wall (1991)
- **Raining Cats**: relentless thrash (1986)
- **Hairy Wars**: technical thrash (1990)
- **Symphony of Shredded Curtains**: mid-tempo stomp (1992)
- **Cattery**: acoustic intro, then chaos (1986)
- **One (Life Left)**: bone-dry scoop and machine-gun picking (1988)
- **Sad But Chew**: down-a-step heavyweight groove (1991)
- **Paws Sells**: strutting thrash with a bassline (1986)
- **Caught in a Mouse**: NYC mosh classic (1987)
- **South of Kitten**: slow evil crawl (1988)
- **A-Rise and Shine**: Brazilian death-thrash (1991)

### Doom & Stoner Cats
- **Iron Meow**: the original doom riff (1970)
- **Purranoid**: proto-punk metal (1970)
- **No One Nose**: desert mids (2002)
- **Children of the Gravy**: downtuned gallop where doom began (1971)
- **Dragon-nap**: colossal stoner drone (1992)
- **Green Meowchine**: desert rock through a bass cab (1992)
- **Fur-neralopolis**: filthiest fuzz doom (2000)
- **Nap Mountain**: towering sludge and feedback

### Groove & Death Metal Cats
- **Cowcats From Hell**: Texas groove, solid-state bite (1990)
- **Left Paw Path**: Swedish buzzsaw (1990)
- **Laid to Nap**: southern groove metal (2004)
- **Flying Tails**: pick-scrape prog death (2005)
- **Walkies**: the swaggering 12/8 stomp (1992)
- **Hammer Smooshed Face**: New York death metal (1992)
- **Crystal Meowntain**: technical Florida death (1995)
- **Slaughter of the Sofa**: Gothenburg buzzsaw (1995)
- **Red Collar**: modern groove-metal stomp (2006)
- **Fluff and Thunder**: white-whale sludge gallop (2004)

### Nu Metal & Rap Metal Cats
- **Napping in the Name Of**: drop-D rap metal (1992)
- **Chop Sushi**: drop-C chaos (2001)
- **Down With the Zoomies**: percussive nu metal (2000)
- **Duali-kitty**: masked Iowa crush (2004)
- **Shredded Blinds**: seven-string nu metal (1994)
- **One Step Closer to the Treats**: radio nu metal (2000)
- **Break Stuffed Mice**: one of those days (1999)
- **Bulls on Pawrade**: toggle-switch wah riff (1996)
- **Freak Off the Leash**: seven-string scoop and creep (1998)
- **Pawpercut**: tight layered nu metal (2000)
- **Wait and Knead**: masked Iowa debut (1999)
- **Psycho-sofa**: stadium-sized masked stomp (2008)
- **Down With the Sick-on-the-Carpet**: staccato monkey-noise riff (2000)

### Alternative & Industrial Metal Cats
- **My Own Sunbeam**: shoegaze metal (1997)
- **Du Cat**: industrial German stomp (1997)
- **Stinkfish**: hypnotic drop-D pulse (1996)
- **Beautiful Felines**: swinging shock-rock stomp (1996)
- **March of the Purrs**: violent machine rock (1994)
- **Thunder Hiss '65**: horror-movie groove (1992)
- **Head Like a Bowl**: synth-rock bite (1989)

### Metalcore & Post-Hardcore Cats
- **Nap-mare**: twin-lead arena metal (2010)
- **Dinnersday**: UK metalcore (2017)
- **Can You Feed My Heart**: electronic metalcore (2013)
- **The End of Hairball**: melodic Massachusetts metalcore (2004)
- **Unholy Con-fur-sions**: Orange County harmonies (2003)
- **Fur Does Fall**: Welsh scream-along (2005)
- **Carry-On Carrier**: Byron Bay breakdown (2007)
- **King for a Nap**: theatrical post-hardcore (2012)
- **If It Means a Lot to Mew**: big emotional Florida ballad (2009)
- **Sleepwalking the Cat**: synth-soaked UK metalcore (2013)

### Djent & Modern Prog Metal Cats
- **Djentle Paws**: the perfect djent chug
- **0-0-0-0-1-0-0-0**: open-string djent, everything up
- **Icarus Has Nine Lives**: djenty bounce (2010)
- **MEOWFO**: prog tapping (2009)
- **Knead**: polyrhythm machine (2008)
- **Hairy Roller**: eight-string stomp (2020)
- **The Slumbering**: sleepy cult djent (2023)
- **Drop-A Dumpling**: downtuned beatdown
- **The Mice Is Wrong**: whirlwind polymetric djent (2012)
- **Rational Glaze**: cyclic Swedish eight-string (2002)
- **Stranded on the Shelf**: pitch-pedal squeal groove, roll the treadle (2016)
- **Silvera Paws**: pick-scrape French groove (2016)
- **Purrzerker Mode**: modern fanned-fret chaos

### Deathcore Cats
- **Counting Mice**: barking hardcore in drop A (2016)
- **Clawed In**: spiteful blast-and-stomp deathcore
- **Traitorous Treats**: lowest-of-the-low slam chug
- **Purrple Panic Chords**: dissonant panic-chord hell tone
- **To the Hellfur**: goblin-vocal blast epic (2021)
- **No Kitty for a Coward**: the pig-squeal breakdown one (2009)
- **Sunbeam // Eater**: dissonant surgical deathcore (2022)
- **Purrgatory**: atmospheric tremolo-picked dread

### Clean & Ambient Cats
- **Cosmic Catnip**: ambient post-rock swells
- **Pspsps Pads**: shimmer pads
- **Under the Milky Whey**: jangling 12-string-style shimmer (1988)
- **Your Paw in Mine**: cinematic crescendo post-rock (2003)
- **Nothing Else Matters But Dinner**: fingerpicked metal ballad clean (1991)

### Wild & Weird Cats
- **Here Kitty Kitty**: your guitar literally meows
- **Alley Cat Fight**: angry distorted meows
- **Know Your Kitten**: whammy-pedal solo two octaves up (1992)
- **Seven Kitten Stomp Box**: octave-down riff pedal (2003)
- **Whisker Harmony**: instant fifth-up harmony lead
- **Auto Pounce**: funky auto-wah

### Bass Cats
- **Fat Cat Fingers**: starting point: round, warm fingerstyle bass
- **Big Black Fridge**: starting point: classic rock bass, tube head into the 8x10
- **Bass of Spayeds**: overdriven pick bass thunder (1980)
- **For Whom the Collar Bell Tolls**: distorted church-bell intro (1984)
- **Roundascratch**: clanky prog pick bass (1971)
- **Another One Bites the Dust Bunny**: dry disco-rock groove (1980)
- **Slap Happy Paws**: modern slap: deep lows, bright top
- **Around the Yarn**: aggressive slap-funk rock (1999)
- **Longmew**: bouncy 90s punk bassline (1994)
- **Hiss-ism**: growly prog metal in odd time (2001)
- **Hissteria**: synth-fuzz arena bass (2003)
- **Purrfect Glue**: modern metal bass that sits under low guitars
- **Sub-Tabby Dub**: deep dub weight with echo
- **Comb Together**: swampy late-60s thump (1969)
- **N.I.P.**: wah-wah bass solo doom (1970)
- **Meowney**: odd-time cash-register groove (1973)
- **Y.Y.Zzz**: growling prog trio gymnastics (1981)
- **Take the Purr Back**: slap-to-stomp rap-metal bass (1992)
- **Tommy the Actual Cat**: thwacking funk-metal weirdness (1991)
- **Forty Six & Mew**: winding tribal prog-metal line (1996)
- **Dig in the Litter**: brbr-deng! nu-metal slap (2000)
- **Longneck Bottle Doom**: fuzzed-out stoner low end
- **Claws of the Abyss**: deathcore low-end grind

## Credits and licence
Amp and pedal captures: the NAM_models collection (pelennor2170 on GitHub, GPL-3.0; Tim R, Helga B, Phillipe P, Jason Z, Tudor N, Tom C, George B, Keith B, Peter N, Sascha S, Roman A, Mikhail K) and GuitarML ToneLibrary (GPL-3.0). Speaker recordings: the free Soundwoofer community library. Capture player for your own files: NeuralAmpModelerCore by Steven Atkinson (MIT). Framework: JUCE. Fonts: Lilita One and Barlow Condensed (SIL Open Font License).

Because GPL captures are built in, the plugin as a whole is under **GPL-3.0** (see `LICENSE`). Using it on your own music has no strings attached, paid or not. If you give or sell the plugin to other people, you must also offer them this source code under the same licence.

All product names belong to their owners and are only mentioned to say what inspired a sound. Amp and pedal names are parodies; no affiliation with any manufacturer.
