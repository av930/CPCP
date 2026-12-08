# CPCP

CPCP (ClipMaster) is a Windows clipboard manager created as a clone of
[CLCL](https://github.com/nakkag/CLCL) by Ohno Tomoaki. It is based on CLCL's
source code and extends it with tile-based clipboard history, favorites,
paste-format selection, PastePlus paste handlers and a Symbols tab for
special-character input. It is a separate project, not an official CLCL release.

## Features

- **ClipManager** - tile-based clipboard history with search; click a tile (or
  select it with the arrow keys and press `Enter`) to paste it.
- **FavoriteClips** - keep frequently used text and images and paste them on demand.
- **PastePlus** - choose the paste format of a recent clip and run
  `ps1`/`cmd`/`bat`/`exe` paste handlers on it.
- **Symbols** - insert special characters; open Windows Character Map from the same tab.
- **Setting** - change shortcuts and history retention.

## Download

Windows 10/11 x64 binaries are available from
[GitHub Releases](https://github.com/av930/CPCP/releases/latest).
Download the `ClipMaster-<version>-windows-x64.zip` asset, extract the entire
archive into a folder and run `CPCP.exe`. Keep the included EXE and DLL files
together. Only x64 binaries are provided; the automatic source-code archives
are not executable packages.

## Usage

For a detailed Korean walkthrough, see the [user guide](guide_ko.md).

- Copy text, images or files as usual.
- Press `Alt+Space` to open clipboard history and select a clip to paste.
- Press `load clips from windows` in the ClipManager tab to import the newest clips (default 20, editable) from the Windows clipboard history (`Win+V`, must be turned on in Windows Settings). Clips already in the history are skipped.
- Press `CapsLock+F` to open favorites.
- Press `CapsLock+V` to choose a paste format.
- Select a character in the Symbols tab to insert it.
- Use the button at the bottom of Symbols to open Windows Character Map; Wingdings is selected when available.
- Change shortcuts and history retention in the Setting tab.

Copied content may be saved in clipboard history. Disable clipboard recording
before copying passwords, tokens or other sensitive information.

## About, help and contact

Choose **About** from the CPCP menu to see the installed version
(`CPCP version : x.y.z`), the contact e-mail and the help link.

- HELP: <https://github.com/av930/CPCP> (this page)
- E-MAIL: [av9300@gmail.com](mailto:av9300@gmail.com)
- Bug reports and feature requests: [GitHub Issues](https://github.com/av930/CPCP/issues)

## Build

Open `CPCP.sln` with Visual Studio 2022 (Windows SDK, x64 configuration) and
build the `CPCP`, `CPCPHook` and `CPCPSet` projects. Keep the resulting
`CPCP.exe`, `CPCPHook.dll` and `CPCPSet.exe` in one folder.

## License

This project is distributed under the [MIT License](LICENSE). It is based on
[CLCL](https://github.com/nakkag/CLCL) (MIT License, Copyright (c) 2024 Ohno
Tomoaki; see also <https://www.nakka.com/soft/clcl/>). The original copyright
and license notices are preserved in [LICENSE](LICENSE).
