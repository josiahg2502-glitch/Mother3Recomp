# Setup and controls

## Windows HD Remaster

Nobody has played this version from start to finish yet, so keep a copy of your saves and report what
looks or sounds wrong.

Extract the ZIP to a new folder and open `Mother3Recomp.exe`. The first launch asks for your GBA BIOS and your MOTHER 3
ROM; then pick a language and choose **Play**. Saves are kept in `saves/`. To bring one over from v1.0.8 or another emulator, use
**Settings → Import a save file**.

The HD view works in all eight languages and needs a graphics card with OpenGL 3.3. While playing,
press **F11** and choose **Graphics** to change the camera zoom or the HD field resolution.
You can choose 540p, 1080p, 4K or Auto. Auto starts at 1080p on most computers and goes down to 540p
where that is too slow. At 4K, slower graphics cards may drop below 60 fps.
**Escape exits the game.**

On a screen with HDR turned on in Windows, **Graphics → HDR lights** makes lamps, lit windows and fires shine
brighter; other colors stay the same. Screenshots of an HDR game can look too bright in other programs.

The Doorknob stereo sound is built in and needs no setup.

## Game files

Supply your own MOTHER 3 ROM. Desktop builds request a GBA BIOS; Android can use its built-in BIOS substitute. ROMs and BIOS dumps are not included in the downloads.

- **One file, eight languages.** With the original Japanese ROM, or one that is already patched to English v1.3,
  Spanish, Brazilian Portuguese, German, Italian, Russian or French, you can play in any of them: English, Japanese,
  Español, Português (Brasil), Deutsch, Italiano, Русский and Français. The translations are built in. You do not need
  to look for patches, and your own file is never changed.
- All eight have the HD view, the bonus features and full speed, and so do English v1.2 and HQ Audio, which
  can only be played as they are.
- **Other patches:** the launcher's Mods page accepts IPS, IPS32, BPS and UPS patches. A version the game does not know
  may run more slowly or use the original view.

<details>
<summary>ROM and BIOS identification</summary>

SHA-1 values:

- Japanese ROM: `4f0f493e12c2a8c61b2d809af03f7abf87a85776`
- English v1.3: `306fb8874533b0fd0796208faa8bed2db4ae77fb`
- English + HQ Audio: `4ffe71ce5c5e1e8d9be5fbd09968b60787169b21`
- Retail GBA BIOS: `300c20df6731a33952ded8c436f7f186d25d3492` (16 KiB)

</details>

## Launch

- **Windows:** extract the ZIP and open `Mother3Recomp.exe`.
- **Linux / Steam Deck:** extract the archive and open the included launcher. Ubuntu/Debian users need `libsdl2-2.0-0` and `libgl1`. Steam Deck users can add the launcher as a Non-Steam Game.
- **Android:** install the APK, open the app and select your game files. Preserve app data when updating to keep saves.

Keep the executable with its bundled libraries and assets. Back up saves before changing builds or patches.

## Launcher

The first launch asks for your BIOS and ROM in your system's file picker, and then for your language. After that,
MOTHER 3's own launcher opens: the party walks around outside Tazmily while you pick **Play**, **Settings**,
**Controls** or **Mods**. Everything it shows is drawn from your ROM; no game art ships with the download.

- **Language** (the first line under Settings): the game, the launcher, the menus and the bonus features all change to it.
  Each language has its own saves, because names are written in its own letters: a game begun in one is not in the
  others. The save you already have stays with the language you played it in. The translations are the work of fans;
  the window where you choose names them, and so does `assets/languages/CREDITS.md`.
- **Settings:** window flavor (the game's Plain to Melon), display mode, window size, scaling, screen colors,
  volume, **Button prompts**, **Frame rate**, **Import a save file** and **Change game files**.
  The Windows HD build sets the field view and audio automatically.
- **Import a save file:** bring over a save from another emulator (mGBA, VBA, RetroArch, My Boy!, etc.). Pick its
  battery save (`.sav` or `.srm`, not a save state). It goes to the language you have chosen,
  and your current save there is kept as a `.bak` file in `saves`.
  On Android, use **Import a save from another emulator** on the setup screen.
- **Frame rate (smooth):** on a 100 Hz or faster screen (120, 144, 165, 240 Hz...), extra pictures are drawn between
  the game's own frames, each at its own moment, so scrolling, walking and the battle patterns move in smaller steps.
  This is on by default and works in the HD view and in the original renderer. In the game it is **Smooth motion** under
  Graphics (F11). The launcher shows your screen's rate, such as **144 (smooth)**. The game itself still runs at
  its normal speed. On a 60 Hz screen it has no effect, and the launcher says so. If your screen is fast but the
  game still shows 60 fps, choose **Smooth (always)**, which skips the screen check.
- **Save anywhere (F11):** ten slots of your own, plus an **Autosave** made whenever you enter a new map. Loading the
  autosave never changes what you saved at a frog. Switch it off in the same place.
- **Speed (F11):** fast-forward, rewind and **Battle speed** (2x to 4x, music included; combos get harder to time).
  **Quick menus and saving** shortens doors, menus and saving and leaves the music alone. It starts off.
- **Bonus Features (title menu, the star in the game's START menu, or Bonus in the launcher):** the music room, scene theater, battle memory, boss rush, combo
  practice, making-of, Where was I? and past dialogue on one page. Fights and records use the party and the foes of your
  furthest saved game, and never change it. What needs a saved game stays dark until there is one. All of them are also in
  the F11 menu under Extras while you play; photo mode is only there, since it needs a place to photograph.
- **Music room (F11, Extras):** every song of the Sound Player, sorted by chapter. Battle songs show their beat and how
  near a combo hit has to be, and can be heard with a sleeping foe's heartbeat. The game waits exactly where it is.
- **Battle Memory gallery (F11, Extras):** every foe you have met on its own stage. A plays its attacks, LEFT turns it
  around once you have seen its back, SELECT leaves only the stage. R shows the foes you have not met too.
- **Photo mode (F10, or F11, Extras):** the game waits while you move the view with the arrows and bring it nearer with L
  and R. START chooses a look, a frame, a soft background and whether words are in the picture. A saves it in 4K in the
  `photos` folder beside the game; a postcard also carries the name of the place.
- **Where was I? (F11, Extras):** the chapter, the place, who is with you, what happened in the chapters before and what was
  said last. After three days or more it comes up by itself when you continue; **Recap after a break** changes that.
- **Past dialogue (F11, Extras):** everything that was said, by chapter and place, to read again. It is kept in
  `story-log.txt` beside the game from this version on; **Keep past dialogue** turns it off.
- **Text size (F11, Graphics) and Text speed (F11, Speed):** the window people speak in at three sizes, and words that come
  slower or up to four times as fast, whatever was chosen when the game began.
- **Run with B (F11, Speed):** running without charging first. **At a press** starts it with B while you walk and another press
  ends it; **While held** lasts as long as you hold B. **As in the original** is the standard.
- **Sorting goods:** SELECT in the Goods menu puts them in order: food first, the strongest at the top, then cures, what helps
  in fights and what can be worn. **Sort goods with SELECT** (F11, Speed) turns it off.
- **Scene theater (F11, Extras):** the story's scenes are kept as you see them, by chapter and place. A plays one from its
  start, in the picture you use now; the pages turn by themselves, START leaves it. Scenes from before this version are not
  there. They lie in the `scenes` folder beside the game, about 80 KB each; **Keep scenes for the theater** turns it off.
- **Combo practice (F11, Extras):** the game's own practice fight against any foe you have met, asleep and harmless, with your
  party of the moment. Eight attacks make a round. Every hit on the beat counts, up to sixteen in a row, and long combos
  score far more than short ones. The best score of each foe is kept in `combo-scores.txt` beside the game. SELECT leaves.
- **Boss rush (F11, Extras):** the 23 big fights of the story, one after another or one alone, with your present party, rested
  before each. It opens once you have seen the ending; START on its first page opens it sooner. SELECT leaves a fight. Your own game
  waits meanwhile and is not changed. The best run is kept in `boss-rush.txt`.
- **Making-of gallery (F11, Extras):** places of the game with the original on one side of a line and the remaster on the other.
  Left and Right slide the line, A takes the colors away so only form, light and shade are left, and R shows the people the
  same way, from the few colors they were drawn with to the ones they have now. Places from later chapters stay hidden
  until you reach them or press START.
- **Updates:** **Updates** at the bottom of the launcher, or **System → Check for updates** in the F11 menu. The new version
  is checked before it is installed; saves and settings stay, and the old version is kept in `update/previous`.
- **Original graphics (F12 or a press on the right stick):** switches between the remastered picture and the game as it
  looked in 2006, at any time. Also under **Graphics** in the F11 menu.
- **Art style (F11, Graphics, or the launcher's Settings):** **Original** shows the game's own pixels and colors, only wider.
  **Faithful**, the standard, keeps those colors and the original sprites and adds soft light and shadows. **Vivid** is the
  bold look of version 2.0.
- **Characters (F11, Graphics):** the original sprites, or sprites with added light and shade, whichever art style you play in.
- **Lettering and Battle backgrounds (F11, Graphics):** the game's own pixels or smooth lines, whichever art style you play in.
- **Battle lights (F11, Graphics):** PSI, fire and lightning light up the foes and the stage, and glow on an HDR screen.
  Off leaves the attacks smooth but without their light.
- **Water reflections (F11, Graphics):** rivers, pools and springs show who and what stands by them, and rings spread
  around whoever wades in.
- **Scene lighting (F11, Graphics):** key scenes of the story have warmth, shade and glow set by hand.
- **Changing Tazmily (F11, Graphics):** the light over the village follows the chapters of the story.
- **Weather and air (F11, Graphics):** puddles stay for a while after rain, fog lies in the dark woods, and dust floats in the light from windows.
- **Wind and breath (F11, Graphics):** grass gives way to feet, banners and washing stir, and breath shows in the snow.
- **Chapter titles and credits (F11, Graphics):** clean lettering, chapter titles before a view of the place ahead, and the pictures of the credits in HD.
- **Water and fire nearby (F11, Audio):** rivers, waterfalls and fires are heard softly from where they are.
- **Room echo (F11, Audio):** caves, halls and the church answer the game's sound with a light echo.
- **Rumble (F11, Controller):** you feel hits, SMAAAASHes, PSI and quakes, and a soft tap for every combo hit on the beat.
  **Off**, **Soft** or **Full**.
- **Living world (F11, Graphics):** butterflies, falling leaves, chimney smoke and footprints in snow in the HD view, and a
  slow move closer in long talks. Turn it off for the plain original scenes.
- **Combos (F11):** if combos feel off, pick **Tap along** and tap A to the beat; the timing is then set for you.
  **See the beat**, under Accessibility, shows it in fights.
- **Accessibility (F11):** all of it starts off.
  - **Less flashing** holds back sudden bright flashes, in fights and in the story. Darkness still comes at once.
  - **Color help** moves colors apart for eyes that see red, green or blue weakly.
  - **One hand** puts everything needed on one side. Left: stick or D-pad to walk, LB for A, LT for B, a press on the stick for
    the menu, Back for the map; or W A S D, E for A, Q for B, Space for the menu, R for the map. Right: right stick to walk, RB
    for A, RT for B, Start for the menu, Y for the map; or the arrow keys, right Ctrl for A, right Shift for B, Enter for the menu,
    / for the map. The mouse alone also plays the whole game.
  - **See the beat** closes a ring in on two marks, which light up on the beat of a fight, for combos without the sound.
  The game waits while this menu is open.
- **Controls:** pick a GBA button, then press the new key or controller button; whichever you press is the one
  that changes (Escape cancels). On controllers the left stick always moves; the D-pad is the rebindable second input.
- **Getting around:** each page shows its buttons at the bottom. B (or Z / Escape) goes back, and LB / RB
  (or Q / E) jumps between Settings, Controls and Mods.
- **Button prompts:** the game's own text ("press the A Button") shows the button you actually use: Xbox,
  PlayStation or Nintendo labels, or your keyboard key, switching when you change controller. Set a fixed style
  in Settings if you prefer.
- **Mods:** put `.ips`, `.bps` or `.ups` patches in the `mods` folder (the page has an **Open mods folder**
  button) and tick them. Mods that change game code are marked *slower*: they run in compatibility mode.
- On builds with a **Field view** selector, **Wide 16:9** shows more of the map in towns, fields, rooms and battles. The field draws the real
  map into the sides and battle backgrounds continue their pattern. Menus keep the original 3:2 view with black
  sides. At the edge of a map both sides go black by the same amount, so the picture stays centred, and screen wipes stay black outside. The bezel is not used in widescreen.
- **Bezel (Windows):** built from your ROM on first launch in your window flavor; F10 hides it.

## Controls

| Action | Keyboard |
| --- | --- |
| Move | Arrow keys |
| Confirm / cancel | X / Z |
| L / R | C / V |
| Start / Select | Enter / Right Shift |
| Toggle bezel (Windows) | F10 |
| Runtime menu (desktop) | F11 |
| Original or remastered graphics | F12, or press the right stick |
| Exit (desktop) | Escape |

Controllers move with the left stick (the D-pad works too). Rebind keys and buttons on the launcher's Controls page.

## Known issues

- Above 60 Hz at 4K, the largest maps show fewer pictures a second than a 144 Hz display can.
- In a few pools, fine lines of water show in the foam right below the wall.

When reporting a problem, include the app version, device/OS, patch version, steps and any error text.

[Downloads](https://github.com/josiahg2502-glitch/Mother3Recomp#download) · [Credits](https://github.com/josiahg2502-glitch/Mother3Recomp/blob/master/CREDITS.md)
