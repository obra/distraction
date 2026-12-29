# Evener firmware for the Metalio E-Ink 4 Plus

The target is the 4G and camera Plus, using Wi-Fi only. The [one-boot hardware tests](trial/README.md) restored the Hub after reboot and verified push-to-talk through native Hub dictation with LunaRoute. CrossPoint remains the fallback.

**For the Plus running CrossPoint, use the [one-boot trial and recovery rehearsal](trial/README.md).** Both builds save settings in internal flash. The trial leaves the app pending and uses a long power hold to request a restart into CrossPoint. CrossPoint can read the saved settings. The regular build uses a different partition map. Its default install instructions would overwrite CrossPoint.

## What this build does

1. The [entry point](main/main.cc) checks the trial boot record or runs the regular board wake check, initializes storage, display and input, then draws Evener. Only the regular build confirms a pending OTA image after a healthy visible first frame. The firmware never automatically erases NVS on initialization failure.
2. **Choose Wi-Fi** opens the [signal tuner](docs/controls-plus.png). Each peak represents a scan result in list order. Height shows signal strength. Tap a peak or use the side keys to find a network across pages. Tap the highlighted name or any row to see the next step. Open networks ask for confirmation. For a secured network enter the printable ASCII password, then tap **Connect**. The keyboard shows the password as you type, up to four rows of 16 characters. **Connect** and the **Wi-Fi** return key clear the entry and request a full display refresh. The [radio worker](main/radio.cc) saves one profile after the corresponding new connection has an IP address. Failed attempts leave the previous profile on disk. The vendor worker retries a dropped link up to three times. Wi-Fi setup does not use the card. Hidden networks, enterprise authentication and captive portal login have no setup flow.
3. After DHCP, the reader waits for a clock sync from `pool.ntp.org`. Then [MicroLink](main/tunnel.cc) starts directly on the reader as `evener-metalio`. It uses the Tailscale control plane, direct peer discovery and DERP relay support. The build requires certificate chain and date checks and tailnet packet filtering. If time sync is blocked, the screen stays at **Setting the clock**. **Reconnect** restarts time sync and the client.
4. For interactive sign-in, scan the displayed QR with a browser on another device and review the destination and device before approving it. The [renderer](main/screen.cc) accepts only the HTTPS login.tailscale.com origin. Treat the QR as a temporary credential. No preauthorized Tailscale key is compiled in.
5. **Connected** requires MicroLink's connected state and an active local WireGuard interface with the assigned tailnet IPv4 address. This establishes local interface readiness. Only a successful exchange with a peer can establish reachability. The [connection logic](main/network.cc) tears down the tunnel when Wi-Fi changes and waits for the old workers to stop before starting another instance.
6. A short power press replaces the screen with a neutral lock frame. The network stays active and there is no PIN. A five-second hold restarts the trial into CrossPoint. In the regular build it requests deep sleep. The app stops the tunnel and Wi-Fi before handing power control to the board, which displays a neutral sleep frame. Hold power for five seconds to wake. The optional sleep timer uses standby and keeps RAM powered.

**Storage risk.** The Wi-Fi password, MicroLink node keys and shared Hub credential are in ordinary NVS. This build adds no at-rest encryption. It checks that all six key blobs have the expected lengths before starting MicroLink because the library can otherwise allow a temporary identity. The configuration web server is disabled. The reader keeps up to four Hub pairings. Removing the card does not unpair it. Lost devices may require rotating the Hub credential for all clients. Conversations are held in RAM only. Use a restricted test tailnet during hardware qualification. Before daily use, plan key protection, revocation and device reset.

## Device settings

With all three apps available, tap the tab at the very top of Home, Library or a reading page. The panel lets you switch apps or adjust the light over your page. In immersive reading, tap the middle third to reveal the header first. Tap **Close**, the current app or the exposed page to dismiss the panel.

Open **Settings** from Home, the sessions list or **•••** in a conversation. Place the sun in the sky. Move up for more light and right for warmer light. The height scale on the left adjusts brightness alone. You can use the same sky over a book from the top tab. Tap **Fine tune** on the glass in the [cutaway](docs/themes-settings.png) for individual scales. Tap **Sky** to go back. The **Reading controls** label beside the glass opens page and input settings.

**Brightness** runs from Off to 100% of the board's frontlight limit. **Warmth** blends the cool and warm LEDs. Tap anywhere on a track to set the level. Minus and plus adjust brightness by one point and warmth by five. Under **Reading controls**, use **Vibration** for key feedback or **Clear screen** to request a full panel refresh.

Choose **Themes** at the top right of Settings. Move the split by tapping anywhere in the preview or using the side keys. The upper half shows Snow Crash and the lower half shows Diamond Age. Both use the same book, paper and Evener snapshot. The preview cannot launch apps. Tap a theme name at the bottom to apply it or **Settings** at the top left to leave the choice alone. The reader remembers one theme for all apps. Snow Crash is the default. The Mac simulators keep your choice until the window closes. Changing themes leaves night mode, frontlight levels and the separate Books and Edition reading styles alone.

Under **Reading controls**, tap the middle of the [miniature reader](docs/reading-controls.png) to choose **Immersive** or **With controls**. Turn the three sample pages with the side keys or outer thirds. The sample has its own position. Immersive mode hides the toolbars in Books and Edition. The Plus remembers this switch under `evener/immersive`. Tap the outer thirds to turn pages. Tap the middle third to show the controls, then choose **Aa → Page** to set side and vertical margins. Slim, Normal and Wide leave 12, 36 and 60 pixels at the top and bottom respectively. Each app keeps its own [page settings](books.md#tune-the-page).

Tap **Night** or **Day** below the sky to recall the corresponding light mix. Both halves show their brightness and warmth. **Night mode** uses light text on a dark background across Home and the apps. Photos, illustrations and QR codes keep their original contrast. The first time you turn it on, brightness drops to one third of your daytime level rounded up, capped at 15%. An unlit screen stays unlit. Warmth starts at 85% or your daytime setting if warmer. Adjust either control while in night mode to save a separate night preference. Switching modes clears the panel and restores that mode’s light levels.

**Reading controls → Full refresh** shows twenty changes. A black sheet marks each scheduled clear. Tap a sheet to choose the nearest interval or tap a number. The Plus defaults to **Auto**, which adapts to the amount of ink erased and the number of partial updates. Choose **1**, **3**, **5**, **10** or **20** to use that many visible app changes per full refresh. Smaller numbers clear ghosting more often. **Off** on the Plus disables scheduled full refreshes. If old text shows through, tap the page number in Books for a manual clear or switch back to **Auto**. A page that stays put never triggers a periodic redraw. Entering Snow Crash Home always clears the panel for its large black areas. Manual clears, startup, mode changes, credential concealment and error recovery can still refresh sooner.

Under **Reading controls → Sleep after**, tap a moon to choose 1, 5, 10 or 30 minutes, or the sun for **Never**. **Sleep** and the timeout use the same standby screen as a short power press. Press power to resume. Wi-Fi stays active and drafts stay in RAM. Recording, sound setup and pending submissions defer the idle timer. The trial still returns to CrossPoint on the next normal reset.

Defaults are 2% brightness, 0% warmth, vibration on and automatic sleep off. The reader stores these four preferences together under `evener/device` in internal NVS. The refresh interval, active mode and night light levels live under `evener/display`. A settings warning indicates a failed load, application or save.

**Network** shows Wi-Fi and Tailscale status, reconnection and network selection. **Evener Hubs** has four sockets. Follow the solid cable to the current Hub. Tap a socket or move with the side keys to preview another destination. A dashed cable and the full address identify your selection. **Switch Hub** changes the saved route only after the write succeeds. Select **Add** to pair another Hub. With all sockets occupied, the current socket still offers pairing to renew an existing credential. A different host can briefly reconnect Tailscale to reserve a peer slot. Switching keeps each Hub's drafts separate. Re-pairing a saved address replaces its credential and clears its in-memory drafts. To remove a pairing, switch to another Hub, select the unwanted socket, tap **Forget…** and confirm with **Forget Hub**. This deletes local access and drops kept drafts for that address. The Hub's shared credential remains valid elsewhere.

## Pair and read

The [Hub pairing contract](https://github.com/prime-radiant-inc/evener/blob/bd14b037e6731015/docs/device-pairing.md) separates Tailscale authorization from Evener authorization. The supported Hub origin is HTTP over the tailnet with a numeric IPv4 address in `100.64.0.0/10` and an optional port. The [device transport](main/wire.cc) requires the WireGuard interface and binds its source address. It has no LAN fallback, MagicDNS or HTTPS mode. The Plus reached the Mac over WireGuard with the Hub configured as MicroLink's priority peer. Relay-only operation remains unverified.

1. In the authenticated Hub's **Settings → Clients → Pair using sound**, select **Tailscale** and enter the Hub's own tailnet IPv4 address and port, for example `http://100.64.1.2:9180`. Choose **Create invitation** and keep it open. Invitations expire after ten minutes.
2. With Tailscale connected, tap **Listen for chirp** on the Plus. If already paired, open **Settings → Evener Hubs → Add** first. Wait for **Listening for 20 seconds**, then click **Play setup sound** in the Hub. Place the reader near the speakers and play the complete sound in private. Tap **Stop listening** to cancel. If reception times out, start listening again and replay the sound.
3. Check the destination and **all four lines** of the independent comparison on both screens. Approve only the exact matching claim on the originating client. The reader authenticates the returned envelope before saving. Cancellation or rejection preserves any prior profile.
4. **Live** fits complete rows to the screen. Session titles and project names can take up to three lines. Snow Crash puts the question above the title when the Hub supplies one. Active work shows the current task or job, with a progress bar when the Hub reports a task count. Tap **Needs you**, **Working**, **Waiting** or **Idle** to narrow the list. Tap **All** to see all four groups again. On **Snow Crash**, the numbers above the filters describe the current batch of loaded sessions across its screens. After filtering, only the active filter has a count. Tap **All** or **Refresh** to request a fresh list. The Hub supplies Needs you directly. For the other filters the reader scans Live pages until it finds the next match or reaches the end. A sparse group can take several requests.

   Tap **By project** to group the current batch by project name and host. Tap a session to open its conversation. Returning keeps your place. **By status** restores the order with decisions first. Neither sort requests another batch. Use **Refresh** for an updated snapshot.
5. Tap **Projects** to browse the project catalog. Each entry shows the host and folder when available. If two entries share a project name, look for the parent folder in the headline. The location stays visible as you switch tabs. The line below the project name shows how many sessions need you, how many are working and the total. Zero activity counts are omitted. Open a project and choose **Current**, **Recent** or **Archived**. Tap **‹ Projects** to return to that catalog page. Tap **Live** to return to all sessions.
6. The **upper side key** pages back and the **lower side key** pages forward in lists and transcripts. In Live and Projects, turns within the current batch of up to twelve records work without a Hub request. In a conversation, **Previous** and **Next** turn pages in the loaded exchange. **Earlier** and **Newer** fetch adjacent messages. Page numbers describe the loaded exchange. The Diamond Age progress line appears only when the full conversation is loaded. The Snow Crash track always represents just the loaded pages. A new conversation opens on the latest exchange. **Latest** returns there after you page back. **Sessions** restores the list you came from. Tap either edge of the transcript to page through it. Tap the center or **•••** for the conversation menu. Remote hosts load one turn at a time. A turn can span several messages or pages.

### The Evener cyberdeck

With **Snow Crash** selected, open **Evener** from Home. **Live** shows the current queue. If you resume a conversation, tap **Sessions** to return to its queue.

- **Patch a queue.** Tap a labeled socket or slide across the sockets to move the cable. The Hub loads that queue. After filtering, an unnumbered socket means the count is unknown. Inside a project the same sockets select **Current**, **Recent** and **Archived**.
- **Scan the loaded batch.** Tap a number or slide the ridged grip beside the numbers. The highlighted strip follows the selected session or project. Tap any strip to open that exact item. If there is only one item it gets the full width. On the A4 the outer edge beyond the grip still controls the assigned light setting.
- **Turn a page.** Swipe up or down on the strips, use the side keys, or tap **Next** or **Previous**. Extra room goes to longer previews without moving any item onto another page.
- **Read the signals.** The same pixel face follows a session into the conversation. A pending question leads its strip. Task progress, agents and jobs appear when the Hub supplies them.
- **Scan a conversation.** Slide horizontally across the bottom keys. The marker moves within the pages already loaded. Tap **Previous** or **Next** for one page. Only **Earlier**, **Newer** and **Latest** or **New reply** request another window.

The A4 and both simulators accept drags. On the Plus use the labeled sockets, numbered stops, strips and page keys. **Settings → Evener Hubs** still handles pairing and switching Hubs.

### Start a session

From **Live**, tap **+ New**. Choose **Recent** for a folder you used before, **Projects** for a specific checkout on a listed host, or **Browse** to walk the folder tree. **Home** starts at the selected host's home directory. Open a folder and tap **Use folder**, even if it has no subfolders. The side keys page through the lists.

You can also open a project and tap **New session** to start from that project. **Change** cycles its checkouts. **Choose** next to **Working directory** opens the folder picker. Changing host or path resets the session model to **Hub default** because availability is specific to the destination.

Under **Session model**, tap **Choose**. The Hub checks model availability for that host and directory. The first lookup can take several seconds. **Cancel** returns to the existing selection. The full list puts recent models first. **Providers** narrows the list without a network request. **Hub default** clears an explicit choice. The model applies to the new session only. Voice transcription still uses the Hub's speech settings.

Hold AI to dictate the first prompt and release to review. The simulator also accepts typed text. Check the host, directory and model, then tap **Start** to create a session and send the prompt. **Retry** uses the same request ID and destination after a lost reply. On the Plus, **Keep draft** retains the prompt for this boot. Choose the same host, path and model again to review it.

The [Markdown renderer](main/markdown.cc) uses pinned [MD4C](vendor/md4c) to lay out headings, lists, quotes, code, emphasis, links, strikethrough and tables. Link labels are underlined. Source Serif 4 supplies regular, bold and italic faces, JetBrains Mono sets code and Schibsted Grotesk labels controls. The board font covers additional glyphs. Code spans use reverse video. Table rows wrap to fit the panel. Images show alternative text. The reader never opens links or fetches images. The draft editor shows the actual outgoing text.

The screen caches the wrapped transcript while the conversation is open. New content changes a footer indicator. Tap **New reply** to load the latest window. An identical packed frame skips the panel transfer. Local page turns use partial refreshes. Repeated Wi-Fi revisions, changes in signal strength, unchanged Hub polls and battery percentage alone do not request a redraw. The battery label updates with the next meaningful screen change. Startup and sensitive transitions such as leaving password entry still use full refreshes.

**Optional card import.** Put the temporary `EVENER-INVITE1:` text in `evener.invite` at the root of a microSD card mounted at startup. Tap **Use card** to import it. The [local helper](tools/invitation.py) can extract an invitation from a screenshot. Treat the screenshot and file as private. The reusable phone sign-in QR is a different format.

The [microphone driver](main/microphone.cc) configures the audio chip over UART1 during Wi-Fi startup. I²S stays closed until a recording or setup listen. For voice, each completed 10 ms DMA block is converted directly into the bounded mono recording while the panel draws Listening. For setup, the [receiver](main/setup_sound.cc) converts the left 16 kHz slot to the decoder's 44.1 kHz stream. Setup sound stays on the reader. **Received** confirms decoding. The comparison and Hub approval still have to succeed.

The [reader](main/reader.cc) requests session identity and status with content and diagnostics disabled. It fetches the newest eight turns plus one lookahead via `thread/turns/list` on the same authenticated AppWire v7 connection. A combined windowed `thread/read` can include more than 900 KiB of diagnostics outside the requested content budget. The reader keeps a 64 KiB page budget, a 32 KiB per-message cap and a 192 KiB frame limit. Only conversation messages are rendered. The active subscription marks new content without replacing the displayed page. The last page stays readable offline. Transcripts remain in RAM.

## Compose a reply on the A4 or Plus

Open a conversation and choose **Reply** on the A4 or **Write** on the Plus. On the Plus you can also choose **Arrange** when reviewing dictation.

- **Type** works like the Wi-Fi keyboard. Touch a character to replace it or use **Insert** to write before it.
- **Words** makes each word a movable piece. **Sentences** gives you numbered strips. Tap a piece to lift it, then tap its destination. Tap it again to let go. On the A4 and in both simulators you can also drag it onto another piece. To move farther, lift it and turn pages with the side keys before placing it.
- Tap the printed passage below the pieces to edit that word or sentence. You can also lift a piece and choose **Before**, **Rewrite** or **Cut**. **Set** applies the revised text. **Undo** can reverse the last four whole-piece changes. Direct typing in the main text clears that history.
- **Review** returns to the outgoing draft. Read it through before choosing **Send**, **Queue** or **Start**. Sentence breaks use punctuation and line breaks, so check abbreviations and unusual spacing in the proof.

The read-only simulators offer **Remix** on a loaded conversation. It copies the beginning of the last message into memory. Try **Blank** for a fresh composition. Closing the scratch copy discards it.

## Dictate on the Plus

1. Use an Evener Hub with native speech support. Under **Settings → Hub → Dictation**, select the local LunaRoute provider and enter `whisper-large-v3` or the exact speech model supported by that provider. Save the selection. The initial setting is **Off**. The Hub resolves provider credentials through **Providers & credentials**. Configuration alone cannot verify the provider's model access or quota.
2. Open a conversation. Hold **AI** and speak. The Plus begins recording as soon as it receives audio. **Listening** appears after the e-ink update. Release to transcribe, or tap **Cancel**. Each take ends at 30 seconds. The Plus sends mono 16 kHz signed PCM16 to `POST /api/speech/transcribe` on the paired Hub over Tailscale. It uses the same port and credential as the session list. No second listener is needed. The Hub suppresses quiet clips and wraps other audio in WAV before sending it to the selected provider. Audio can incur provider charges. Cancel interrupts the reader connection and cannot recall audio already delivered.
3. Review the draft. Hold AI again to append. Tap a whole word to underline it and hold AI to dictate a replacement. Tap the word again to cancel selection. **Undo word** removes the last word. **Earlier** and **Later** move through long drafts. **Keep draft** retains up to eight drafts per Hub for this boot. Open the same session and tap **Review draft** to resume. **Discard** clears it.
4. **Send** or **Queue** submits the reviewed text. The [composer](tools/draft.cc) checks the session instance and available actions. Retry after an unconfirmed send checks the receipt using the original mutation ID. Restarting loses all drafts, pending receipt IDs and recordings.
5. When the Hub or provider is busy, **Retry take** resubmits the one recording retained in RAM and **Drop take** discards that audio. A timeout is ambiguous. The firmware never resends a recording automatically. If the Hub does not advertise dictation, check the setting and connection and tap **Latest** to refresh.

The [companion launcher](tools/reader_voice.py) serves the earlier hardware trial. The desktop simulator retains a separate local speech service for provisional text.

## Run the desktop simulator

From a prepared checkout run `make simulator` on the Mac. The [launcher](tests/disposable.sh) builds a disposable Evener Hub and a fake model provider. Its temporary home, sessions, pairing, reader drafts and Tailscale identities last for one run. Closing the window ends the run. No hardware, personal tailnet, production Hub or real agent session is needed.

### Pair with the real Hub on this Mac

Use `METALIO_ASR=lunaroute make simulator-live` with `LUNAROUTE_API_KEY` available to the launcher for hosted final transcription. Use `make simulator-live` for local speech only. The **LIVE HUB** window uses the Mac's running Hub, its local endpoint record and the address from `tailscale ip -4`. It keeps transport on loopback and checks the invitation against the displayed Tailscale address and port. This mode uses the Mac's existing identity and skips the isolated QR and DERP fixture.

1. In the signed-in Hub, open **Settings → Clients → Pair using sound**. Enter the full HTTP address shown on the simulator, choose **Tailscale** and click **Create invitation**.
2. In **LIVE HUB**, click **Listen on Mac**. Allow microphone access if prompted. Switch back to the Hub and click **Play setup sound** within 20 seconds. Use speakers within earshot of the microphone. If the listener times out, start listening again and replay the sound.
3. Check the destination and compare all four lines before approving **Evener Metalio** in the Hub. The simulator obtains the shared Hub credential only after approval. The speech service uses a separate, temporary credential.
4. Select a real session and hold **F5** or **Hold to talk**. Release, review and edit. **Send** and **Queue** act on that real session. **Start** creates a real session when reviewing a new project prompt. Leave the text in the draft to try dictation without submitting it.

The live launcher never creates or approves invitations. Closing the window drops the pairing held in memory and removes the temporary draft directory. The Hub keeps any submitted messages. Automated simulator input is disabled in live mode.

### Try the disposable flow

1. Click **Approve on this Mac**. The [operator](tests/desktop.py) reads the QR from the actual 684 × 1216 framebuffer in memory. It approves only the matching loopback challenge. A phone cannot reach that Mac-local URL. Two temporary [tsnet nodes](tests/relay/network_test.go) use a local Tailscale test control server and DERP relay. Direct UDP is disabled. The route check requires a DERP ping with no direct endpoint before the simulator can connect to the Hub or speech service.
2. Choose **Use test chirp** to pass the Hub Settings waveform silently through the decoder. **Play chirp and listen** plays the temporary invitation aloud and listens on the default Mac microphone. Use it in private. **Listen on Mac** only listens, for up to 20 seconds. Each run accepts only its own temporary invitation. The [encoder](tests/chirp.mjs) uses Evener's Settings modules and the receiver uses the Playdate client's 44.1 kHz decoder. The operator independently compares the claim and approves a match.
3. Open **Plan the field test**. Try the volume keys, Up/Down arrows or Page Up/Page Down. macOS can consume the volume keys. The same keys fetch adjacent history windows at page boundaries. Returning to the list saves the page and history cursor for the session instance. Page numbers can shift when the Hub's latest window changes.
4. **Write** opens an editable draft. Use left/right, Backspace, Return and Command-V. Return inserts a newline. **Back** keeps the draft for that session. The simulator saves up to 8,000 UTF-8 bytes to its private temporary workspace. These files are unencrypted.
5. Press and hold **F5** (Fn-F5 on some keyboards) or the **Hold to talk** button. Grant microphone access if prompted. Release to review. Escape or focus loss during recording cancels capture. A take ends at 30 seconds. Only a final transcript enters the draft. Silence leaves it unchanged.
6. Click **Send** or **Queue** to submit. The [composer](tools/draft.cc) rechecks the live session instance and capabilities. It sends to an idle session or queues on an active one. It saves the original method, text and mutation ID before dispatch. An uncertain delivery locks editing. **Retry** checks the receipt first and reuses that exact mutation if the Hub has no confirmation.
7. Return to the conversation. AppWire notifications change **Latest** to **New** without moving the page. Tap **New** to read the latest window. Returning to the list refreshes it. Navigation invalidations refresh an open list.

### Speech provider

The [speech companion](tools/dictation.py) runs beside the disposable Hub on the Mac. The SDL client uses the paired credential and sends bounded snapshots of 16 kHz mono PCM16 over the same relay. The companion returns draft text only. It has no turn submission path. It runs local English faster-whisper for previews about every two seconds and, by default, for the final result. The simulator resends the growing recording for each preview. Those transfers exceed the bandwidth of a continuous PCM stream. Audio stays in memory.

For hosted final transcription, provide `LUNAROUTE_API_KEY` in the launching environment and run `METALIO_ASR=lunaroute make simulator`. This sends the entire finished recording as WAV to [LunaRoute audio transcription](https://docs.lunaroute.com/api/audio-transcriptions/) with `whisper-large-v3`. Previews still run locally because the gateway returns a single response per upload. The launcher keeps the key out of the simulator, tsnet and fake agent. The tests never use the hosted endpoint.

### Dependencies and scope

- Use a macOS C++20 toolchain with SDL2 (`sdl2-config`), Go 1.27.1, uv, Node, and the SDK-resolved libsodium and cJSON sources. The first build prepares an isolated Python 3.12 environment. The automated speech fixture also uses macOS `say` and FFmpeg.
- Set `EVENER_SOURCE` and `PLAYDATE_SOURCE` if the Evener and Playdate checkouts are outside `../prime-radiant/evener` and `../prime-radiant/evener-client-playdate`. Install the Evener frontend dependencies for its Vite pairing loader.
- Supply a local faster-whisper model directory via `MODEL`. The default discovers a cached `Systran/faster-whisper-base.en` snapshot. To prepare one if missing, run `uvx --from huggingface-hub hf download Systran/faster-whisper-base.en` before starting the simulator.
- The simulator runs the shared one-bit renderer, controls and Hub client. The disposable desktop transport can only reach the fixture's loopback ports. The simulator uses tsnet on the Mac. Wi-Fi, battery, e-ink refresh and the physical buttons remain simulated. The ESP32-S31 uses MicroLink and its built-in microphone for setup and dictation.

## Build and check without hardware

Use a host C++20 compiler, Make, Python 3.12 and [ESP-IDF v6.1](https://github.com/espressif/esp-idf/tree/fff9895c82d744c7237be8847347bdd1b07c6643) with the ESP32-S31 toolchain. Activate the SDK environment first. Run from this repository's root.

Both hardware builds and the simulator use the [Playdate decoder](https://github.com/prime-radiant-inc/evener-client-playdate/blob/ce0e02089e5fef91630357e77c342f16be90ef8d/src/chirp.c) tested at `ce0e020` with a [local patch](main/chirp-erasure.patch) applied at build time. It uses the existing Hamming parity to recover one missing tone per encoded byte. Both checksums are still required. The Playdate checkout stays unchanged. Keep its checkout at `../prime-radiant/evener-client-playdate` or export an absolute `PLAYDATE_SOURCE` before configuring. The integration test uses Node and Evener's installed frontend dependencies to synthesize the setup sound.

```sh
git submodule update --init --depth 1
export IDF_COMPONENT_MANAGER=1
make firmware
make test hub-test
make integration speech-check live-launcher-check
make simulator-check
METALIO_CHECK=1 make simulator
(cd tests/relay && go test -count=1 .)
esptool --chip esp32s31 image-info build/metalio_agent.bin
python -m esp_idf_size build/metalio_agent.map --format csv
```

The first build requires the registry dependencies in [dependencies.lock](dependencies.lock) or a populated cache. Make generates the font and both power frames. The [board defaults](vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills/firmware-build/assets/plus-app-base/sdkconfig.defaults) and [project defaults](sdkconfig.defaults) are applied when creating a fresh `sdkconfig`. Existing local overrides persist. The SDK prints installation suggestions at the end of a build. Skip those commands.

The optional independent QR check runs after `make test` and produces PNG previews in `build-host/`. All displayed addresses, network names and the login URL are synthetic.

```sh
uv run --with pillow --with zxing-cpp tests/qr.py
uv run --with pillow --with zxing-cpp tests/invitation.py
```

## Plus flash and memory budget

The Home image measured **4,421,312 bytes** in the 6,553,600-byte second app slot, leaving **2,132,288 bytes** for firmware growth. The same configuration at [ce47476](https://github.com/obra/distraction/commit/ce47476293bd815a6ec680512d0fa123e84d21ef) used 6,530,464 bytes. The partition table, CrossPoint recovery slot, settings space and microSD capacity stay the same.

| Embedded data | Original bytes | Packed bytes |
| --- | ---: | ---: |
| Japanese TrueType fallback | 2,204,304 | 1,311,272 |
| Multilingual UI bitmap font | 995,783 | 412,489 |
| 38 reading and interface bitmap faces | 675,223 | 285,155 |
| Lock and sleep screens | 207,936 | 3,278 |
| Grotesk, Literata and Atkinson TrueType files | 100,380 | 58,612 |
| **Total** | **4,183,626** | **2,070,806** |

The [generator](tools/typefaces.py) compresses each asset separately. Consecutive glyph records use byte deltas so repeated metrics compress well. The [decoder](main/packed.cc) uses the same inflater as EPUBs, checks the checksum and lengths, and restores the records in place. All 45 payloads extracted from the measured firmware matched their original bytes. The complete image shrank by 2,109,152 bytes including code, data and alignment.

The tradeoff is PSRAM. At startup the shared fallback font and both power screens take 1,203,719 bytes. Locking and sleeping require no additional decoder allocation. Each bitmap face stays available after first use, up to 675,223 bytes for all 38. Books holds the selected TrueType data for the current layout and expands the 2,204,304-byte Japanese font only when a character needs that fallback. The A4 and X4 still use their directly mapped bitmap fonts.

Run `make packed-check books-check` for decoder, typography and EPUB coverage. After a Home build, measure `build-home/metalio_agent.bin` with `wc -c` and inspect the largest linked objects with `riscv32-esp-elf-nm -S --size-sort -C build-home/metalio_agent.elf`. The ELF contains debugging information, so use the binary length for slot capacity.

## Native dictation and device settings checks

The one-boot image at `bc5f8b5` is 3,120,144 bytes with 52% of its slot free. The regular image is 3,211,728 bytes with 39% free. The [offline bootloader rehearsal](trial/README.md) selected the trial once and returned to CrossPoint. Restoring the staged regions reproduced every byte of the 16 MiB backup.

- The regular and trial host tests passed with address and undefined-behavior sanitizers. The [settings tests](tests/settings.cc) cover frontlight output, idle timers, edits during a save, failure reporting and Hub switching. [Panel tests](tests/test.cc) also check that pairing hides the recording controls, an old Send tap cannot act on a new take, and an unchanged page remains recordable after resubscription.
- The [disposable client test](tests/live.cc) paired from the Hub sound, checked the intended peer before the first claim, read sessions and sent silence to the native endpoint. A second client toggled dictation while the conversation stayed open. The SDL simulator exercised DERP and its separate desktop speech service.
- An isolated instance of [the native Hub](https://github.com/prime-radiant-inc/evener/pull/9233) transcribed a synthetic phrase through LunaRoute. The selected provider and model survived a Hub restart. Turning dictation off removed discovery and returned HTTP 503 for a recording. No session was required.

On the live Mac Hub, the native speech route transcribed a synthetic phrase through LunaRoute with `whisper-large-v3`. The host reader opened all nine Live sessions read-only and loaded all four filters, the project catalog and a project page. The [disposable Hub test](tests/live.cc) started a session with the project's defaults and confirmed replay returned the same session after a lost acknowledgment. A second launch selected a subdirectory and model, then verified the directory, provider and model on the Hub. On the live Mac Hub, a read-only check paged through 73 available models. A cold provider lookup took 8.08 seconds and a cached lookup for the same directory took 4 ms over loopback. These timings exclude the panel and Tailscale. Hardware observations are in the [trial log](trial/README.md).

## Earlier offline baseline

Checks ran on the host and over loopback. The AppWire definitions and pairing and navigation sources were unchanged against upstream `bd14b037e6` for the checked paths. The [synthetic pairing fixture](tests/tailnet.json) comes from the IPv4 longest-credential case in EvenerKit at that upstream revision, with the corresponding EVI1 text added.

| Check | Result |
| --- | --- |
| S31 application at `a149ee9` | 2,922,336 bytes. The image checksum and validation hash passed. |
| Compiled [vendor partition table](vendor/metalio/partitions/16m.csv) | Two 5 MiB application slots. Each has 2,320,544 bytes (2.21 MiB, 44.26%) spare at this image size. The NVS partition is 16 KiB. |
| Linker map | 199,940 bytes of static DIRAM. The 303,804 bytes outside static allocations must also serve runtime allocations, stacks and drivers. Free heap after connection is unknown. |
| Linked executable and configuration | Verified Wi-Fi, SNTP, MicroLink start and stop, interactive authorization, the peer cache write guard, the QR encoder, both power frames, the reader, AppWire transport, libsodium and pairing code. Verified TLS, certificate dates, filtering and empty build-time credentials. |
| [Host tests](tests/test.cc) | AddressSanitizer and UndefinedBehaviorSanitizer passed. Tests use real rendering, font, touch mapping, panel rotation, vendor power-frame decoding and network transition logic with simulated tunnel outcomes. |
| [Hub vectors](tests/hub.cc) | Verified the comparison, authenticated approval, rejected and malformed responses, and saved profile round trip and length checks. |
| [Setup sound](tests/live.cc) | Decoded a two-frame Hub invitation at reduced volume with simulated echo and 16 kHz sampling. Confirmed exact bytes against an independent invitation, ignored the speaker channel and incomplete audio, checked cancellation, then paired through the disposable Hub. Physical capture remains unverified. |
| [Disposable Hub](tests/live.cc) | Verified pairing and saved-profile reuse, both section reads, user and agent messages, continuity between two windows of a ten-turn conversation, restoration of the historical window, retention across simulated link loss, live notification delivery, send, queue and recovery of a missing acknowledgment without duplication. |
| [Simulator](tools/simulator.cc) | Both dummy and macOS window runs exercised QR approval, relay verification, silent chirp decoding, both sections, volume paging, quick key release, dictation, editing, reopening a draft, explicit send and the new-content indicator. |
| [Speech](tests/speech.py) | Verified local partial and final speech, silence and rejection of an invalid credential. Checked LunaRoute request fields, WAV and transcript parsing with an in-memory transport. Tests use synthesized speech and dummy SDL capture. Mac permission prompts, acoustic transfer and the hosted service remain unverified. |
| [QR check](tests/qr.py) | ZXing recovered the exact synthetic login URL from the pairing frame and no codes from Wi-Fi selection, keyboard or connected frames. |

The local SDK identifies itself as `v6.1-dirty`. Its pre-existing tracked change escapes quotes in generated CMake properties. The clean build from regenerated assets and defaults reported upstream private include-path warnings and two deprecated HAL APIs. The application has no dependency on CPYOS or CrossPoint.

The [pinned Plus sources](vendor/metalio) supply the board, font and Wi-Fi worker. The [QR encoder](vendor/qr/c/qrcodegen.c) is Project Nayuki's MIT-licensed C library. [MicroLink 2.3.0](https://components.espressif.com/components/camm2325/microlink/versions/2.3.0/readme) is an independent Tailscale implementation. Its key names and asynchronous peer-cache writes are version-specific. Recheck the identity test and [source-specific flash guard](CMakeLists.txt) before changing versions. Review the [driver and licensing notes](research.md#which-firmware-to-build-on) before distributing binaries.

## What still needs this Plus

The [one-boot trials](trial/README.md) demonstrated automatic rollback, Wi-Fi and Tailscale reconnection, sound pairing, authenticated Hub reads and microphone-to-draft transcription. The client used the saved Hub as the priority peer with a full 16-peer table and no build-time address. Further checks include sound reception across placements and volumes and a relay-only hardware connection. Manual recovery remains untested on hardware. The verified 16 MiB snapshot excludes the microSD and separate panel calibration controller.

**Regular build, after separate installation approval.** Check the panel and power keys first. Try a wrong Wi-Fi password, a valid network, cold boot and a second hotspot. Check the approval QR on the panel and confirm a single persistent node after reboot. Exercise Wi-Fi interruption, expired sign-in and sleep while a tunnel is active. Measure minimum internal heap, largest DMA block, worker stack headroom and battery drain. Verify direct and relayed traffic with a controlled peer before trusting the connection indicator for Hub use.

Check normal human speech, physical key timing and an explicitly intended message in a test conversation. Verify receipt recovery after a network interruption. Hardware drafts are volatile. Camera and LTE are outside this build.
