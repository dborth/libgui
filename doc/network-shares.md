# Network shares (SMB)

`FileSystemDriver::getSmb()` returns the platform's `SmbDriver`, which
mounts a single SMB share as the `DEVICE_SMB` device at `smb:/`. GameCube and
Wii use `OgcSmbDriver`; Wii U uses `WutSmbDriver`; Switch uses `NxSmbDriver`. All are built on libsmb2
and register an `smb:/` devoptab, so once connected the share behaves like
any other mounted device.

Linux is the exception: network shares are the operating system's job there
(mount them in the desktop or with `/etc/fstab`), so `SdlSmbDriver` never
connects. Everything below applies to the four consoles.

```cpp
SmbShareInfo share = {};                 // host, share, user, password (empty user = guest)
snprintf(share.host, sizeof(share.host), "192.168.0.100");
snprintf(share.share, sizeof(share.share), "Files");

SmbDriver * smb = platform->getFileSystem()->getSmb();
SmbConnectResult result = smb->connect(share);   // brings the network up first if needed

if(result != SmbConnectResult::Success)
    showError(smb->connectResultMessage(result), smb->getLastError());
else
    FILE * f = fopen("smb:/roms/game.sfc", "rb");
```

`share` may also name a folder inside the share (`"Files/roms"`): `smb:/` is then that folder, and `connect()`
fails with `ConnectFailed` if it doesn't exist. Either slash works as the separator (see `SplitSmbShare()`).

`connect()` brings the console's network connection up if it isn't already
(GameCube/Wii via libogc's network stack, waiting up to 10 seconds on Wii; Wii U via the system's network
account service and Switch via a nifm network request, each waiting up to 15
seconds), and is a no-op if already connected to the same share.
Results are `Success`, `InvalidSettings` (no host or share), `NetworkUnavailable`,
`ConnectFailed` (the network is up but the server, share, or credentials
were rejected), `TimedOut` (the server never answered) or `Cancelled` (the caller
asked to stop); `getLastError()` adds libsmb2's own detail, such as an
access-denied or host-resolution message. `disconnect()` unmounts the share.
The demo's Network Share screen shows the whole flow.

**Bounded and cancellable.** `connect()` and `ensureNetworkUp()` always return
in bounded time. The share connect is asynchronous and polled in 100 ms slices; it
gives up after 15 seconds with `TimedOut`. Once connected, each request has a 30
second timeout, and `disconnect()` allows a server that has already gone away
only 2 seconds per exchange, so a dead server cannot stall app exit.

A caller that blocks in `connect()` on its own thread can let the user abort it:

```cpp
static volatile bool cancelRequested = false;
static bool CancelCheck() { return cancelRequested; }   // cheap, reads plain flags only

smb->setCancelCheck(CancelCheck);                       // polled about ten times a second
SmbConnectResult result = smb->connect(share);          // Cancelled if CancelCheck() went true
smb->setCancelCheck(nullptr);
```

The caller owns the flag, so a stale request can never abort a later attempt.
`supportsCancel()` says whether the driver honors the check (all four console drivers do), which is
how a UI decides whether to offer a Cancel button. The check also ends the wait for the
network on Wii, Wii U and Switch; on GameCube the DHCP wait cannot be interrupted, so a
cancel there takes effect once the network is up and the share connect begins.


[Back to the README](../README.md)
