# Lichess for the Sensus (unofficial)

Play chess on [Lichess](https://lichess.org) on a Volvo Sensus head unit (IHU software 3.0 and 3.2), in half or full screen.

**Not made or endorsed by Lichess or Volvo.** The name and logo of Lichess are used only to say which site this app is for.

> [!CAUTION]
> Unofficial software can permanently damage the head unit; you use this at your own risk. Do not use it while driving.

> [!IMPORTANT]
> **1.0.0 has not been tried in a car yet.** It is tested on a PC and on emulated processors of the 3.0 and 3.2. Please report how it went, with your IHU version.

| Home | Full screen | Half screen |
|---|---|---|
| ![home](docs/home.png) | ![full](docs/full.png) | ![half](docs/half.png) |

| | Internet | Lichess login |
|---|---|---|
| **Play online**: find an opponent | yes | yes |
| **Friend**: challenge somebody by name | yes | yes |
| **Online computer**: Stockfish on Lichess | yes | yes |
| **Offline computer**: built in, 8 levels | no | no |
| **1v1**: two people at one screen; the board turns to whoever is to move | no | no |
| **Puzzles** | yes | no |
| **Watch**: Lichess TV | yes | no |

Against strangers, Lichess lets apps play only rapid and classical (from 8 minutes on). Blitz works against friends and the computer. Chess960 and other variants cannot be played.

## Installing

For IHU 3.0 and 3.2. Whether it runs on a 3.1 is not known. Online play needs an internet connection that lets apps out, such as a phone's hotspot.

**With [Homebrew](https://github.com/aaayd/SPAppstore) on the unit:** install **Lichess** from its app list. Or download the `.vbf` from the [latest release](../../releases/latest), copy it to a USB stick, and in Homebrew open **Repositories** → **Install from USB**.

**Without Homebrew** you need a USB stick formatted as **FAT32**:

1. Download the `.vbf` from the [latest release](../../releases/latest).
2. Copy it to the **root** of the USB stick, not into a folder. Remove any other `.vbf` files from the stick.
3. Plug the stick into the car.
4. The car offers a **Gracenote** update. That is this app: install it.
5. When it has finished installing, leave the USB stick in, lock the car and leave it for **4-5 minutes**.
6. Unlock the car and turn it back on. Check that **Lichess** is among your apps, then take out the stick.

If the car says *"a newer version is installed"*, it has had a `.vbf` with higher version letters. The released file has `CU`. Install it with Homebrew, which does not look at the letters, or [build it](#building) with higher ones.

## Logging in

The app shows a QR code. Scan it with your phone, log in at Lichess there and tap **Allow**. Your password is never typed into the car. How it works: [SensusLichess-login](https://github.com/aaayd/SensusLichess-login).

The login is kept **unencrypted** on the head unit, so whoever gets at its files can play as you. **Log out** in the app's settings deletes it from the unit. To end the access itself, remove it in your preferences on lichess.org too.

## Building

You need Python 3.9 or newer.

    pip install ziglang
    python build.py car <XX>       build/car/*.vbf; XX = two capital letters, higher every time

To try it on a Windows PC, with the real Lichess:

    pip install PySide6-Essentials
    python build.py host
    python tools/preview.py

[docs/technical.md](docs/technical.md) has the rest.

## Licences

This project's code: [PolyForm Noncommercial 1.0.0](LICENSE.md). You may use, change and pass it on for any noncommercial purpose.

The logo belongs to Lichess, the pieces are by Colin M.L. Burnett, and other parts keep their own licences: [THIRD-PARTY.md](THIRD-PARTY.md). Thank you to [Lichess](https://lichess.org), [OpenIHU](https://github.com/x119/OpenIHU), sls13n's [sensus-sdk](https://github.com/sls13n/sensus-sdk) and [BearSSL](https://www.bearssl.org/).
