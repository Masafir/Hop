<p align="center"><img src="assets/hop.png" width="112" alt=""></p>
<h1 align="center">Hop</h1>

<p align="center">A native search bar for Windows 11: <code>Alt+Space</code>, a few letters, <code>Enter</code>.</p>

<p align="center">
  <a href="https://github.com/Masafir/Hop/releases/download/v1.3.0/Hop-1.3.0-Setup.exe"><img src="https://img.shields.io/badge/Download-Hop%201.3.0-2D68DC?style=for-the-badge&logo=windows11" alt="Download Hop"></a>
</p>

<p align="center"><img src="assets/captures/recherche.jpg" width="820" alt="“gestionaire” typed with a typo: the right results still come up"></p>

The installer does not ask for administrator rights. It is not signed, so Windows may show a SmartScreen
warning. What's new: [CHANGELOG.md](CHANGELOG.md) (in French).

**Hop's interface is in French for now**, and so are the names of its built-in commands and Windows settings:
type `corbeille` for the Recycle Bin, for example.

C++20, Win32, Direct2D/DirectWrite. No .NET, no Electron, no telemetry. Hop goes online only
to ask GitHub once a day for the number of the latest version (you can turn this off in the settings), to download
an update when you click “Installer” (install), and when you pick “Chercher sur le web” (search the web), which opens your browser.

## Screenshots

The glass has no color of its own: it takes on whatever is behind it, and switches between light and dark by itself.

| | |
|---|---|
| ![Folder and administrator buttons](assets/captures/emplacement.jpg)<br>**Open the file location or run as administrator** | ![Calculation](assets/captures/calcul.jpg)<br>**Do the math, `Enter` copies the result** |
| ![Windows settings](assets/captures/parametres.jpg)<br>**Jump straight to the right Windows setting** | ![Favorites](assets/captures/clair.jpg)<br>**Your favorites as soon as it opens, here in light glass** |

## What it finds

- **Apps** from the Start menu and the Microsoft Store
- **Programs anywhere on the PC**: the `.exe` files on every fixed drive, portable versions included
- **Games** installed through Steam and Epic, plus those recognized by their shortcuts (Ubisoft, Riot, EA, GOG, `Games` folders)
- **Commands**: Recycle Bin, empty the Recycle Bin, sleep, shut down, restart, lock, common folders
- **Windows settings**: sound, display, Bluetooth, updates…
- **Desktop**: files, and shortcuts tidied away in its subfolders
- **Math**: `12*3,5`, `2^10`; `Enter` copies the result

Accents are optional, small typos are tolerated (`corbeile`), and initials work
(`vscode` for Visual Studio Code). What you launch often moves up. `jeux` (games) lists every game,
most recently played first.

## Keys

| Key | Effect |
|---|---|
| `Alt+Space` | open / close (`Ctrl+Shift+Space` if already taken) |
| `↑` `↓` `Tab` mouse wheel | select |
| `Enter` or click | launch |
| `Ctrl+Enter` or folder button | open the location in File Explorer |
| `Ctrl+Shift+Enter` or shield button | run as administrator (`.exe`, `.bat`, `.cmd`) |
| `Ctrl+D` or star | add to favorites, or remove |
| `Ctrl+,` or gear | open the settings |
| `Esc` | close |

The shortcut is ignored while a game is running in exclusive full screen.

Right-click the icon near the clock to open Hop, open the settings, refresh the index, start with Windows, or quit.

## Settings

A separate window, opened with the gear in the bar or `Ctrl+,`:

- **Favoris** (favorites): a program, file, folder, web address or app Hop already finds, in the order you want.
  They show up as soon as the bar opens. Hop starts with none.
- **Disques** (drives): which ones to scan, and which folders to ignore
- **Général**: start with Windows, clear the history

<p align="center"><img src="assets/captures/reglages.jpg" width="720" alt="The settings window, Favorites page"></p>

## Drive scan

Each time it starts, Hop scans the fixed drives in the background, at the lowest priority. The bar shows
the progress and stays usable; the list from the previous start is used in the meantime. System and technical
folders (Windows, `node_modules`, temporary files…) are skipped, as are USB sticks and network drives.
“Actualiser l'index” (refresh the index) runs the scan again.

## Data

Stored in `%LOCALAPPDATA%\Hop`. Nothing leaves the PC:

- `usage.tsv`: history of launches and the searches that led to them (“Effacer l'historique”, clear history, deletes it)
- `raccourcis.txt`: your favorites, one per line (`name = target`)
- `reglages.txt`: ignored drives and folders
- `programmes.txt`: list of the programs found on the drives

To match the glass to the background, Hop samples the average screen color under the bar when it opens (16 × 12 cells,
kept in memory only, never saved).

## Build

```powershell
.\build.ps1
```

Output: `dist\Hop.exe`. Installer and portable zip: `.\packaging\build-release.ps1` (Inno Setup 6).
Engine tests: `build\Release\HopTests.exe`. Search without a window: `dist\Hop.exe --query corbeille | Out-String`.

| Folder | Role |
|---|---|
| `src/core` | catalog, search, drive scan, favorites, history; no interface |
| `src/ui` | bar, settings window, notification icon, background work |
| `tests` | engine tests on a made-up catalog |
