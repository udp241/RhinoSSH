# RhinoSSH

Portable SSH and telnet client for Windows and Linux. Forked from [KiTTY](https://www.9bis.com/kitty/) and [PuTTY](https://www.chiark.greenend.org.uk/~sgtatham/putty/) with security fixes, a dark UI, and a Linux GTK 3 port.

Supports SSH-2, telnet, serial, raw, and rlogin. Keeps KiTTY's features: single portable exe on Windows, session launcher and filter, saved logins, post-login command scripts, menu shortcuts, URL hyperlinks, transparency, tray icon, zmodem, RuTTY scripting, far2l extensions, and adb support.

## Build

Windows (MinGW-w64):

```
cd 0.76b_My_PuTTY/windows
mingw32-make -f MAKEFILE.MINGW putty.exe
```

Visual Studio also works using the KiTTY project layout under `0.76b_My_PuTTY/`.

Linux (GTK 3, uses PuTTY 0.85 Unix code in `linux/putty`):

```
sudo apt install build-essential cmake pkg-config libgtk-3-dev
cd linux
make
./build/rhinossh
```

`sudo make install` adds it to the applications menu. Sessions are stored in `~/.config/RhinoSSH`.

## Linux notes

To move saved passwords from Windows, run `rhinossh.exe -export-logins logins.dat` on Windows, pick a passphrase, copy the file over, and run `rhinossh --import-logins logins.dat`.

ZModem needs `lrzsz` and ADB needs `adb` running. Private keys need to be `.ppk` files (`puttygen` from `putty-tools` can convert OpenSSH keys).

Ctrl+F3 sends files with pscp (dropping files onto the window works too), and selecting a filename and pressing Ctrl+F4 downloads it. Keep `rhinossh-pscp` next to `rhinossh` if you move the binary. Shift+F3 opens the remote folder in your file manager (needs `gvfs-backends`).

Custom menu commands go in `~/.config/RhinoSSH/Commands`. Each line is a menu item like `Disk space\df -h\`, and subdirectories become submenus.

`rhinossh -runagent` starts the key agent. Other programs can use it by setting `SSH_AUTH_SOCK` to `$XDG_RUNTIME_DIR/rhinossh-agent`.

RuTTY's AutoHotkey integration is Windows only. Transparency requires a compositor, and Wayland does not support tray icons, always-on-top, or saved window positions.

## Credits and license

Upstream work is by Simon Tatham and the PuTTY team (https://www.chiark.greenend.org.uk/~sgtatham/putty/) and Cyril Dupont for KiTTY (https://www.9bis.com/kitty/).

MIT license, see `LICENCE.TXT`.

Discord: https://discord.gg/icmp
Telegram: https://t.me/ncahq
