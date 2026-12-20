# Network and the library manager

VotkaOS has its **own network stack**: nothing runs on the host and no other OS is needed. It has a network card driver
(Intel e1000, Realtek RTL8139), ARP, IPv4, ICMP, UDP, DHCP, DNS, TCP, an HTTP/1.1 client and **TLS 1.2 (HTTPS)**.
It connects by itself the first time you use the network.

```
ifconfig                      card, MAC, IP address, gateway, DNS   (ifconfig dhcp = ask again)
ping [-c N] HOST              echo request
nslookup HOST                 name -> IP address
curl URL                      print the answer      (URL starts with http:// or https://)
wget URL [FILE]               save the answer       (a file is at most 4 KB in VotkaOS)
```

## Use

QEMU adds an Intel e1000 card with NAT by itself, so this is enough:

```sh
qemu-system-i386 -drive format=raw,file=votkaos.img,if=floppy -boot a
sh tools/run-qemu.sh                      # CD image + a disk
```

VirtualBox: Network, Adapter 1, NAT, adapter type *Intel PRO/1000 MT Desktop*. VMware: the default e1000 adapter.
Real machines: wired cards with an Intel 8254x/e1000 or Realtek 8139 chip.

## vk (libraries)

```
vk list / vk install NAME / vk update / vk installed / vk remove NAME / NAME [ARGS]
vk mirror [URL/|-]            read the libs list from another place (saved in /etc/vk.mirror); '-' = back to GitHub
```

`vk install ascii` downloads straight from github.com/VotkaOS/libs over HTTPS. Plugins are stored in `/lib/NAME.vkl`;
`/etc/vk.db` remembers whether each one is approved or came from a link.

`tools/vkmirror.py` and `tools/vkmirror.php` are optional: they serve the libs repository (or a local folder with
`--local DIR`, to test a change before pushing) so you can use `vk mirror` with your own server.

## Security (read this)

- HTTPS here is **encrypted, but the server's certificate is not verified yet**. That protects against someone who only
  listens. It does **not** protect against someone who actively sits between VotkaOS and the server (public Wi-Fi, a hostile
  router): they could hand `vk` a changed plugin, and plugins run with full control of the machine. Use a network you trust.
- TLS details: TLS 1.2, ECDHE with X25519, AES-128-GCM. Random numbers come from timing in the VM, which is weak.

## Limits

- IPv4 only, one TCP connection at a time, no fragmented packets, no TLS 1.3 and no other cipher suites.
- Cards: Intel e1000 family (QEMU, VirtualBox, VMware) and Realtek RTL8139. No Wi-Fi, no virtio, no USB.
