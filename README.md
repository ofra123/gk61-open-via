<p align="center">
  <img src="docs/banner.svg" alt="GK61 Open VIA: a 61-key keyboard with a rainbow moving across it" width="760">
</p>

<p align="center">
  <b>Open firmware that brings <a href="https://usevia.app">VIA</a> to the HK Gaming GK61.</b><br>
  Remap every key, record macros, and control the per-key RGB live from your browser.
</p>

<p align="center">
  <a href="#install">Install</a> ·
  <a href="#set-up-via">Set up VIA</a> ·
  <a href="#lighting">Lighting</a> ·
  <a href="#recovery">Recovery</a> ·
  <a href="#how-the-board-works">How the board works</a> ·
  <a href="#build-it-yourself">Build</a>
</p>

---

> [!WARNING]
> **Installing this erases the original GK61 firmware for good.** I could not find a public copy of the factory firmware, so there may be no way back to it. You can always load a different version of *this* firmware.
>
> It has been tested on **one** keyboard. Read [Is my keyboard supported?](#is-my-keyboard-supported) first. You do this at your own risk.

## What you get

- **Live remapping in VIA**: 4 layers, 16 macros, tap-hold keys, media keys, key tester
- **28 lighting effects** plus off, with two colors, speed, brightness and direction
- **Fn helper**: hold Fn and only the keys that do something light up
- **Caps Lock light** on the Caps key or the whole keyboard, in any color
- **Windows key lock** for games: Fn + left Win
- **Lights off when idle**, after 1 minute to 1 hour
- **Everything is saved in the keyboard**, so it works on any computer

## Is my keyboard supported?

| | |
| --- | --- |
| Keyboard | HK Gaming **GK61**, wired, RGB, optical switches |
| Circuit board | marked `K61B 25-16-K61BU-P02_K1V3` |
| Main chip | Weltrend WT59F164 |
| USB ID with the original firmware | `1EA7:0907` |
| Model number stored in the keyboard | `655491117` |

Keyboards sold as "GK61" come with different boards inside. `gk61-tool` reads the model number first and **refuses to touch a keyboard with a different one**. Please don't bypass that check: other models are wired differently.

Have a **Skyloong SK61**? Use [open-sk61](https://github.com/Invades/open-sk61), the project this one is based on.

## Install

You need Windows and a second way to type, such as the on-screen keyboard, in case something goes wrong.

1. Download `gk61-tool.exe`, `gk61_open_via.bin` and `gk61_via.json` from [Releases](../../releases) into one folder.
2. Close all VIA tabs. Open a terminal in that folder and check that the keyboard is found:

   ```powershell
   .\gk61-tool.exe list
   ```

3. Install the firmware. It takes a few seconds. **Don't unplug the keyboard while it runs.**

   ```powershell
   .\gk61-tool.exe flash gk61_open_via.bin --erase-original
   ```

The keyboard restarts by itself with a rainbow wave. The tool checks what it wrote before it restarts the keyboard.

**Updating** uses the same command. Your keys, macros and light settings are kept, so new default shortcuts are not added to your layout. You can add them in VIA. Load the new `gk61_via.json` there too.

## Set up VIA

Use Chrome, Edge, Opera or another Chromium browser.

1. Open [usevia.app](https://usevia.app). In **Settings**, turn on **Show Design tab**.
2. In **Design**, load `gk61_via.json`. Leave "Use V2 definitions" off.
3. **Refresh the page (F5).**
4. Press **Authorize device** and pick **GK61 Open VIA FW**.

> [!TIP]
> **Stuck on "Loading", or hundreds of "Receiving incorrect response" errors?** You probably pressed Authorize before loading the file. Load the file, press F5, then authorize. The browser remembers the file, so you only load it once.

## Lighting

<p align="center"><img src="docs/via-lighting.png" alt="The Lighting page in VIA" width="640"></p>

These previews are drawn by the same code that runs in the keyboard.

<p align="center">
  <img src="docs/effects-1.svg" alt="Solid, breathing and rainbow effects" width="700">
</p>

<details>
<summary><b>Show the other effects</b></summary>
<p align="center">
  <img src="docs/effects-2.svg" alt="Two-color, scanner, twinkle, rain, fire, ocean and aurora effects" width="700"><br>
  <img src="docs/effects-3.svg" alt="Effects that react to key presses" width="700">
</p>
</details>

A lot of white at high brightness is dimmed on purpose, to keep the power draw down.

## Default Fn keys

From left to right, the four keys to the right of Space are Alt, Win, Ctrl and **Fn**. Everything can be changed in VIA, where Fn is under **Custom**.

| Hold Fn and press | Does |
| --- | --- |
| `1` … `0` `-` `=` | F1 … F12 |
| `Esc` | `` ` `` |
| `Backspace` or `M` | Delete |
| Right `Alt` / `Win` / `Ctrl`, and `/` | Left / Down / Right, and Up |
| `U` `I` `O` | Print Screen, Scroll Lock, Pause |
| `J` `K` `L` | Insert, Home, Page Up |
| `,` `.` | End, Page Down |
| `A` `S` `D` | Play/pause, previous, next |
| `F` `G` `H` | Mute, volume down, volume up |
| `Z` `X` `C` | Lights on/off, next effect, next color |
| `V` `B` `N` | Dimmer, brighter, faster |
| Left `Win` | Lock or unlock both Windows keys. While you hold Fn, this key is red if the lock is on. |

## Recovery

The part of the keyboard that loads firmware is never changed, so a failed install can normally be repeated:

- **Hold Esc while plugging the keyboard in** to start recovery mode, then run the install command again.
- The keyboard also goes there by itself if the firmware crashes, or if it can't connect over USB for 60 seconds.
- If an install was cut off and the tool says it can't read the model number, add `--recover`.

In recovery mode the keyboard can't type and shows up as `1EA7:0905`.

## How the board works

Found by measuring one keyboard. I hope it helps other projects.

<details>
<summary><b>Wiring and light chips</b></summary>

**Keys**

- Columns 0-9 are `C0`-`C9`, then `A8`, `C11`, `C12`, `A9`, driven high
- Rows from the top are `A6`, `A5`, `A4`, `A3`, `A2`
- The keys right of Space (Alt, Win, Ctrl, Fn) are matrix columns 9, 11, 12 and 10 in VIA
- With its column on, an unpressed key pulls the row low. A pressed key reads high.

**Lights**

| Signal | Pin |
| --- | --- |
| Data, clock, latch | `B12`, `B13`, `B14` (open-drain) |
| Data back from the chips | `B15` |
| Brightness clock | `B6` |
| Light power | `B8`, high = on |
| Rows from the top | `B5`, `B7`, `B2`, `B10`, `B11`, low = on |

Three **SM16136S** chips sit in a chain. Unlike on the SK61, each chip drives **one color for the whole row**. The first 16 bits sent go to blue, then green, then red. Output *n* is light *n + 1*.

The length of the latch pulse, counted in clocks, picks the command:

| Clocks | Command |
| --- | --- |
| 1 | Store one 16-bit brightness value (output 15 first) |
| 3 | Show the stored values |
| 5 | Read settings (`0x0300` after power-up) |
| 11 | Write settings |
| 13 | Restart the brightness counter |
| 15 | Unlock settings |

Settings bit 10 shows new values right away, and bit 11 allows the counter restart. Without them, colors land on the wrong rows. The bit meanings come from data sheet excerpts and from how this board behaves.

</details>

## Build it yourself

**Firmware**: needs `nds32le-elf-gcc` and `nds32le-elf-binutils`, for example from Arch Linux.

```bash
make -C firmware
```

**Windows tool**: needs GCC with C++20, for example from MSYS2.

```bash
g++ -std=c++20 -O2 -s tool/src/*.cpp -static -lhid -lsetupapi -o gk61-tool.exe
```

**Tests** run on a PC against a simulated board, without a keyboard:

```bash
python tests/run_all.py firmware/build/gk61_open_via.bin
```

## Good to know

- `gk61-tool` is Windows only for now. VIA itself works anywhere with a Chromium browser.
- Some VIA keys do nothing yet, such as mouse keys and one-shot layers.
- `tests/key_check.cpp` shows the keyboard on screen and turns each key green when you press it.
- Up to 6 normal keys at once, plus Ctrl, Shift, Alt and Win.
- The browser may ask you to authorize the keyboard again after you unplug it.
- The USB ID `1209:6159` comes from open-sk61 and is not registered with [pid.codes](https://pid.codes). It is fine for your own keyboard, but please don't sell devices that use it.

## Credits

- [open-sk61](https://github.com/Invades/open-sk61) by Invades: the firmware and flashing tool this is built on
- [VIA](https://github.com/the-via) and [QMK](https://qmk.fm) for the protocol and key codes

Released under the [WTFPL](LICENSE), like the original. The Windows tool also contains standard compiler libraries; see [third-party licenses](THIRD-PARTY-LICENSES.txt).

## Disclaimer

This is an unofficial hobby project. It is not affiliated with or endorsed by HK Gaming, Skyloong, Weltrend, VIA or QMK. Product names belong to their owners and are only used to say which hardware this works with. It contains no factory firmware.

**It is provided "as is", without warranty of any kind.** Installing it may void your keyboard's warranty and could leave the keyboard unusable. The authors are not liable for any damage or loss that comes from using it.
