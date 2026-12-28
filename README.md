# EFI64-DOS Ethernet

Place this directory beside `kernel` and `system`. Building the OS links the
drivers and their hardware abstraction layer into `KERNEL.EXE`. No iPXE build
or firmware network service is needed.

## Shared driver HAL

Kernel drivers can include `<efi64dos/hal.h>` from the SDK. It provides
PCI configuration access, MMIO reads and writes, DMA buffers and barriers,
byte order conversions and delays. Include `<efi64dos/pci.h>` alone for
PCI configuration access. The inline helpers use the kernel allocator and
`usleep`. No Ethernet symbols are required. Hardware access is for kernel
drivers and does not add a userland syscall interface.

The default SDK install includes these headers. To update only the driver
headers and license from a configured workspace, run

```sh
cmake --build cmake-build-debug --target KERNEL.EXE -j4
sudo cmake --install cmake-build-debug --component DriverHAL --prefix /usr/local/efi64dos-sdk
```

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

## Kernel API and limits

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

The HAL assumes x86-64, coherent identity-mapped DMA, no IOMMU translation,
and firmware-assigned MMIO below 4 GiB. The Realtek driver takes its address
from the station registers after reset. Cards requiring EEPROM provisioning
are unsupported. The PCI ID tables cover more hardware than the QEMU tests.

## NVIDIA nForce

The forcedeth driver matches the NVIDIA nForce and MCP PCI IDs listed in
[src/forcedeth.c](src/forcedeth.c). It uses 32-bit DMA, polled descriptor
rings and a Clause 22 PHY. See the [iPXE MII definitions](https://dox.ipxe.org/mii_8h_source.html).
Physical hardware validation is still needed. QEMU's e1000 and rtl8139 tests
exercise the common HAL only.

To run the software model from a configured workspace, build a separate EDOS
program and disposable disk. Choose the DOS prompt and run `nvtest`. Expect
`forcedeth model passed` after two open, transmit, receive and shutdown cycles.

```sh
d=cmake-build-debug
clang --target=x86_64-unknown-windows -ffreestanding -fno-stack-protector \
  -mno-stack-arg-probe -mno-red-zone -U_WIN32 -U_WIN64 -D__wchar_t=__newlib_wchar_t \
  -D_POSIX_TIMERS=200809L -D_POSIX_MONOTONIC_CLOCK=200809L -Inet/include -Inet/src \
  -I/usr/local/efi64dos-newlib/x86_64-elf/include -c net/tests/forcedeth_model.c -o "$d/nvtest.obj"
"$d/tinycc/edos-tcc" "$d/nvtest.obj" -o "$d/NVTEST.EXE"
python3 qemu/make_boot_disk.py "$d/legacy/fatboot.bin" "$d/BOOTX64.EFI" "$d/KERNEL.EXE" \
  boot/blcfg.plist "$d/nvtest.img" --efsctl "$d/legacy/efsctl" --app "$d/NVTEST.EXE"
qemu-system-x86_64 -m 512 -nic none -drive file="$d/nvtest.img",format=raw,if=ide,snapshot=on
```

## Source

The Intel, Realtek and NVIDIA forcedeth files in `src/` were adapted from
[iPXE](https://github.com/ipxe/ipxe/tree/master/src/drivers/net).
The supplied snapshot did not identify an upstream revision. Original
copyright notices are preserved. These drivers use GPL version 2 or later.
The public HAL and PCI headers use the [MIT License](LICENSE.MIT).
See [LICENSE](LICENSE).

## License

Original EFI64-DOS contributions use [GPL-2.0-only OR GPL-3.0-or-later](LICENSE), subject to the exceptions listed there.
