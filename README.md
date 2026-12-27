<img src="res/rhinossh-256.png" width="116" alt="RhinoSSH" />

# RhinoSSH

**A fast, portable SSH & telnet client for Windows and Linux.**
A security-patched fork of [KiTTY](https://www.9bis.com/kitty/) (itself a fork of [PuTTY](https://www.chiark.greenend.org.uk/~sgtatham/putty/)), rebranded and tuned.

[Discord](https://discord.gg/icmp) · [Telegram](https://t.me/ncahq)

## About

RhinoSSH is a Windows terminal client in the PuTTY family. It keeps everything KiTTY and PuTTY give you - SSH, telnet, serial, raw, rlogin - and ships as a single portable `.exe` with no install required.

This is a **fork**: the heavy lifting is Simon Tatham's PuTTY and Cyril Dupont's KiTTY. RhinoSSH rebrands it, folds in security patches, and lines it up with the rest of the Rhino tool family. Full credit to the upstream projects - see [Credits](#credits) and `LICENCE.TXT`.

## Features

Everything from KiTTY, including:

- Portable: runs from a single `.exe`, sessions saved to a local file or the registry
- Session launcher & filter: quick-search and launch saved sessions
- Automatic login: stored credentials and post-login command scripts
- Pre-defined command shortcuts and locally-run scripts on a remote session
- **URL hyperlinks**, transparency, roll-up, always-on-top, send-to-tray
- **Per-session icons**, duplicate-session quick start, enhanced configuration box
- zmodem file transfer, **RuTTY** scripting, **far2l** extensions, **adb** support
- Everything PuTTY supports underneath (SSH-2, port forwarding, public-key auth, etc.)

RhinoSSH's own changes are focused on security fixes and branding rather than reworking the terminal core.

## Build

RhinoSSH builds with the KiTTY / PuTTY Windows toolchain (Visual Studio or MinGW). The source layout and build scripts match KiTTY's, so the upstream [build notes](https://github.com/cyd01/KiTTY) apply. In short, open the project under `0.76b_My_PuTTY/` or run the provided makefiles with your Windows C toolchain; the result is a single `RhinoSSH.exe`.

With 64-bit MinGW, this makes `putty.exe`, which is RhinoSSH under its old name:

```
cd 0.76b_My_PuTTY/windows
mingw32-make -f MAKEFILE.MINGW putty.exe
```

### Linux

The `linux` folder has a GTK 3 version with the same dark theme, sidebar and settings. It uses PuTTY 0.85's own Unix code, which is included in `linux/putty`.

```
sudo apt install build-essential cmake pkg-config libgtk-3-dev
cd linux
make
./build/rhinossh
```

`sudo make install` adds it to the applications menu. Sessions are saved in `~/.config/RhinoSSH`.

To bring your saved passwords over from Windows, run `rhinossh.exe -export-logins logins.dat` there and pick a passphrase, which the file is encrypted with. Copy the file over and run `rhinossh --import-logins logins.dat`. It fills in the sessions that have the same name and host.

ZModem needs the `lrzsz` package and ADB needs `adb` running. Private keys have to be `.ppk` files, and `puttygen` from `putty-tools` converts other ones.

Not on Linux: sending files with WinSCP or pscp, roll-up, RuTTY scripting, user command menus and the built-in key agent (it uses `ssh-agent`). Transparency only works if your desktop has compositing turned on.

## Credits

RhinoSSH stands entirely on upstream work:

- PuTTY: © Simon Tatham and the PuTTY team · [chiark.greenend.org.uk/~sgtatham/putty](https://www.chiark.greenend.org.uk/~sgtatham/putty/)
- KiTTY: © 2007-2013 Cyril Dupont · [9bis.com/kitty](https://www.9bis.com/kitty/)

Both are MIT-licensed; RhinoSSH keeps that license. See `LICENCE.TXT` for the full text.

## License

MIT - the PuTTY/KiTTY license is retained in full in `LICENCE.TXT`. RhinoSSH's modifications are released under the same terms.

Part of the **Rhino** tool family

[discord.gg/icmp](https://discord.gg/icmp) · [t.me/ncahq](https://t.me/ncahq) · Discord: **@wljt**
