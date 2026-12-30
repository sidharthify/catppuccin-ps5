# catppuccin-ps5

[Catppuccin](https://github.com/catppuccin/catppuccin) for the interface of a jailbroken PS5, in all four flavors and with any accent, plus Google Sans as the font.

![The Welcome page in Mocha, with lavender as the accent](docs/home.jpg)

![Settings in Mocha](docs/settings.jpg)

There are two parts:

- **The payload** recolors everything Sony draws with React Native, which is most of the interface. It runs a small script in SceShellUI before Sony's own code. No system file is changed.
- **The theme** covers what the script can't reach: the interface's own color palette, the backgrounds behind home screen tiles, and the font. It's put on by [ps5-theme](https://github.com/Blaze414/ps5-theme), which lays it over Sony's files without writing to them.

The payload works alone, but the look isn't complete without the theme.

## Firmware

Tested on one PS5 with 14.42. The payload looks for what it needs instead of using fixed addresses, so others may work. If it can't find its place it says so and does nothing. ps5-theme says it's made for 13.60 and below, but its 2.30 works on 14.42 too.

## Install

You need a jailbroken PS5 with an ELF loader and an FTP server, and a computer with bash, curl and [Node.js](https://nodejs.org) 22.15 or newer. For Google Sans you also need Python with [fonttools](https://github.com/fonttools/fonttools) (`pip install fonttools`).

1. Load `ps5-theme.elf` 2.30 from [its releases](https://github.com/Blaze414/ps5-theme/releases) once, so it makes its folders.
2. On the computer, run this with your console's IP address and colors:

   ```bash
   git clone https://github.com/sidharthify/catppuccin-ps5
   cd catppuccin-ps5
   ./install.sh 192.168.1.20 mocha lavender
   ```

   It copies the original files from your console, recolors them and uploads the theme. If your FTP server isn't on port 2121, put `FTP_PORT=1337` in front.
3. Download `catppuccin-ps5.elf` from the [releases](https://github.com/sidharthify/catppuccin-ps5/releases). Add `ps5-theme.elf` and then `catppuccin-ps5.elf` to your autoload list, after everything else.
4. Restart the console and jailbreak it. The interface restarts once by itself, and then the colors are there.

The theme has to be made on your side because the result contains Sony's artwork. Please don't share it, share this repository.

## Changing colors

Run `install.sh` again with another flavor and accent, then restart. The names are in [palettes.json](palettes.json).

## Removing it

Choose **No theme** in ps5-theme, take both payloads off your autoload list and restart.

## Known limits

- Mocha with lavender is the only combination that has been used on a console. The others are only checked on a computer.
- The Welcome page still shows some of Sony's moving light behind its widgets.
- Game art, store pages and app icons keep their colors, and some text stays white.
- The font changes Latin text in the interface. Other scripts, the web browser and games keep theirs.
- Don't stop ps5-theme while its font is in use. Its author found that starting it again after that can crash the console.
- If the interface crashes three times soon after starting, the payload stops until the next time you load it. Its log is `/data/catppuccin-ps5/log.txt`.

## Building

`build.sh` needs the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk), LLVM and Node.js:

```bash
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
./build.sh
node tests/theme.js
cc -o out/test-cave tests/cave.c && out/test-cave out/cave.bin
```

`src/theme.js` is the script with the color rules, `src/cave.c` is the code that runs it inside SceShellUI, and `src/hook.c` puts both there. `theme/colors.json` says which color each entry of Sony's palette gets.

## Credits

- [geodox](https://github.com/geodox) for [ps5-discord-ng](https://github.com/geodox/ps5-discord-ng). The way into Hermes, the process code and the restart coordinator come from there.
- [Blaze414](https://github.com/Blaze414) for ps5-theme.
- [Catppuccin](https://github.com/catppuccin) for the palette, and Google for [Google Sans](https://github.com/googlefonts/googlesans).
- [ps5-payload-dev](https://github.com/ps5-payload-dev) for the SDK.

This isn't an official Catppuccin port, and it has nothing to do with Sony.

## License

The source is under the [MIT License](LICENSE), and so are the [parts from ps5-discord-ng](licenses/ps5-discord-ng.txt). The released ELF contains startup code from the PS5 Payload SDK, so the binary is under the [GNU GPL v3](licenses/GPL-3.0.txt).
