# Receive books and fonts with Taildrop

## On the Plus

Insert a microSD card before booting, leave **Settings → Taildrop** on and wait for **Tailscale connected** on Home. Use your personal Tailscale account on both devices. The reader accepts files while awake in any app. There is no code to enter. **Books → Taildrop** shows the reader’s Tailscale name, address, status and last transfer.

## On a Mac

1. Select one or more books and fonts in Finder.
2. Choose **Share → Tailscale**. Pick the online Metalio. If you have several similar names, match the address on the reader.
3. Return to the library or tap **Rescan** to see the new books. In an open book, use **Aa → Type → Publisher & card fonts** to select a new font.

If Finder lacks the Tailscale action, enable the Tailscale sharing extension in System Settings. See [Tailscale's Taildrop setup](https://tailscale.com/docs/features/taildrop) for the Mac and iOS share sheets and the tailnet's Send Files setting. On a phone, share the original file from Files.

The stock Tailscale command also works. Replace `READER` with the IPv4 address shown on the Plus or the exact name from the targets list. Keep the colon at the end.

```sh
tailscale file cp --targets
tailscale file cp ~/Downloads/Book.epub ~/Downloads/Serif.ttf READER:
```

## Limits and recovery

Send regular, nonempty files with a known length, up to 128 MiB each. The Plus saves EPUBs in the card root and TTF, OTF and TTC fonts in `/Fonts`. Use a single filename up to 120 UTF-8 bytes. The reader rejects paths, hidden names, unsupported extensions and duplicates. Rename the file on the sender if you want a second copy. Import checks the file name and length. The renderer separately checks whether it can read the content.

An interrupted transfer stays hidden. Retry the same file from the same device while the reader stays awake and connected. The sender can resume at a matching 64 KiB boundary. Starting another file replaces the single pending partial. Standby, lost connectivity or disabling Taildrop closes the receiver and discards the incomplete file. A sudden loss of power may leave a hidden `.books-*.part` file. Completed files remain on the card.

## Scope and trust

The [MicroLink extension](main/microlink/taildrop.cc) advertises an IPv4 PeerAPI service on TCP 48488. The [receiver](main/taildrop.cc) binds only to the WireGuard interface. Keep TCP 48488 accessible between your sender and the Plus under your tailnet policy. It requires a current file-sharing grant and a matching personal, untagged owner. It checks both the live network map and the actual peer installed by the WireGuard manager. A cached IP alone cannot authorize a transfer. The reader enforces the existing packet filter and does not implement shared or cross-user inboxes.

The Plus receives files only. It does not serve library files, and does not need a Hub, Mac helper, or LAN listener. The card itself is unencrypted. MicroLink has 16 active peer slots, including the preferred Hub and Edition routes. A device can be visible in Tailscale while absent from this table.

The [native sender](https://github.com/tailscale/tailscale/blob/v1.106.3/feature/taildrop/localapi.go#L307-L363) checks incomplete uploads before sending. The Plus answers the [PeerAPI file requests](https://github.com/tailscale/tailscale/blob/v1.106.3/feature/taildrop/peerapi.go#L48-L148) and streams writes in 8 KiB blocks. The card writer syncs and closes the temporary file before renaming it without replacement.

## Verification

Run `make taildrop-check` for host tests of the control map, authorization, HTTP framing, upload, partial hashes, resumption, cancellation, unsafe names and late destination conflicts. See [the one-boot hardware check](trial/README.md#bench-check-for-reading-and-transfers) for the separate Mac-to-card test.

On 23 December 2026, the Mac running Tailscale 1.106.3 initially classified the Plus as missing PeerAPI. The native target appeared after MicroLink advertised the service. The reader initially rejected the Mac because it interpreted a null tag list as evidence that the device was tagged. A live diagnostic confirmed the coordinator sent JSON null for this untagged device. The corrected trial `521c7c6` recognized the same set of eligible peers as the host-side check.

The unmodified Mac client sent the bundled EPUB and Grotesk font in one `tailscale file cp` command. At 21:21:45 UTC the Plus reported `transfer=verified` after reopening and comparing all 60,149 bytes on microSD, then removing the private test directory. No USB-supplied code was involved.

On the [installed Home build](trial/README.md#physical-verification-on-23-december-2026-utc) `4d3fadd` the Mac discovered the target and successfully queried incomplete uploads before and after a normal reboot. The file comparison used the trial’s isolated directory to keep the personal library unchanged. The share sheets and interrupted-upload recovery still need physical checks.
