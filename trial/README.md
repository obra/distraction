# One-boot Evener trial on the CrossPoint Plus

**Scope and recovery.** These notes describe a specific 16 MiB Plus with a CrossPoint layout. The offline checks pin the bootloader, partition table, stock app0 and initial selectors. The Home receipt audit also requires the exact recovery fork used in these tests. The fork, backups and device-specific installer are outside this repository. A mismatch stops verification. Do not substitute a new checksum to bypass a failed check. Generic ESP-IDF uploads and erases can destroy recovery.

This trial keeps CrossPoint in app0 and leaves Evener unconfirmed in app1. The next **normal reset** should select CrossPoint even after a healthy Evener session.

**Settings survive rollback.** Evener and CrossPoint share the 20 KiB internal NVS partition at `0x9000`. Evener saves the last successful Wi-Fi profile, device preferences and up to four paired Hub records under `evener`. MicroLink stores Tailscale keys under `microlink` and its peer cache under `ml_peers`. The namespace names keep records separate. Both firmware images can read the unencrypted data. Keep full backups private. Evener stops on NVS initialization failure and leaves recovery to the operator.

A reader without saved settings needs Wi-Fi setup and Tailscale approval. Use [Listen for chirp](../firmware.md#pair-and-read) for initial Hub pairing. On subsequent Evener boots, the saved Hub address sets MicroLink's priority peer before connection.

## Persistent Home

The daily-use [Books](../books.md), [Edition](../edition.md) and Evener firmware uses the same app1 partition as the diagnostic build. It identifies itself as `home-<revision>`. A one-boot image instead identifies itself as `trial-<revision>`. The launcher in the CrossPoint fork accepts only the latter. Neither the Home screen nor its Settings offers a CrossPoint restart in the persistent build.

Build in a separate directory with the pinned trial toolchain described below. For [Edition](../edition.md), set `EDITION_NODE` to your server’s Tailscale host name. Use `python3 -B tools/edition_peer.py "$EDITION_NODE" --relay` and configure `CONFIG_ML_DERP_REGION` in the Home sdkconfig for that region. Protect the build files, which contain private network destinations. For a fresh build, use a verified matching SDK configuration from the trial as the initial `build-home/sdkconfig`.

```sh
make assets
cmake -S . -B build-home -G Ninja -DSDKCONFIG="$PWD/build-home/sdkconfig" \
    -DEVENER_HOME=ON -DEVENER_TRIAL=OFF -DEVENER_READING_CHECK=OFF -DEVENER_TURN_CHECK=OFF \
    -DEVENER_SOUND_TRIAL=OFF -DEVENER_TRANSFER_CHECK=OFF -DEVENER_EDITION_CHECK=OFF -DEDITION_NODE="$EDITION_NODE"
cmake --build build-home --target app partition-table
python3 -B tests/trial.py "$BACKUP" --home
```

Keep generic flash and erase commands disabled. On installation preserve the loader, table, both data partitions, app0 and the first selector. Stage and verify app1 before arming the second record. On first launch the loader still sets PENDING_VERIFY. Home checks the running slot, renders the embedded EPUB on its library task, starts the network worker, and waits for a healthy displayed frame of Home or the paired newspaper. When the saved lead opens first, the catalog task must also finish. Only then can the firmware confirm app1. Neither Wi-Fi access nor a card is required to reach this point.

For a subsequent update of a confirmed installation, preserve a fresh full backup and verify it against the device. Select the known-good app0 recovery image using only the second record before staging app1. Verify both images, the original first selector and the full flash before activating the candidate. Run the two-stage receipt audit offline with the private installation directory, archived image and ELF, stock full backup, and the CrossPoint fork binary.

```sh
python3 -B tests/home.py "$RECEIPT" "$ARCHIVE" "$BACKUP" "$CROSSPOINT_IMAGE"
```

The audit reconstructs both full 16 MiB digests using the exact expected app1 sector range and the second selector. The receipts cover the staging and selection operations before boot. They do not cover normal runtime changes in NVS or the bootloader’s subsequent confirmation transition.

For an Edition field check, configure a separate build with `EVENER_TRIAL=ON`, `EVENER_EDITION_CHECK=ON` and an `EDITION_NODE`. Turn off Home, Books, sound and transfer fixtures. This trial selects 64 MiB on an unconfigured card and writes unencrypted post text. It requires a paired account, no pending decisions and a usable first page. The test stops the tunnel and Wi-Fi driver, remounts the cache and opens one unread source. Treat its console as private.

Verify the article has actually appeared on the panel and is still unread at revision zero on the server. Only authorize a change on a library where testing is permitted. A matching `read <article number>` line over USB within two minutes runs **Read & next** on that source. The fixture reopens the journal and requests a connection to the original network. Check the applied count separately from the number still waiting. An empty queue alone can also mean a conflict or an article read elsewhere. A concurrent read must never be undone as part of test cleanup. Add `--trial` to the receipt check above to require a one-boot image. Install ordinary Home separately when finished.

A confirmed Home boot persists across restarts. The original image remains in app0 for manual recovery. An ordinary restart no longer chooses CrossPoint. A failed future boot **after confirmation** may require the USB recovery procedure below. Restoring only the verified second selector keeps current credentials and progress. Returning from recovery to a persistent image requires a separate USB operation. Full-flash restoration would also revert saved settings.

### Physical verification on 24 December 2026 UTC

The [Edition sync measurements](../edition.md#incremental-sync-and-newspaper) used daily `home-b160102` (5,966,656 bytes) followed by `home-0c640a9` (5,976,624 bytes, leaving 576,976 bytes in app1). Each installation started with a verified 16 MiB backup. Staging and selection matched both reconstructed full-flash digests. Home confirmed at 02:36:22 UTC. A read-only check at 02:38:14 matched the installed application, boot records, loader, partition map and complete CrossPoint slot. The following restart selected Home and restored the newspaper before Wi-Fi associated.

The [offline Edition trial](../edition.md#physical-verification-on-24-december-2026-utc) used `trial-a3e483f`, followed by daily `home-fc3fe30` (5,961,104 bytes, 592,496 bytes available in app1). Each install started with a verified full snapshot. The independent receipt checks reconstructed the staged and selected 16 MiB digests for each build. Only app1 and the second selector changed during installation. The checks included the whole CrossPoint slot, including padding and retained sectors.

Daily Home confirmed at 01:46:46 UTC. It mounted the cache before Wi-Fi connected and replayed the pending read through the saved Edition pairing. The physical test exercised a restart between recording and replay. The USB article command is absent from daily Home.

At 01:54:35 UTC, a read-only USB check matched the original first record, VALID Home record, bootloader, map, complete CrossPoint slot and the installed Home image. A normal restart selected Home at 01:54:37. At 01:54:42 the card mounted with all 53 checkpointed posts and no pending reads. The radio acquired an address at 01:54:57. At 01:55:26 Tailscale came online, the Hub returned five rows and speech readiness, and the Edition peer resumed exchanging data.

### Physical verification on 23 December 2026 UTC

Home `home-4d3fadd` (5,904,480 bytes) receives books and fonts through [native Taildrop](../transfers.md). The installer read and verified a fresh 16 MiB backup. Both full comparisons and the offline audit passed. Only app1 and the second selector changed. Home confirmed its slot at 21:30:57, connected to Tailscale at 21:31:32 and received five navigation rows and speech readiness from the paired Hub. The Mac listed the Plus as a Taildrop target. Its request for incomplete uploads returned HTTP 200 and an empty list.

At 21:32:17 a read-only USB check verified the VALID Home selector, both applications, CrossPoint’s selector, the bootloader and partition table. The active reading record matched across four diagnostic backups, the installation backup and the live readback. A normal reset selected Home again at 21:32:19. The first Wi-Fi association failed with reason 203. The automatic retry acquired an address at 21:32:39. At 21:33:05 the Plus rejoined Tailscale and received five navigation rows and speech readiness. The Mac listed the same target and the reader again returned HTTP 200 for the incomplete upload list.

Home `home-8254037` (5,894,032 bytes) includes [white cleanup and a manual clear](../books.md#managing-ghosting) and the original file receiver. It runs without automated taps or the USB test code. Both full 16 MiB comparisons passed. The offline audit reconstructed both digests and found changes only in app1 and the second selector. Home confirmed itself at 20:29:19 and reached Tailscale, six navigation rows and speech readiness at 20:29:49.

At 20:30:17 a read-only USB check verified the loader, partition table, both images, original first selector and VALID Home selector. The active reading record matched across the three diagnostic backups, the installation backup and live readback. A normal restart selected Home at 20:30:19. Wi-Fi association failed once with reason 203. The reader retried automatically, acquired an address at 20:30:39 and rejoined Tailscale at 20:31:03. The paired Hub again reported six navigation rows and speech readiness.

The Books update `home-45427a8` (5,874,144 bytes) confirmed itself at 19:25:14. It reached Tailscale, the paired Hub and speech readiness. Both full 16 MiB comparisons and a separate offline receipt reconstruction matched. Only the Home slot and second selector changed during installation. At 19:26:33 a read-only USB check verified the bootloader, table, both applications, original first selector and VALID Home selector. A normal reset selected Home again at 19:26:34. After one Wi-Fi association failure (reason 203), the automatic retry acquired an address at 19:26:54. Tailscale returned at 19:27:15 and the paired Hub reported six navigation rows and speech readiness at 19:27:16.

The reading record matched across all four pre-install snapshots and the final live readback. The host library decoded and re-encoded the record unchanged. The startup `books=restored` diagnostic is specific to a most-recent bundled sample. The self-test opens that sample in a private library, so a card book at the head of the list changes the test copy’s order and suppresses the message. These checks leave personal books unopened.

The installer staged `home-6f2a25f` (3,378,832 bytes) and verified two full 16 MiB comparisons. The receipt audit matched the staged and armed images, preserving app0 and its selector. At 15:02:27 Home confirmed itself after a displayed launcher and a restored position in the included EPUB. The Hub listed six sessions and advertised speech.

A separate read-only USB check verified VALID on app1, both images, the first selector, loader and partition table. After a normal reset at 15:03:26 the Plus selected Home again, restored the reading record and displayed Home. The first Wi-Fi association failed with reason 203. The saved network stayed eligible in the existing bounded reconnect worker. Without intervention it acquired an IP at 15:03:47 and rejoined Tailscale at 15:04:16. Six session rows and speech readiness followed. This verifies recovery from a failed association. The console did not establish why the access point refused the first attempt.

The [Edition read-through](../edition.md#verification-on-23-december-2026) and [physical book checks](../books.md#verification) ran on diagnostic builds. The persistent image runs without simulated taps. It does not open personal books or post requests to change reading flags at startup.

## Switch on the Plus

The local CrossPoint fork at `4671f10` adds **Settings → System → Open Evener**. Confirm to start Evener once. Cancel stays in CrossPoint. In Evener choose **☰ → CrossPoint → Restart** to return. Finish or discard drafts first. A short press of Power puts Evener on standby and keeps it running.

Keep CrossPoint in app0. Its launcher validates the previously used trial and rearms the second selection record. The bootloader handles the transition from NEW through PENDING_VERIFY to ABORTED on the next normal restart. The first record continues to select CrossPoint. Skip the stock USB launcher with this fork. Normal firmware updates, merged images and the upstream Plus partition table can overwrite the other app or its selection record.

On 23 December 2026 the installer verified a fresh 16 MiB snapshot, staged Evener `94fd6c8` at `0x650000` and wrote CrossPoint `4671f10` at `0x10000`. The final full-flash comparison matched the snapshot with only the two sector-aligned app ranges replaced. No selection records were written by the installer. A normal reset started the reader. The next two Evener boots at 13:29:20 and 13:30:32 UTC each reached six displayed sessions with speech available, separated by a normal restart at 13:30:17. The tester confirmed the on-device round trip through both menus. The release reader is quiet on serial. Book position was not independently checked.

## Reader and voice verification

**Reconnect on 23 December 2026 UTC.** On the running `bc5f8b5` trial, the tunnel left Online at 03:58:28.898 and returned at 03:58:46.698. The list recovered unaided with speech ready. Three partial updates spanned the transition. The reader showed the cached offline page, an intermediate loading message and the recovered list. The filtered serial events establish the state transitions and panel timings. They do not identify why the tunnel disconnected.

Build `94fd6c8` keeps the cached offline notice until automatic list recovery finishes. The host test compares the disconnected and recovering frames pixel for pixel and checks that a manual refresh still shows loading. Regular and trial builds, the offline bootloader check, isolated Hub launch and SDL tests passed. This change has not been installed on the Plus.

**Session picker trial on 23 December 2026 UTC.** The Mac verified the previous Evener and CrossPoint images, loader, layout and both boot records, then read back a new 16 MiB backup and verified it against flash. Trial `bc5f8b5` occupied 3,120,144 bytes. The installer checked the app1 bytes and sector padding, reverified CrossPoint and changed only the second boot selector. ROM startup appeared at 03:55:37 UTC. The saved Hub was visible after five seconds and DHCP completed after eight. Tailscale came online at 03:56:13 without a manual ping. The Hub reported speech ready. The display finished showing six sessions with another page available at 03:56:15.

**Switching apps.** In an Evener trial, use **Settings → CrossPoint → Restart**. Cancel leaves the trial running. A normal restart discards in-memory drafts. The installed CrossPoint image needs USB assistance to start Evener again. The separate local CrossPoint fork recognizes the `metalio_agent` project and a `trial-` version prefix, added in `d17d3eb`. This lets it distinguish one-boot builds from builds that confirm themselves. The identifier is for trusted local images. It provides no authentication. The fork was not installed during the trial.

**Native Hub dictation on 23 December 2026 UTC.** Trial `7228ed4` booted at 03:15:08 after backup, staged readback and verification of both boot records. Only app1 and the second selector were written. The saved Hub appeared at 03:15:13, DHCP completed at 03:15:16 and Tailscale came online at 03:15:42 without a ping from the Mac. While the tunnel connected, three list actions showed errors. The first authenticated response at 03:15:42 returned six Live rows and advertised speech. The reader loaded several filtered lists and showed a real conversation at 03:16:00.

At 03:16:10 the first physical AI hold produced a complete audio block 20 ms after the debounced key event. The Listening frame finished 981 ms after that block. A 30,240-sample take (1.89 s) went to the paired Hub with LunaRoute and `whisper-large-v3` enabled. The draft appeared 2.02 seconds after the transcription log event, including the display update. The tester confirmed that the first word and the rest of the phrase were correct. The filtered log retains timing and state only. Creation and receipt replay were exercised on a disposable Hub.

On 23 December 2026 UTC, trial `00a5286` restored the saved Hub, Wi-Fi and Tailscale identity. The interface stayed down until traffic from the Mac prompted a peer handshake. The Plus then showed six sessions and speech readiness. The tester confirmed settings worked and opened two conversations. Several other sessions failed. Four of the first six responses exceeded the reader's 192 KiB ceiling because a windowed thread read included diagnostics outside the turn budget.

Three physical AI holds failed after 620, 163 and 99 ms of reported recording. In each case the I²S receive queue overflowed before transcription. The five-block queue gives the radio worker about 50 ms to drain it. The log cannot identify the precise blocking task. Firmware `7228ed4` converts each completed block into the recording in the DMA callback. Audio mode setup runs at startup and recording can start before the Listening frame finishes. Its other changes include an explicit peer handshake when the assigned interface has no link and [bounded conversation reads and project navigation](../firmware.md#pair-and-read).

On 23 December 2026 UTC, the Plus booted the ordinary one-boot image `74eedcc` with USB control disabled. The installer checked the hardware identity, loader, partition map, both selection records, complete CrossPoint slot and previous Evener image. It wrote 2,946,912 bytes at `0x650000`, verified the whole programmed region with erased padding and wrote the second selector at `0xf000`. The first selector stayed untouched. The offline bootloader rehearsal covered rollback, invalid images and manual restoration. The regular application was built separately and was never installed.

The saved Hub appeared at 00:11:42 UTC. Wi-Fi acquired an address at 00:11:45, Tailscale came online at 00:12:13 and the Hub returned six rows with more available at 00:12:17. The panel displayed those rows with no error. No chirp, sign-in or built-in priority address was needed. Background peer-table and STUN warnings continued without changing the resting list.

The [side keys and Markdown controls](../firmware.md#pair-and-read) use the same renderer in the trial and simulator. The host tests feed sampled button states into the vendor debounce code, check page changes and repeats, cross history boundaries, and compare rendered Markdown frames. Run `make test` and `build-host/voice/bin/python -B tests/qr.py` to generate a synthetic Markdown preview at `build-host/markdown.png`.

On 22 December 2026 UTC, diagnostic image `9c29114` restored the same Hub and opened a real session after reboot. USB supplied the press and release events. The Plus microphone recorded 104,160 samples at 16 kHz from the Mac speaker. The [Hub-side companion](../tools/reader_voice.py) sent the finished take to LunaRoute. All reference words matched after normalization, and the provider's exact returned text matched the draft digest. The automation stopped at review. Later, the resting transcript showed no display update for 9 minutes 47 seconds despite ongoing network events.

The automated tests for Send, Queue and receipt recovery use a disposable Hub. One simulator run reported that sending failed and retained the draft. The failure did not recur during an instrumented run and three further full simulator runs. The cause was not established.

## Pairing and network history

**Hardware pairing on 22 December 2026 UTC.** Build `9d9f69d` rejoined Wi-Fi and used the same Tailscale registration without another approval. The private build set `CONFIG_ML_PRIORITY_PEER_IP` to the Mac's numeric tailnet address. The peer table was full, and MicroLink evicted a lower-priority entry. The Mac reported a WireGuard handshake and traffic in both directions. No relay-only test was performed. The repository defaults leave the priority address empty.

The Mac played the Hub encoder's 49-byte, two-fragment invitation through its speakers. A synthetic control decoded byte for byte. Three real invitations each reached 50% and were cancelled. On the successful attempt the Mac played the full sound and repeated the first fragment. The reader decoded the invitation about 13 seconds into the listen. The operator verified a single pending Metalio claim against all eight comparison groups on the reader before approving that exact key. The reader saved the Hub, fetched six Live rows with more available and reported a successful full display refresh with six rows and no error. The Hub independently reported the same page size and continuation. No real conversation was opened. A single play remains unreliable.

**Sound diagnostics.** `bf1946d` completed two uninterrupted 20-second listens without a complete invitation. With `c49d523`, separate tests at the same playback gain rejected two copies of the first fragment and validated two copies of the second. The [integration test](../tests/live.cc) reproduced a lost-tone failure and verifies the [receiver correction](../main/chirp-erasure.patch) against the Hub's encoder. This isolates one failure mode. It does not establish why every acoustic attempt failed.

The optional `EVENER_SOUND_TRIAL` CMake flag is for a separate, USB-attached `EVENER_TRIAL` build. The standard trial and regular build exclude these controls. For the first 30 minutes after startup the diagnostic image accepts a newline-terminated `probe` or `pair` over USB while online, awake, idle and unpaired. Each requests one visible listen. A probe returns a SHA-256 fingerprint of the decoded invitation and discards it before the Hub claim. Pair uses normal enrollment. Compare the SHA-256 of the complete formatted Hub code to the displayed reader state's fingerprint before approval. Once paired, `open` selects the first visible session and `down` and `up` supply AI key events. A diagnostic hold expires after ten seconds. These commands cannot submit a draft. Keep the operator local. Retain only aggregate counts and outcomes in the event log. The standard serial filter omits the fingerprints.

**Setup sound trial on 22 December 2026 UTC.** Build `9ce8303` joined Wi-Fi and brought up WireGuard. All three attempts got microphone samples. Two stopped within about a second, and one lasted about 14 seconds. Each interruption coincided with a partial display update in the same second. No complete invitation reached the claim step. The firmware reported a single error for RX queue overflow, incomplete reads, timeouts and other driver errors, so the exact failure on this unit remains unconfirmed.

The Plus display feeds both cores at top priority. The setup sound decoder uses a queue of five 10 ms microphone blocks. To prevent a refresh from starving the receiver, the worker checks for microphone samples, pauses RX while the listening prompt is drawn, and starts a fresh stream after physical display confirmation. The screen defers incidental changes during capture. Check the next trial's filtered `mic_read` diagnostics if an interruption recurs. Verify a full 20-second quiet listen and an actual Hub chirp separately.

**WireGuard trial on 22 December 2026 UTC.** Firmware `ebbfcde` joined Wi-Fi and reached the online state after Tailscale approval. The reader verified an active WireGuard interface with the assigned address. The Mac saw the new registration. MicroLink emitted 99 peer-table-full warnings with the 16-peer configuration. Neither Tailscale discovery nor an ICMP ping through WireGuard received a reply from the reader. The warning count does not identify which peers were omitted. Verify the Hub peer and relay path separately.

**Wi-Fi and Tailscale trial on 22 December 2026 UTC.** The tester confirmed the Evener screen. Build `897a3fc` showed the Wi-Fi password during entry. The reader associated, obtained an IP address and synchronized its clock. The tester approved the device on the phone. The Mac's tailnet map showed a new reader registration. About two seconds later the firmware panicked. Serial output showed a reset and CrossPoint startup. The crash reason on the reader was blank. The next preflight found sequence 2 marked ABORTED and the CrossPoint record intact. Neither a functioning WireGuard route nor a working DERP connection was verified.

**Diagnostic boot of the same image.** Only the second OTA sector was written. Both application slots matched the backup. After approval, core 1 reported a load access fault at `0x400712d2` in `esp_netif_is_netif_up`. The return address `0x400714b0` points into `netif_callback_fn`. The stack included MicroLink's `wg_netif_bring_up_in_tcpip`, lwIP's `netif_set_up` and its interface callback dispatcher. CrossPoint started automatically. Keep the ELF from `897a3fc` for these addresses.

WireGuard owns `netif->state`. The default ESP-IDF callback also reads that field as an `esp_netif_t *`. This SDK reserves a separate client data slot for ESP-NETIF when bridge or PPP support is enabled. [The build defaults](../sdkconfig.defaults) enable bridge support for that slot. The SDK requires Ethernet headers to compile it. Evener creates no bridge. The [tunnel build](../main/tunnel.cc) rejects configurations that still alias the pointers.

An offline RV32 test exercised the SDK status callback with a foreign interface and a managed Wi-Fi interface. The previous configuration treated private driver data as an ESP interface. With separate storage, the callback ignored the foreign interface and delivered Wi-Fi up and down events. The Plus then passed the interface startup that had crashed twice.

During a separately authorized trial, keep the USB connection open after boot and pass complete lines through [the serial filter](../tools/trial_log.py). It accepts standard input or individual lines via `status(line)` and has no device controls. Save fault details with the exact ELF for address lookup. Avoid saving raw console text, login URLs or stack contents.

**Corrected trial on 22 December 2026 UTC.** Build `4e63ed7` booted on the Plus. Before staging, the first OTA record held sequence 1 and the second held sequence 2 marked ABORTED. Both CRCs passed. The new 16 MiB snapshot preserved the current settings and matched the original CrossPoint slot. A full readback verified app1 before activation. Only the second record changed to activate sequence 2 as NEW. A second full-chip verification passed before reset.

The application passed the app1 and PENDING_VERIFY checks. The serial log showed the FT6336 touch controller responding, the card mounted, one full display update and two partial updates succeeding, and Wi-Fi starting in station mode. No further reset appeared during the 23-second capture. The trial was left unconfirmed.

**First trial.** Build `31bf08f` failed before `app_main`. The installed bootloader automatically returned to CrossPoint 2.1.0 after the CPU lockup. The serial log showed CrossPoint saving a panic report to the microSD card and opening its crash screen. Tap the screen or press Back to dismiss it. A manual restore has not been tested.

**Do not reuse 31bf08f.** Core 0 failed fetching the instruction at `0x40063af2` in `esp_cpu_configure_region_protection`. The installed loader maps executable flash through memory attribute entry 7. The [ESP-IDF v6.1 startup code](https://github.com/espressif/esp-idf/blob/fff9895c82d744c7237be8847347bdd1b07c6643/components/esp_hw_support/port/esp32s31/cpu_region_protect.c#L49) reassigns that entry to PSRAM while executing from flash. The [matching SDK revision](https://github.com/espressif/esp-idf/blob/94639ab7251fc8230ca725df638c9a57dbb17153/components/esp_hw_support/port/esp32s31/cpu_region_protect.c#L21-L88) runs the transition in internal RAM and keeps flash in entry 7. The trial build pins the S31 startup implementation and checks the resulting ELF and load segments.

**Never use the SDK's generated upload instructions for this trial.** The SDK assumes app0 for a new installation. The trial CMake configuration blocks its flash and erase targets, but generated argument files and the ordinary build still target protected regions. The offline package has no installer.

## Bench check for reading and transfers

Use `EVENER_READING_CHECK=ON` only with a one-boot trial. The [reading check](reading_check.h) uses transient progress and the bundled story. It runs the page-turn exercise and navigation tests unless actual input takes over. Serial `turn_us` measures action to presentation, `erased_permille` the estimated area erased per thousand pixels and `settle_us` the extra white pass. Time the latter separately.

The reading trial first displays a [fixed Japanese passage](japanese.h) for 20 seconds. Run `make books-check` and compare the printed Japanese panel CRC to `japanese_crc` on the device. Both use the full native buffer after rotation. Inspect `build-host/japanese.pbm` and the actual panel for legibility. The CRC covers only the specimen. Rendering runs on the Books worker because FreeType uses a 16 KiB stack buffer.

For the [rested side-key comparison](turn_check.h), use a separate build directory and enable `EVENER_TRIAL`, `EVENER_READING_CHECK` and `EVENER_TURN_CHECK` only. The fixture leaves Wi-Fi inactive because tunnel initialization takes the flash lock and disarms key input. Day and Auto apply in RAM for this boot. Leave the device untouched until the last page. Discard incomplete or interrupted runs.

* The first 56 turns wait 1.2 seconds each after a healthy frame. Each group of four uses control, candidate, candidate, control. Both paths run in the same binary on the same two pages. The control skips early power and uses ordinary rotation. Both paths keep normal maintenance. Only an explicit `EVENER_FAST_CLEAN_CHECK=ON` in this diagnostic selects the vendor’s shorter GC16 table on candidate turns. It failed the optical check on the test Plus.
* The next 321 candidate turns wait 80 ms each. The final text page stays on screen for inspection. Look at the margins, picture outlines and ink weight immediately and again after 30 seconds. After 45 seconds the fixture taps the page number once for a same-page full clear. Compare the same areas after that flash. A successful panel receipt cannot measure residual ink.
* `press_us` starts when the power task samples the injected key. It includes the real debounce path and ends at the same healthy frame as `turn_us`. The time between a finger press and the first sample, optical settling and later conditioning are outside this measurement. `panel_reuse` identifies actual use of prepared pixels, `prime_us` times early power and `maintenance_fast` identifies the selected GC16 table. These times can overlap. Never add them to `press_us`.

On a Plus with the default automatic refresh policy, the packaged story exercise in trial `7faa9ef` recorded 41 cached turns between an illustration and text. Median action-to-display time was 254 ms for 27 warm partial updates, 486 ms for eight partial updates that had to power up the panel, and 1,075 ms for six full updates. Overall median was 309 ms. The device was also connecting to the network and mounting the reading catalog during the run. Timings start at the scripted action and end at a healthy display receipt. They exclude button debounce and any later white pass.

Persistent Home starts the full clear on the panel task while the card, fonts and lead page are prepared. Only the first presentation can consume that clear. The driver still performs GC16 and a failed early clear falls back to the ordinary clear path. Compare `first_frame_ms` across boots from the device timer. ROM startup and the power-key wake hold are outside that interval.

For a mounted test card, enable `EVENER_TRANSFER_CHECK=ON` on that one-boot trial. This disables automatic taps. The diagnostic requires `EVENER_READING_CHECK=ON` for isolated reading history and excludes sound tests and persistent Home. On the Mac check `tailscale file cp --targets` and select the online reader by its Tailscale IPv4 address. After `transfer=authorized` and `transfer=listening`, run the following command with the actual destination in place of `READER`.

```sh
tailscale file cp main/generated/railway.epub fonts/Grotesk.ttf READER:
```

The [fixture](transfer_check.h) creates a new temporary directory, checks the card bytes against both embedded files, removes the two fixtures and their directories and emits `transfer=verified` on success. An unexpected file or card failure may leave the temporary directory in place. Disable both check flags explicitly before rebuilding a general trial in the same build tree.

## Reopen an installed trial from stock CrossPoint over USB

The [Mac helper](../tools/rearm.py) is for this Plus with the original reader in app0. It requires the preflight backup and security log, the verified trial archive, and the ESP-IDF Python environment. Without `--boot-once` it only validates local files. Run `python3 -B tests/usb_trial.py` for offline selector tests.

Only use the USB launcher after a normal restart has returned to stock CrossPoint. Close other serial readers first. Starting the launcher with `--boot-once` resets the reader. It verifies the device, layout, original CrossPoint, installed trial and expected boot records, then writes and reads back only the second boot sector. If any check fails, inspect the records before proceeding. Do not use this helper once the CrossPoint fork replaces app0.

## Prepare and rehearse offline

Use a separate ESP-IDF checkout at `94639ab7251fc8230ca725df638c9a57dbb17153` with its submodules and activate its environment. Keep the [regular firmware build](../firmware.md#build-and-check-without-hardware) separate. Start with a fresh `build-trial` directory when changing SDKs or switching from a RAM-backed trial with `CONFIG_NVS_BDL_STACK=y`. The rehearsal uses the RISC-V compiler, ESP-IDF Python environment and QEMU with RV32 Zcmp support (tested with 11.1.2). It needs the verified 16 MiB backup with its adjacent SHA256SUMS. It never opens a serial port. Run from the repository root.

The build applies a [two-call display driver patch](lcd-group.patch) in the build directory. The matching SDK takes the LCD group ID, which is zero on this board. The vendor submodule stays untouched. The rehearsal checks that the compiled memory configuration routine is loaded in IRAM and matches the machine code in the installed CrossPoint image.

The original backup is a rehearsal fixture. After the hardware rollback, the live selector and app1 can differ from that fixture. Any subsequent device trial needs a fresh read-only snapshot, a review of the current records and separate authorization. The original selector assumptions must not be applied blindly.

```sh
make trial-check BACKUP="/path/to/metalio-eink4-plus.bin"
```

Add `OUTPUT="/path/to/new-directory"` to save the three binaries and their checksums. The directory must be new so separate runs stay distinct. To recheck an existing build without recompiling, run `python3 -B tests/trial.py "/path/to/metalio-eink4-plus.bin"`. The [rehearsal](../tests/trial.py) pins the installed bootloader, [partition table](crosspoint.csv), CrossPoint slot and both starting OTA entries. A mismatch needs a new preflight and review.

| File | Intended location | Purpose |
| --- | --- | --- |
| `evener-app1.bin` | app1 at `0x650000` | Trial application only. The slot is 6,553,600 bytes. |
| `trial-ota1.bin` | Second OTA sector at `0xf000` | Sequence 2 in state NEW. Activates the verified trial exactly once under normal boot conditions. |
| `crosspoint-ota1.bin` | Same second OTA sector | Original 4 KiB sector from the backup. Restoring it lets the sequence 1 record at `0xe000` win again. |

The two selector files are alternatives. Staging and activation leave the bootloader, partition table, settings, first OTA sector, app0, SPIFFS and core dump untouched. Once Evener runs it can write settings. Staging app1 can overwrite an earlier application. Preserve a verified full backup first.

## How recovery works

1. **Before any authorized trial**, preserve the microSD separately or remove it while powered down for a card-free first test. Confirm the same device and security state, retain a verified current backup, and recheck the live layout, bootloader, app0 and both selection records against the rehearsal. Verify the package checksums. Only the optional **Use card** action requires a microSD.
2. **Stage before activating.** The future installation must verify the application readback in app1 while CrossPoint remains selected. Only then can the second selector change. Keep the first selector intact. An interrupted application transfer leaves the original selection in place.
3. **First normal boot.** The loader changes NEW to PENDING_VERIFY before launching app1. Evener checks its slot and pending state before opening internal settings. It displays EVENER TRIAL and deliberately skips confirmation. Returning to CrossPoint leaves the saved settings and server-side registrations in place.
4. **Return to CrossPoint.** A five-second power hold in a responsive trial requests a normal restart. If the app stalls, a hardware reset should have the same effect. A short power press only toggles standby. Deep sleep wake can skip boot validation on this bootloader. On normal reset the loader marks the unconfirmed image ABORTED and selects app0. A rejected app1 image also falls back to app0 during the same boot.
5. **Manual recovery if needed.** If normal reset fails, stop and inspect both selectors and app0 through the ROM loader. With the verified first selector and CrossPoint image intact, restoring and verifying only the original second selector is sufficient to reselect CrossPoint. A boot selection change leaves Evener bytes in app1. To undo staging as well, use the saved bytes for the affected sector-aligned app1 range. Preserve the full snapshot for recovery if other regions have changed. No physical restore was attempted.

## What the offline result establishes

The [RV32 test](../tests/trial_boot.c) runs the original selection, CRC comparison, state transition and slot search code from the pinned bootloader at its [linked addresses](../tests/trial_boot.ld). It simulates reading and persisting OTA records, ROM services, the unencrypted device state, RTC updates, image acceptance and final handoff. It checks the original boot, first trial, unconfirmed reset, repeat reset, erased or bad-CRC second record, manual deselection of a confirmed app and rejection of app1.

Separate checks verify the trial image digest, ELF identity, size and linked storage and OTA functions. An in-memory staging and recovery pass checks the byte boundaries and reconstructs the entire original snapshot. This cannot establish flash durability, behavior during a physical power loss, successful panel startup, radio operation or actual device recovery. The [firmware feature boundary](../firmware.md) still applies.

An independent host check used the matching ESP-IDF NVS implementation on an in-memory copy of the pre-`ebbfcde` settings partition. All 53 existing items survived 16 rounds of writing synthetic Wi-Fi and Hub records and a full 16-peer cache. Fresh processes read the updated records and the same six synthetic identity blobs each time. The two Evener boots above reused Wi-Fi, Tailscale and Hub settings.
