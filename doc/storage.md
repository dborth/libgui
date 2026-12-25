# Storage

Every storage device is described by a `StorageDevice` (id, display name,
mount prefix such as `sd:/`, volume label, whether it is removable, whether
it is mounted automatically at startup, whether it is always shown in a
device list). The app enumerates devices, mounts them, and then builds paths
with `getMountPath()` / `getPath()`; after that, all file access is ordinary
POSIX I/O. `getPath()` returns false, with the buffer emptied, when the path
does not fit: a truncated path would name a different file, so the result must be
checked (the function is marked `warn_unused_result`). `safestr.h` has the
matching helpers, `FormatString()` and `CopyString()`, which terminate the
destination and report truncation; `CopyString()` cuts on a UTF-8 character boundary
and is meant for text that is only displayed. `getValidLoadDevices()` and `getValidSaveDevices()` list which
devices make sense as a load or save location on the current platform, and
`FindFirstMountedPath()` picks the first mounted device out of a priority
list.

Each device type has exactly one mount. A mount attempt returns
`MountResult::Success`, `DeviceNotFound`, or `MountFailed` (something is
present but can't be mounted, for example an unsupported format), and
`mountResultMessage()` supplies a short string suitable for showing to the
user.

| Device | GameCube | Wii | Wii U | Switch | Linux |
|---|---|---|---|---|---|
| SD card | SD Gecko in slot A or B, SD2SP2 in serial port 2 (FAT) | SD slot (FAT) | SD slot, mounted natively by Cafe OS | SD slot, mounted as `sdmc:/` by libnx before the app starts | The home folder stands in for it |
| USB storage | - | Up to 3 simultaneous drives (FAT), via IOS | Up to 3 simultaneous drives (FAT, exFAT, NTFS), via libmocha + libdvm | Up to 3 simultaneous drives (FAT, exFAT; NTFS and ext with the GPL build), via libusbhsfs | Up to 3 removable drives (any filesystem the system mounts) under `/run/media` or `/media` |
| GC Loader | Mounted as a FAT device | - | - | - | - |
| DVD | Data DVD (ISO9660) | Data DVD (ISO9660) | - | - | - |
| Network share | SMB | SMB | SMB | SMB | Mounted by the operating system |

**Multiple USB drives.** Wii, Wii U, Switch, and Linux each expose three USB storage slots
(`DEVICE_USB`, `DEVICE_USB2`, `DEVICE_USB3`). A newly attached drive takes
the first free slot in attach order; slots are not tied to a physical port.
On Wii this is handled by `WiiUsbMulti`, which opens each attached mass
storage device through IOS independently and presents each one as its own
disc interface. On Wii U, each slot is opened through libmocha's raw disc
interface and mounted through libdvm, which recognizes FAT, exFAT, and NTFS.
USB on Wii U requires the Mocha CFW component (available under Aroma);
without it the USB slots are simply absent while the SD card and network
share continue to work. On Switch, libusbhsfs mounts every filesystem it finds
by itself (under a name such as `ums0:/`; the library gives each filesystem the
lowest number not in use) and the three slots are handed out in attach order,
so a USB path saved in one session is not guaranteed to name the same drive
in the next. A drive's volume label is its product name, since libusbhsfs
does not report the filesystem's own label. USB support is optional on
Switch: build with `NX_USB_STORAGE=0` to leave libusbhsfs out, and the USB
slots simply never appear. On Linux the system does the mounting, so
`SdlFileSystemDriver` only reports what it finds; a card in the internal reader
is named "SD Card", and the label is the mount point's folder name, which is also
the drive's name in device lists unless it is only a UUID.

**The home folder on Linux** is its own device, `DEVICE_HOME_DIR`. With
`PlatformConfig::appFolder` set, a path starting with that folder is found under
`$XDG_DATA_HOME` (`~/.local/share`), and `getConfigFolder()` gives
`$XDG_CONFIG_HOME/<app>` (`~/.config`) for settings. Build paths with
`getPath()` so this applies; `getAppDevice()` names the device the app's own
files are on.

**Hot-plug.** Devices can be inserted and removed while the app runs.
`pollStorageDevices()` is meant to be called about once a second from a
background thread (the demo's device-checking thread does exactly this at
low priority), and reports which mounted devices disappeared and whether the
device list changed shape so the UI can refresh.

* *Linux* - the mount table is read each cycle; the home folder is always
  present.
* *Wii* - SD, all three USB slots, and the DVD drive are checked each cycle.
* *GameCube* - SD Gecko slots A and B and SD2SP2 are checked each cycle with
  an EXI presence probe. The GC Loader and the DVD drive are only touched
  when the user mounts them.
* *Wii U* - USB attach/detach is detected by scanning the USB stack (a scan
  that itself fails is ignored rather than read as "everything was unplugged");
  a mounted USB volume is verified each cycle with a real, uncached sector
  read, so a drive that was pulled is noticed even if the filesystem cache
  could still answer from memory. A device that is readable but has nothing
  libdvm recognizes (no partition table, or no FAT/exFAT/NTFS partition, such as a
  drive formatted by the Wii U itself) is marked unmountable and is not probed
  again until the USB hardware changes. A slot whose mount fails for another reason
  gets a few quick retries and is then probed on a slow backoff schedule. Both
  are cleared immediately when the USB stack reports a hardware change.
  A slot is listed only once it has mounted, and its volume label is read once per mount.
* *Switch* - the SD card is always present and is never polled. Each cycle
  asks libusbhsfs which filesystems are mounted: a slot whose filesystem is
  still there keeps it, one whose filesystem is gone is freed, and a new
  filesystem takes the first free slot. libusbhsfs cannot remount a single
  drive, so `invalidateStorageDevice()` releases the USB slot at once (the
  device list stops showing it) and the next cycle takes the filesystem back
  if libusbhsfs still has it mounted.

**File names.** `nameToDisplay()` converts a raw directory-entry name to UTF-8 for
showing in a list; the raw name must still be used for file I/O. The default copies
the name, cut on a character boundary if it does not fit. On Wii U the FSA returns
CP932 (Shift-JIS) names for files written by Japanese software, so
`WutFileSystemDriver` overrides it with `WutNameToUtf8()`: valid UTF-8 is passed
through unchanged and anything else is decoded as CP932.

`isDevicePresent()` is a cheap, cached check that never mounts anything, so
a UI can list only devices that are actually there (devices flagged
`alwaysListed`, such as the network share, are shown regardless). On a mount
failure or a read/write error, `invalidateStorageDevice()` marks a device to
be re-mounted fresh on its next use.


[Back to the README](../README.md)
