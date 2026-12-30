# catppuccin-ps5

[Catppuccin](https://github.com/catppuccin/catppuccin) for the interface of a jailbroken PS5, in all four flavors and with any accent, plus Google Sans as the font.

![The Welcome page in Mocha, with lavender as the accent](docs/home.jpg)

![Settings in Mocha](docs/settings.jpg)

## Install

1. Download `catppuccin-ps5.elf` from the [releases](https://github.com/sidharthify/catppuccin-ps5/releases).
2. Load it on your jailbroken PS5 like any other payload.

The interface restarts once, and then it's Mocha with lavender. To keep it after a reboot, put the file last in your autoload list.

## Changing colors

Edit `/data/catppuccin-ps5/config` on the console, for example over FTP, and load the payload again. It holds a flavor and an accent:

```text
macchiato peach
```

Flavors are `latte`, `frappe`, `macchiato` and `mocha`. Accents are `rosewater`, `flamingo`, `pink`, `mauve`, `red`, `maroon`, `peach`, `yellow`, `green`, `teal`, `sky`, `sapphire`, `blue` and `lavender`.

## Removing it

Take it off your autoload list and restart. Nothing of Sony's was changed. The files it made are in `/data/catppuccin-ps5` and `/data/ps5-theme`.

## Firmware

Tested on one PS5 with 14.42. It looks for what it needs instead of using fixed addresses, so other firmwares may work. If it can't find its place it says so and changes nothing.

## How it works

- Most of the interface is drawn with React Native. The payload runs a small script in SceShellUI before Sony's own code, which swaps the colors as they are used.
- The rest is in files, which are the interface's color palette, the backgrounds behind home screen tiles and the font. The payload makes recolored copies from your console's own files, and [ps5-theme](https://github.com/Blaze414/ps5-theme) lays them over Sony's without writing to those. Version 2.30 is inside the payload and starts with it, unless you already run it. If you haven't used ps5-theme before, its automatic updates are turned off, because they also install a separate app.

## Known limits

- Mocha with lavender is the only combination that has been used on a console. The others are only checked on a computer.
- The palette file it makes contains Sony's artwork, so please don't share the theme folder from your console.
- The Welcome page still shows some of Sony's moving light behind its widgets.
- Game art, store pages and app icons keep their colors, and some text stays white.
- The font changes Latin text in the interface. Other scripts, the web browser and games keep theirs.
- Don't stop ps5-theme while its font is in use. Its author found that starting it again after that can crash the console.
- ps5-theme turns its theme off after three restarts of the interface within a day, because it takes them for crashes. Its page at `http://<console ip>:8095` turns it on again.
- If the interface crashes three times soon after starting, the payload stops until the next time you load it. Its log is `/data/catppuccin-ps5/log.txt`.

## Building

`build.sh` needs the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk), LLVM, curl and [Node.js](https://nodejs.org) 22.15 or newer:

```bash
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
./build.sh
node tests/theme.js
cc -o out/test-cave tests/cave.c && out/test-cave out/cave.bin
```

`src/theme.js` is the script with the color rules, and `colors.json` says which color each entry of Sony's palette gets. `fonts/cut.py` made the two fonts.

## Credits

- [geodox](https://github.com/geodox) for [ps5-discord-ng](https://github.com/geodox/ps5-discord-ng). The way into Hermes, the process code and the restart coordinator come from there.
- [Blaze414](https://github.com/Blaze414) for ps5-theme.
- [Catppuccin](https://github.com/catppuccin) for the palette, and Google for [Google Sans](https://github.com/googlefonts/googlesans).
- [ps5-payload-dev](https://github.com/ps5-payload-dev) for the SDK.

This isn't an official Catppuccin port, and it has nothing to do with Sony.

## License

The source is under the [MIT License](LICENSE), and so are the [parts from ps5-discord-ng](licenses/ps5-discord-ng.txt). The released ELF contains startup code from the PS5 Payload SDK, and ps5-theme as [released by its author](https://github.com/Blaze414/ps5-theme/tree/v2.30), so the binary is under the [GNU GPL v3](licenses/GPL-3.0.txt). Google Sans is under the [SIL Open Font License](fonts/OFL.txt).
