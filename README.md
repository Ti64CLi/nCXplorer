# nCXplorer

**Version:** 1.0  
**Platform:** TI-Nspire CX / CX II (Requires [Ndless](https://ndless.me/))  

<p align="center">
  <img src="screenshots/cx.gif" alt="nCXplorer on CX" width="48%" />
  <img src="screenshots/cx-ii.gif" alt="nCXplorer on CX II" width="48%" />
</p>

nCXplorer is a modern, full-featured graphical file manager and browser designed specifically for the TI-Nspire CX and CX II calculators. Built from the ground up for speed and stability, it offers an intuitive user interface with support for multiple viewing modes, customizable themes, bookmarking, and comprehensive file management capabilities directly on your calculator.

## Features

* **Dual View Modes:** Seamlessly switch between detailed List view and icon-based Grid view.
* **File Operations:** Copy, cut, paste, rename, and delete files or folders.
* **Smart Navigation:** Alphabetical quick-jump and customizable quick-access bookmarks.
* **Customization:** Built-in Light, Dark, and Custom color themes.
* **Safety First:** Built-in system file protection to prevent accidental bricks (with a hidden "God Mode" override for power users).
* **Smooth UI:** Animated scrolling for long file names and an object-oriented window manager.

## Controls & Key Maps

nCXplorer uses an intuitive set of keybindings designed to be fast and familiar:

### Navigation

| Key | Action |
| :--- | :--- |
| **D-Pad** / **8, 2, 4, 6** | Navigate cursor / Scroll menus |
| **Enter** / **Space** / **Click** | Enter directory / Confirm dialogs |
| **Esc** | Exit application / Cancel dialog or menu |
| **Tab** | Toggle between List and Grid view |
| **A - Z** | Alphabetical Quick-Jump (cycles through matches) |

### File Operations (Shortcuts)

| Key | Action |
| :--- | :--- |
| **Menu** | Open contextual action menu |
| **Del** | Quick Delete current item |
| **Ctrl + C** | Copy file |
| **Ctrl + X** | Cut file |
| **Ctrl + V** (or **Ctrl + P**) | Paste file |
| **Ctrl + N** | Create New Folder |
| **Ctrl + I** (or **Trig**) | View Details & Properties |

### Advanced Shortcuts

| Key | Action |
| :--- | :--- |
| **Ctrl + B** | Open Bookmarks Manager |
| **Ctrl + B** (Hold) + **0-9** | Quick-jump to a specific bookmark slot |
| **Doc + Var + EE + Space** | Toggle System File Protection ("God Mode") |

## Installation

1. Ensure your TI-Nspire CX / CX II is running a compatible version of **Ndless**.
2. Transfer the `nCXplorer.tns` executable to your calculator using TI-Planet's Weblink, TiLP, or the official TI software.
3. Launch the program directly from your calculator's document screen.
*(Note: A configuration file will be automatically generated at `/documents/nCXplorer.cfg` to save your theme and bookmark settings).*

## Roadmap / To-Do

The following features are planned or being considered for future releases:

* [ ] **Direct Launch:** Launch/execute files directly from the browser using Ndless file associations.
* [ ] **Multi-selection:** Select and operate on multiple files at once.
* [ ] **Folder Copying:** Support for recursively copying whole directories.
* [ ] **File Search:** A "Find" tool to search for files recursively.
* [ ] *(Maybe)* **Quick View:** Built-in text or hex viewer for rapid file inspection.
* [ ] *(Maybe)* **Archive Manager:** Built-in ZIP file viewer, extractor, and maker.
* [ ] *(Maybe)* **System Stats:** Display available disk space and current battery status in the UI.

## Compiling from Source

You will need the Ndless SDK configured on your system.
Clone the repository and run:

```bash
make
```

This will produce the `nCXplorer.tns` executable.

## License

**nCXplorer** is open-source software licensed under the **GNU General Public License v3.0 (GPLv3)**.
