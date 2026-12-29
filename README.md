# EFI64-DOS Ethernet API and diagnostics

This component provides [net.h](include/net.h) and the [net command](src/command.c).
Keep the sibling `drivers` repository beside this checkout for Ethernet hardware,
the SDK HAL, driver documentation and the forcedeth model. The `lwip` component
provides IPv4 networking.

## Shell

- `net` opens up to eight supported PCI Ethernet adapters, polls them and
  prints the PCI address, MAC, link, completed TX, queued RX and error counts.
  Boot opens supported adapters for automatic DHCP on net0. After `net off`,
  opening an adapter again resets it.
- `net off` closes the adapters, releases buffers and restores PCI command bits.
- `net test` sends frames between the first two adapters and consumes received
  frames. Run it **only on an isolated test network**. It checks 32 exchanges
  in both directions with alternating 60 and 1514 byte frames, EtherType
  0x88B5, sequence numbers and a byte-for-byte payload comparison.

From the workspace root with an existing OS build, run

```sh
cmake --build cmake-build-debug --target bootdisk -j4
qemu-system-x86_64 -m 512 \
  -drive file=cmake-build-debug/efi64dos.img,format=raw,if=ide,snapshot=on \
  -netdev hubport,id=p0,hubid=0 \
  -device e1000,netdev=p0,mac=52:54:00:12:34:01,romfile= \
  -netdev hubport,id=p1,hubid=0 \
  -device rtl8139,netdev=p1,mac=52:54:00:12:34:02,romfile=
```

The disconnected hub warning is expected. Choose the DOS prompt and run
`net test`, `net off`, then `net test`. Expect 32/32 on each run.
For PCIe, add `-machine q35` and replace `e1000,` with `e1000e,`.

## Kernel API

Include `net.h`. Call `NetInit()` once and use indices below its return value.
`NetGetInfo(i)` returns a borrowed pointer valid until `NetShutdown()`.
Call `NetPoll()` regularly from one kernel context to service descriptor rings,
reclaim TX buffers and update link state. No background thread or IRQ handler
services idle adapters. Serialize all API calls and PCI configuration access.

`NetSend(i, frame, length)` copies a complete Ethernet frame without FCS and
returns zero when accepted. It pads short frames to 60 bytes. Poll before
retrying a full TX ring. Each adapter queues up to 32 received frames.
`NetReceive(i, buffer, capacity)` returns the copied length, zero when empty
or negative errno. A buffer of `NET_FRAME_MAX` bytes accommodates one frame.
This interface supplies raw Ethernet only. IP, sockets and userland network
syscalls are outside the driver.

## License

Original EFI64-DOS contributions use [GPL-2.0-only OR GPL-3.0-or-later](LICENSE), subject to the exceptions listed there.
