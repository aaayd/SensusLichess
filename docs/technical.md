# Technical notes

ID 0x000000D9, part number 99535054AA, service on 127.0.0.1:47190.

| Folder | What it is |
|---|---|
| `core/chess.c` | the rules, checked with the published perft numbers (`tests/chess-test.c`) |
| `core/engine.c` | the offline computer, 8 levels (`tests/engine-test.c`) |
| `core/lichess.c` | six threads: requests, events, the board's stream, the search, the computer, the login by phone |
| `core/net/client.c` | HTTPS that can stay open (BearSSL) |
| `core/api.c` | what the screen asks the service |
| `qml/` | the screen |
| `view/`, `ihu/` | start-up, network permit and toolchain, as in [SensusWeather](https://github.com/aaayd/SensusWeather) |

## Login

OAuth with PKCE. The app shows a QR code, the phone opens [the login page](https://github.com/aaayd/SensusLichess-login) and Lichess, and the
app receives the one-time code through ppng.io, a public Piping Server. The access it exchanges that for lies unencrypted in
`data\token.txt` on the unit and is never logged.

Kept in `data\` as well: `game.txt` (unfinished game against the offline computer) and `two.txt` (1v1).

## Tests

The login tests also need `opencv-python-headless`, to read the QR code.

    python build.py all
    python tests/test_service.py [car|games|rest]    the service against a stand-in for Lichess (tests/harness.py)
    python tests/test_screens.py [half]              the screens (PySide6)
    python tests/emulate.py                          the unit's own ARM program against the real Lichess (unicorn, pefile); CPU=A9 as on a 3.0, CPU=A15 as on a 3.2
    python tests/emulate_view.py                     the unit's screen program (unicorn, pefile)
    python tests/usb_install.py                      installing from USB, with Homebrew's source next to this folder

## To be learnt in a car

- Does the unit let a connection stay open for a whole game? `chess.log`: "the connection ended after ... s"
- How long does a move take? `chess.log`: "move sent: ..., ms"
- Does the board draw smoothly?
