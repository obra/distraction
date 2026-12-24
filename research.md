# Feasibility brief for the Metalio E-Ink 4 Plus

This early design study records the constraints and experiments behind Distraction. See the [project guide](README.md) for current features and build instructions.

The goal for the 4G and camera Plus is a small ESP-IDF application that boots into the session list, joins Tailscale itself and talks directly to the Hub. The most important experiment is holding the AI key, seeing words appear while speaking, then releasing, reviewing and sending once over a relayed tailnet connection. That exercises the parts most likely to interfere with one another.

The original capacity probe retained Wi-Fi, I²S, WebSocket transport and MicroLink without calling those network functions. It measured **3,261,296 bytes**. The [probe measurements and reproduction notes](measurements.md) describe that comparison. The [firmware measurements](firmware.md#earlier-offline-baseline) cover the dedicated application, which runs the network and Hub client code.

## Proposed interaction

- **Wake** to the last selected conversation or a short list of sessions needing attention. Show the project, session, activity, connection state and the age of cached text. Keep the last readable page stable during reconnect.
- **Read** by turning pages with touch or the bezel keys. Keep the reading position while new replies arrive. Offer a way to see new text and expand long messages. Refresh the changed area for captions and use a full refresh when ghosting warrants it.
- **Speak** by holding the AI key. A recording indicator confirms actual microphone readiness. Show partial text, release to finish, then edit or cancel. A separate Send action names the destination and indicates whether it will start a turn or queue behind active work.
- **Recover** after sleep, network loss or a lost receipt. Preserve the reviewed text and its original destination. Never resume recording or submit an unfinished draft on wake. Replace the last frame with a neutral sleep screen so that code and pairing codes do not remain visible on e-paper.

These are proposed behaviors. The first vertical test uses an existing live session. Starting sessions, acting on pending approvals, and attaching pictures are separate additions. A user should be able to see that a decision is pending even before the handheld supports answering that kind of request.

## Which firmware to build on

| Candidate | Evidence and consequence |
| --- | --- |
| **Standalone ESP-IDF 6.1 on the S31** | Recommended. CloudZao ships a [small Plus project generator][starter], display and touch support, fonts, power management and an optional Wi-Fi backend. It built locally. Use the [full vendor tree][vendor] for hardware sequences missing from the starter. Bring up only the functions Evener needs. |
| Existing CPYOS Evener build | The most complete local reference for the interactions and host tests. It already contains the AppWire, enrollment, microphone, draft and viewfinder code. Its local image has about 273 KiB spare per slot. The [CPYOS license][cpyos] restricts business use, explicitly including commercial development and business operations. Keep CPYOS-specific code out of the new project unless the rights for the intended use are clear. Trace independently authored components separately. |
| CrossPoint Plus | The earlier unmodified local reader left only 90.5 KiB per slot. Keeping the reader would spend flash and internal RAM on books, formats and services outside this brief. The current upstream branch has moved, so this is a comparison with the measured revision only. |
| Stock SD app | The [published ELF API][elf] has managed sockets, preview and single-slot recording. Recording produces a saved WAV. I found no documented live PCM callback, raw preview frame callback or privileged network-interface integration for MicroLink. The host also limits background work. This route does not meet the live-dictation goal using the published API. |

CloudZao's [root license][license] covers its own material. The [starter's driver notes][rights] identify separate EPDiy, waveform and other obligations. Keep source provenance and notices with the implementation and review distribution terms before sharing a firmware image.

## The hardware details that matter

The Plus has an ESP32-S31, 16 MiB flash, 16 MiB PSRAM on this unit, a 4.7-inch ED047TC2 parallel display (684 × 1216 in portrait), FT6336U touch, frontlight and microSD. The [Plus board configuration][board] and [board initialization][boardinit] distinguish it from the 3.97-inch ESP32-S3 model.

| Part | Implementation constraint | First hardware check |
| --- | --- | --- |
| Panel and touch | Reuse the board's power sequencing, panel calibration, orientation and refresh code. The full vendor UI reserves a two-pixel border. Touch must remain responsive during a refresh. | Check orientation and edge taps, release the AI key mid-refresh, and observe partial-refresh ghosting over a long reply. |
| Microphone | The external audio chip supplies the clocks. Wait for its UART mode acknowledgment, then use the S31 as a 16 kHz I²S slave. The [codec][codec] reads stereo slots. Determine the useful channel, scaling and noise level from the actual unit. | From a cold wake, measure readiness time and check a spoken phrase including the first and last words. Check for clipping, silence and capture gaps during display activity. |
| Camera | The [GC2145 DVP driver][camera] captures VGA frames. The camera and panel share hardware resources. Serialize capture and display, release the camera before repainting, and use the last grayscale frame as a viewfinder. Never pulse the shared touch/camera/modem reset for a scan. | Decode both a laptop and a phone QR. Exercise glare, a bad code, timeout, cancel and retry. Confirm the panel and touch still work and no frame was saved. |
| Sleep and power | Stop capture, finish saving the draft, quiesce sockets and release peripheral resources. Follow the [vendor power sequence][power]. A static e-paper picture says little about radio or processor drain. | Measure charge used while connected, dictating, and asleep on battery. Repeatedly wake into a known session on both good and absent Wi-Fi. |

LTE can wait without blocking any Wi-Fi work. Preserve the [shared P1.4 power and P1.2 reset lines][board] now. An audio power reset can drop the modem. Later use the [NT26 board code][modem] and [framed UART Ethernet driver][eth] on UART2 with the ready lines, DHCP and a normal ESP network interface. MicroLink's SIMCom options describe other modems. The vendor's [global profile][guide] hides cellular support. Confirm the actual module revision, supported bands, SIM slot, carrier registration and data service before promising coverage. Then repeat audio, relay and wake tests on LTE. No carrier decision is needed for Wi-Fi.

## Connecting to Evener

I checked Evener's remote main at [b80dad2950][evener] and the [Playdate client at ce0e020][playdate]. This is a source comparison. The deployed Hub's version, reachable origin and live behavior remain to be checked.

1. **Join the tailnet.** Use Wi-Fi and a valid clock for certificate checks. Give this reader its own persistent identity and display its interactive Tailscale authorization QR. Start with the Hub's direct tailnet IPv4 address and port. Verify an authenticated response over that interface before labeling the Hub connected. If the tunnel drops, stop using the socket. Never send the Hub token over an unprotected LAN fallback.
2. **Pair the Hub separately.** The Plus and Mac receive Evener's [ten-minute invitation][pair] by [audio chirp](tests/chirp.mjs) using the [Playdate decoder](https://github.com/prime-radiant-inc/evener-client-playdate/blob/ce0e02089e5fef91630357e77c342f16be90ef8d/src/chirp.c). The same invitation bytes can travel on the card. Verify the destination and independently computed comparison before approval. The November Plus scanner handles the reusable phone sign-in link, which has different trust and expiry properties. Advertise a numeric tailnet IPv4 address that the reader can reach.
3. **Read a bounded conversation.** Open an authenticated WebSocket at `/rpc`, complete `initialize` and `initialized` with [AppWire v7][protocol], then call `evener/navigation/read` with representation 3, resource `section`, and [`live` or `needs_you`][sections]. Use `thread/read` for the selected ref. Try a [turn window][window] with `itemTypes: ["messages"]`, a 64 KiB content budget and a bounded message size. Retain a separate limit for the complete response, including metadata. Page older content, handle omissions explicitly and fetch a fresh snapshot on reconnect.
4. **Send exactly the reviewed draft.** Recheck the session instance and its advertised capabilities. Persist the original Hub, session ref, instance, text, operation and mutation ID before dispatch. Use [`turn/start` or `turn/queue`][turns] as appropriate. A server receipt settles the send. If the reply is lost, ask [`evener/mutation/status`][receipt] for that ID. A missing receipt leaves the result uncertain. Preserve the original ID and method on any valid retry, and never silently retarget a replacement session.

The earlier client polled every five seconds, showed 12 excerpts and accepted a 256 KiB frame. A page count cannot bound an individual tool result or long reply. The [current Hub's window logic][packing] is particularly valuable on this device. Coalesce display updates separately from network reads.

### What native Tailscale entails

[MicroLink][ml] is an independent beta client. The maintainer's published hardware evidence includes ESP32-S3 and ESP-IDF 5.3. The S31 exchanged authenticated Hub traffic in a one-boot trial. The default live peer table holds 16 entries. Prioritize the Hub, restrict the node's [tailnet grants][grants] to the necessary destinations and ports, and verify the Hub stays reachable with the actual peer set. Test fresh login, stored identity after reboot, expired-key reauthorization and removal of the device.

Exercise a direct connection and a [DERP relay][derp] connection separately. A nearby Hub on the same LAN is an insufficient demonstration. Interactive enrollment needs a browser on another device during setup. Routine use should need only the reader, Wi-Fi and the running Hub.

## Live dictation and credentials

Speech becomes an editable draft. Send and Queue are explicit actions. Evener's [voice bridge][voice] already handles spoken conversations with a manager, including interpretation and admission of turns. Using it unchanged could send work before review.

The simulator runs a [dictation service](tools/dictation.py) alongside the disposable Hub. It accepts audio from the paired reader and returns provisional and final text for review. The default uses local English speech recognition. The optional [LunaRoute endpoint](https://docs.lunaroute.com/api/audio-transcriptions/) accepts a complete file, so the simulator keeps previews local and sends only the finished take to LunaRoute. The Plus posts finished audio to the paired Hub at `/api/speech/transcribe`. Choose **Settings → Hub → Dictation** on a build with native speech support, then select a provider and transcription model. The Hub owns that choice and its credentials. See [device settings](firmware.md#device-settings) and [dictation](firmware.md#dictate-on-the-plus).

The tradeoff is measurable. Raw 16 kHz mono PCM16 is **32,000 bytes/s** over the tunnel. Resampling on the host avoids a second provider TLS session on the reader. The previous prototype sent 24 kHz PCM16 directly to OpenAI, **48,000 bytes/s** before Base64 or **64,000 bytes/s** after it, before framing. Direct transcription avoids relaying audio through the tailnet, which may help on a slow DERP path. It needs a safe credential flow. [OpenAI advises keeping long-lived keys off clients][keys]. [Short-lived credentials][temporary] merit a separate interoperability check for this exact WebSocket transcription mode. Do not assume a browser WebRTC example proves that path.

In either design, use a bounded buffer in PSRAM. Indicate audio loss immediately and retain received text for review. A partial transcript must never be silently treated as complete. Avoid writing audio to SD. Camera use can start with pairing only. A later, explicit photo action could preview a JPEG, let the user discard it, then send it as a supported [image input][images] after checking payload size and model support.

**Loss of the device matters.** The November prototype stores an OpenAI credential and Hub token in ordinary NVS and draft text on the removable card. The invitation protocol still delivers a shared Hub credential. Losing the device may require [rotating the Hub token][rotate] for every client as well as removing the tailnet node. Start with an isolated Hub and disposable credentials. Before daily use, choose protected storage for the Wi-Fi and node keys, Hub credential and drafts, check [S31 NVS encryption prerequisites][nvs], and verify that logs, backups and the sleep screen reveal no secrets. A secure provisioning decision must account for recovery before any permanent device changes.

## First experiments and pass criteria

| Order | Experiment | What counts as a pass |
| --- | --- | --- |
| 1 | Establish the recovery path before any installation. | Identify the currently installed firmware, boot and partition layout, security settings and panel calibration. Verify a fresh full-flash backup and preserve the SD contents separately. The prior stock backup is a second recovery point. Agree on the target layout and restoration procedure before writing. |
| 2 | Use a disposable Hub, synthetic long sessions and a scripted provider. | Pair, reject a wrong or expired invitation, browse both sections, read a long response and send to idle and busy sessions. Drop the connection after acceptance. Demonstrate one logical turn, correct recovered receipt and no accidental dispatch to a replacement instance. |
| 3 | Bring up the screen, input and Wi-Fi, then native Tailscale and one authenticated Hub read on the Plus. | On home Wi-Fi and a separate hotspot, record time to first usable page. Verify direct and relay paths, reconnect after sleep and a clean error when the Hub is unavailable. A successful ping alone is insufficient. |
| 4 | Run the microphone locally first, then stream to a test receiver while reading the Hub over Tailscale. | Check sample counts, clipping, buffer depth, missed key releases and gaps during panel updates. Repeat a 60-second utterance while the reply changes. Compare direct and relay performance. |
| 5 | Run the whole user interaction. | See words before release, edit one word and explicitly send. Confirm exactly that text on the selected Hub session and read the response. Repeat after interrupting Wi-Fi mid-utterance and after acceptance. An unsent draft must survive sleep. |
| 6 | Validate QR setup, recovery and power on battery. | Pair from a phone and laptop, wake repeatedly, cancel during capture and rejoin after radio loss. Look for memory loss across cycles. Measure awake, dictating and standby drain before setting a battery-life target. |

The key runtime measurements are minimum free **internal** heap, largest available internal and DMA-capable blocks, PSRAM, stack high-water marks, socket use, audio overruns, time to first caption and time to final text. Capture them at boot, association, tunnel login, relay setup, Hub read, microphone start, display refresh, draft commit and wake. Stock MicroLink's [four worker stacks][stacks] alone request **42 KiB** before queues, control blocks and TLS. The old port moved several stacks to PSRAM. Review [S31 flash and external RAM restrictions][ram] before carrying that approach forward.

The standalone demo checks a [specific boot layout][boot]. The installed CrossPoint firmware uses a different two-slot layout. The [one-boot trial](trial/README.md) preserves that map and leaves app1 pending so [ESP-IDF rollback][ota] selects CrossPoint on the next normal reset. The selector and recovery paths have been exercised offline using the bootloader from the verified backup.

**A new trial needs a separate go-ahead.** Capture the live state after rollback and preserve the microSD separately before a hardware trial. Display, Wi-Fi, Tailscale and sound pairing can all run with the card removed. Testing Hub reads needs a temporary invitation, a browser to approve a test node and a Hub reachable on that tailnet. LTE and photo attachments can wait.

## Evidence and source map

The [measurements](measurements.md) distinguish prior hardware observations, current builds and host tests. Evener and Playdate links require repository access.

[starter]: https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/tools/firmware-pocket-skill/metalio-plus-firmware/skills/firmware-build/scripts/create_plus_project.py
[vendor]: https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/README.md
[cpyos]: https://github.com/Yana-Hangabina/cpyos/blob/c2ed6df8757f5386a8c78469c1b03b5d345a3506/LICENSE#L31-L91
[elf]: https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/tools/elf_app/README.md
[license]: https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/LICENSE
[rights]: https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/tools/firmware-pocket-skill/metalio-plus-firmware/skills/license-compliance/licenses/driver-origin.md
[board]: https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/main/boards/metalio-e-ink4-plus/config.h#L41-L131
[boardinit]: https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/main/boards/metalio-e-ink4-plus/metalio_e_ink4_plus_board.cc#L66-L152
[codec]: https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/main/boards/common/audio/bluetooth/bt_audio_codec.cc#L80-L222
[camera]: https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/main/boards/common/camera/dvp/dvp_camera.cc
[power]: https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/main/sysmgmt/power/policy/README.en.md
[modem]: https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/main/boards/common/board/nt26_board.cc
[eth]: https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/main/boards/common/board/uart_eth_modem.cc#L815-L884
[guide]: https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/docs/device-guide.md#L99-L118
[evener]: https://github.com/prime-radiant-inc/evener/blob/b80dad2950de582fc20c19ec1dc2518ca03809f2/docs/appwire-protocol.md
[playdate]: https://github.com/prime-radiant-inc/evener-client-playdate/blob/ce0e02089e5fef91630357e77c342f16be90ef8d/README.md
[pair]: https://github.com/prime-radiant-inc/evener/blob/b80dad2950de582fc20c19ec1dc2518ca03809f2/docs/device-pairing.md
[paircode]: https://github.com/prime-radiant-inc/evener-client-playdate/blob/ce0e02089e5fef91630357e77c342f16be90ef8d/src/pairing_protocol.c
[vectors]: https://github.com/prime-radiant-inc/evener/blob/b80dad2950de582fc20c19ec1dc2518ca03809f2/cmd/evener-hub/device_pairing_vectors_test.go
[protocol]: https://github.com/prime-radiant-inc/evener/blob/b80dad2950de582fc20c19ec1dc2518ca03809f2/appwire/types_protocol.go#L29-L103
[sections]: https://github.com/prime-radiant-inc/evener/blob/b80dad2950de582fc20c19ec1dc2518ca03809f2/cmd/evener-hub/app_navigation.go#L55-L82
[window]: https://github.com/prime-radiant-inc/evener/blob/b80dad2950de582fc20c19ec1dc2518ca03809f2/appwire/types_turn.go#L787-L811
[turns]: https://github.com/prime-radiant-inc/evener/blob/b80dad2950de582fc20c19ec1dc2518ca03809f2/appwire/types_turn.go#L1123-L1193
[receipt]: https://github.com/prime-radiant-inc/evener/blob/b80dad2950de582fc20c19ec1dc2518ca03809f2/appwire/types_turn.go#L1204-L1241
[packing]: https://github.com/prime-radiant-inc/evener/blob/b80dad2950de582fc20c19ec1dc2518ca03809f2/cmd/evener-hub/app_item_page_fit.go#L1095-L1144
[ml]: https://github.com/CamM2325/microlink#status-and-limitations
[grants]: https://tailscale.com/docs/features/access-control/grants
[derp]: https://tailscale.com/docs/reference/connection-types
[voice]: https://github.com/prime-radiant-inc/evener/blob/b80dad2950de582fc20c19ec1dc2518ca03809f2/docs/product/voice.md
[stt]: https://developers.openai.com/api/docs/guides/realtime-transcription
[keys]: https://help.openai.com/en/articles/5112595-best-practices-for-api-key-safety
[temporary]: https://developers.openai.com/api/reference/resources/realtime/subresources/client_secrets/methods/create
[images]: https://github.com/prime-radiant-inc/evener/blob/b80dad2950de582fc20c19ec1dc2518ca03809f2/appwire/types_turn.go#L421-L432
[rotate]: https://github.com/prime-radiant-inc/evener/blob/b80dad2950de582fc20c19ec1dc2518ca03809f2/docs/evener-hub.md#rotate-a-leaked-token-or-revoke-a-lost-device
[nvs]: https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32s31/api-reference/storage/nvs_encryption.html
[stacks]: https://github.com/CamM2325/microlink/blob/ebfd26ac770422f84492756efc298a11363d0f30/components/microlink/include/microlink_internal.h#L65-L80
[ram]: https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32s31/api-guides/external-ram.html
[boot]: https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/tools/firmware-pocket-skill/metalio-plus-firmware/skills/pocket-integration/assets/pocket-standard/pocket_boot_layout.h#L27-L45
[ota]: https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32s31/api-reference/system/ota.html
