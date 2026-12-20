# Network and the library manager

VotkaOS has its **own network stack** (no host program, no other OS): a network card driver (Intel e1000, Realtek RTL8139),
ARP, IPv4, ICMP, UDP, DHCP, DNS, TCP and an HTTP/1.1 client. It connects by itself the first time you use the network.

```
ifconfig                    card, MAC, IP address, gateway, DNS   (ifconfig dhcp = ask again)
ping [-c N] HOST            echo request
nslookup HOST               name -> IP address
curl http://HOST/PATH       print the answer
wget http://HOST/PATH [FILE]  save the answer (a file is at most 4 KB in VotkaOS)
```

Both `http://` links and plain IPv4 addresses work. `https://` does **not** work yet (VotkaOS has no TLS), and
GitHub only serves https, so `vk` needs an http:// copy of the libs repository (a *mirror*) until TLS exists.

## Use (QEMU)

```sh
qemu-system-i386 -drive format=raw,file=votkaos.img,if=floppy -boot a      # QEMU adds an e1000 card with NAT by itself
sh tools/run-qemu.sh                                                       # same for the CD image + a disk
```

VirtualBox: Network, Adapter 1, NAT, adapter type *Intel PRO/1000 MT Desktop*. VMware: the default e1000 adapter.
Real machines: wired cards with an Intel 8254x/e1000 or Realtek 8139 chip.

## vk (libraries) and the mirror

```
vk mirror http://HOST/PATH/   read the libs list from this http:// copy (saved in /etc/vk.mirror)
vk mirror                     show it          vk mirror -     remove it
vk list / vk install NAME / vk update / vk installed / vk remove NAME / NAME [ARGS]
```

Pick one way to get a mirror:

- **On your computer** (QEMU and VirtualBox NAT can reach it as `10.0.2.2`):
  `python3 tools/vkmirror.py` then in VotkaOS `vk mirror http://10.0.2.2:8080/`
- **On a web host with PHP:** upload `tools/vkmirror.php`, then `vk mirror http://YOUR-HOST/vkmirror.php/`
- **Any web server:** a folder with the same files as github.com/VotkaOS/libs (`README.md`, `NAME/NAME.vkl`).

Test a libs repository before pushing: `python3 tools/vkmirror.py --local ../libs`.

Plugins are stored in `/lib/NAME.vkl`; `/etc/vk.db` remembers if each one is approved or came from a link.

## Limits (honest list)

- IPv4 only, one TCP connection at a time, no fragmented packets, no TLS/HTTPS.
- Plain http means a plugin can be changed on its way. Use a mirror you control, and only on a network you trust.
- Cards: Intel e1000 family (QEMU, VirtualBox, VMware) and Realtek RTL8139. No Wi-Fi, no virtio, no USB.
