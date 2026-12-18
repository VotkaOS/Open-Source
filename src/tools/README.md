# vk and the download bridge

`vk` is VotkaOS's library manager. VotkaOS has no network card driver, so downloads go through the **serial port**
to a small program on the host computer, `vkbridge.py`, which fetches the file (HTTPS included) and hands it to VotkaOS.

## Use (QEMU)

```sh
sh build.sh                      # builds votkaos.iso
sh tools/run-qemu.sh             # window 1: VotkaOS with a serial port on 127.0.0.1:4555
python3 tools/vkbridge.py        # window 2: the bridge (python3 only, no extra packages)
```

In VotkaOS:

```
vk list                          approved libraries, latest version, what you have
vk info NAME                     details
vk install NAME                  approved library (from github.com/VotkaOS/libs)
vk install NAME -l LINK          any link, NOT approved: shows a warning and asks YES
vk install -l LINK               same, the name is read from the file
vk update                        update installed approved libraries
vk installed / vk remove NAME    what is here / uninstall
NAME [ARGS]                      run an installed plugin (or: vk run NAME)
```

Example:

```
vk install ascii
ascii hello world
```

Plugins are stored in `/lib/NAME.vkl`; `/etc/vk.db` remembers if each one is approved or came from a link.
The first `vk` command after boot opens the serial port; if the bridge is not running you get
`no answer from the bridge` after 30 seconds and nothing else happens.

### VirtualBox / real hardware

- VirtualBox: Settings, Serial Ports, Port 1 enabled, mode *TCP*, *Create pipe/Connect to existing* off, port `4555`, address `127.0.0.1`; use `python3 tools/vkbridge.py`.
- If the VM's serial port is the one that *connects* to you (client mode), start the bridge with `--listen 4555`.
- Real machines need a COM1 (16550) port and a serial link to a computer running the bridge on that port.

### Test a libs repository before pushing

```sh
python3 tools/vkbridge.py --local ../libs     # the libs address is served from that folder
```

### Bridge protocol (for the curious)

```
VotkaOS -> host   VK1 GET <max-bytes> <url>\n
host -> VotkaOS   VK1 OK <length> <fnv1a-hex>\n  <length raw bytes>      (or)   VK1 ERR <message>\n
```
The bridge only allows `http://` and `https://` links and turns `github.com/.../blob/...` links into raw links.
