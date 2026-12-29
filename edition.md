# Home and Edition on the Plus

**Server requirement.** Batched section sync, the illustrated newspaper and integration tests use [Edition `1b8d6ba`](https://github.com/obra/edition/tree/1b8d6baf90ba9bdc468bb191c98d31414a6fbf19) or a later build with the same [reader API](https://github.com/obra/edition/blob/1b8d6baf90ba9bdc468bb191c98d31414a6fbf19/docs/offline-reader.md) and [Google Reader adapter](https://github.com/obra/edition/blob/1b8d6baf90ba9bdc468bb191c98d31414a6fbf19/docs/google-reader.md). Check the commit in `edition version`. The version number alone does not identify the reader changes. You can build Distraction without configuring an Edition server.

## Reading

Open **Edition** from Home. On first use tap **Get sign-in code**. On a phone with Tailscale connected, scan the QR, check the Edition site, compare the code, then approve **Metalio Plus**. Use **Cancel** on the reader to stop waiting. Revoke unwanted tokens in Edition.

When you restart the Plus with a paired, saved paper, the lead is the first screen. Use the side keys to read the lead and section briefs right away. Tap a brief to browse its saved stories while the catalog opens and Wi-Fi and Tailscale connect. After the first sync on this build, you can also follow saved articles and citations during startup. Missing downloads, the feed lists and changes to read or saved state wait for the full catalog. Tap **< Home** for Books, Evener and Settings. With Sync off or no usable saved lead, the reader starts at Home.

To glance at the paper over another app, open the front page once in Diamond Age. Tap the top tab and **Peek** beside Edition. Tap a section at the right or use the side keys to change the preview. Tap the brief to open its story list or the exposed page to return to your place. The preview shows as much as fits. **Sections** has the complete text and a ribbon beside each index entry on your current page.

Turn the page with the side keys. **Paper** starts with the dated lead, then flows into **Sections**. The front page shows every brief in full. Part numbers show where a long brief continues onto the next page. Tap **Index** to jump directly to a section. The index opens on the page containing your current brief. **‹ Sections** closes it without moving your place. Page back from the first section to return to the end of the lead. Tap **•••** to jump to Sections, switch views or check Sync.

- With **Diamond Age**, tap the section count beside the date on the first page to open Sections. A short lead can leave room for up to three direct links into section story lists. Immersive reading reserves the whole page for the article.
- Tap the text or story count on any page of a section brief to open its story list. Tap a headline or choose **Full view** to start reading. If the section fails to load, tap **Retry stories** on that brief. A section without a story list shows **Brief sources** when Sync is enabled and the brief cites articles. Otherwise it says **Brief only**.
- In a story, the forward key turns pages and opens the next story after the last page. Page back from the start of a story to return to the last page of the preceding story. Crossing a section batch boundary may require a connection. Standalone posts appear alongside written overviews. **‹ Story list** returns to the headlines and excerpts. A vertical line beside a headline shows which story **Full view** will open. If you page away from it, Full view starts at the top of the visible list. **‹ Sections** returns to the page of briefs you came from.
- Sync downloads lead pictures for full stories and posts. A picture is optional, so you can read the text while pictures download. Turn to a different story and back to see a newly downloaded image.
- **••• → Featured stories** groups the paper’s selection of recent written overviews by section. The first story on each page gets a larger headline. Short pieces take less room. The list fits whole stories on the page, then uses spare lines for a longer lead excerpt. Each row opens its story, including when you tap the outlet names. A story can appear in multiple section streams.
- Follow an underlined citation and tap **‹ Story** to return to your passage. Look for the matching citation number in **••• → Sources**. If you open an article there, tap **‹ Sources** to return to the same list page, then **‹ Story** to resume reading. **••• → Mark read** marks just that source and returns to where you opened it.
- **••• → Inbox** combines feeds, newest first. Use **•••** to switch to Feeds, Saved or the paper. Use **Unread** or **All** above the articles to filter the Inbox, a single feed or Saved. An underline shows your choice. **Feeds** lists subscriptions with unread counts, grouped by category within unread and caught-up feeds. **Next unread feed** advances to another subscription. From an article, go back to the feed, then tap **‹ Feeds** to return to its directory page.
- Inbox, individual feeds and Saved fit as many complete headlines as there is room for. Each headline can use up to three lines. The numbers at the bottom show the visible articles. For example, **7–12** means the screen starts at article seven and ends at article twelve. Tap anywhere on a row to open it. A grouped story opens its sources. The side buttons turn pages of lists and articles. Article text comes from Edition’s extraction when available, then the feed body.
- Choose **••• → Save** to add an article to **Saved** or **••• → Unsave** to remove it. **••• → Read & next** marks just the displayed article read and advances. Opening, paging and going back leave read status alone.
- **Home** keeps your open article during the current boot. Return to **Evener** for sessions and dictation.

![Full section briefs and a ranked stream of stories and posts](docs/topics.png)

![The story list and the full story with a cached lead illustration](docs/story-view.png)

The unread count comes from Edition at the last paper download. Within a section, **1-4 of 50+** means that this batch has 50 entries and Edition has more. **More online** marks the end of the local selection. See [how syncing works](edition-offline.md#card-and-scheduling) for the cache limits.

## Make the paper yours

For a quick size or line spacing adjustment, tap **Aa** and then the handle above the controls. On the A4 and in both simulators you can also pull up from near the bottom center of the page. The [reading drawer](books.md#tune-the-page) works the same way in both apps. Tap the passage to resume reading.

For a full page of text, enable **Settings → Reading controls → Immersive reading** on either reader. On the lead, an article or a story, tap the left or right third to turn pages. Tap the middle third to show the controls, then choose **Aa → Page**. In either simulator and on the A4, tap **Margins** to drag the edges of the sample or drag its text vertically to set the line spacing. On either device choose a [page shape](docs/margins.png) in one step, or choose **Slim**, **Normal** or **Wide** separately for **Left/right** and **Top/bottom**. Turn the page or tap the middle of the text to hide the controls. Section lists retain their navigation.

Tap **Aa** while reading the paper, a story or a source. Try **Compact**, **Classic** or **Open** on the passage you have open. Each preset keeps your chosen face. **Type** puts the same four faces in the same places as [Books](books.md#tune-the-page). Choose from Source Serif, Grotesk, Literata and Atkinson Hyperlegible Next, five sizes, two ink weights and three line spacings. On the Plus, tap **Direct gray** to smooth the edges of story text. The preview shows the current passage. Tap **Done** to return to it. Edition remembers the setting independently of Books. **Page** sets margins, left or justified alignment, paragraph spacing and first-line indent.

![A passage previewed in Literata and Atkinson in Edition](docs/edition-faces.png)

*The sample keeps the current passage in view as the text reflows.*

Tap **Done** to keep reading. The page number can change with the new line breaks. The reader keeps the start of your previous page in view, preserves in-text links and leaves read state alone. Edition saves its own settings in internal flash independently of Books. Menus and story lists keep their compact layout.

## Sync

Insert a microSD card before boot. Choose **••• → Sync** from a reading page or feed list. Pick a storage limit. The upper-left arrow returns to reading. The latest paper arrives first. Articles arrive in batches while you read. The Plus checks for updates when it reconnects and every 15 minutes while awake. Use **Sync now** for an extra check.

The paper and downloaded sources are available without a network. Tap **Sync** to check the post count, storage use and queued reads. Reconnecting sends read decisions to Edition and preserves newer unread choices made elsewhere. **Save** and **Unsave** require a connection. The removable card contains unencrypted text. See [Edition sync](edition-offline.md) for the server version, selection limits and reconciliation rules.

## Building and testing

The tested CrossPoint layout has two firmware slots. CrossPoint remains in app0. Evener, Edition and [Books](books.md) share app1, the panel, keys and sleep controls. Evener and Edition share a radio worker. Books has its own worker. Home selects built-in screens without rebooting. Adding an app requires rebuilding firmware. The firmware does not load separate executables.

In the [trial build environment](trial/README.md#prepare-and-rehearse-offline), resolve an Edition peer that serves the API on port 8080 and the browser approval page through Tailscale Serve on HTTPS. The build machine needs Tailscale access. Set `EDITION_NODE` to the exact Tailscale host name of your server. This configure option persists in this build directory. Set it to an empty string to omit Edition.

```sh
make assets
python3 -B tools/edition_peer.py "$EDITION_NODE" --relay
# Select that CONFIG_ML_DERP_REGION in the trial sdkconfig.
cmake -S . -B build-trial -G Ninja -DSDKCONFIG="$PWD/build-trial/sdkconfig" \
    -DEVENER_TRIAL=ON -DEVENER_SOUND_TRIAL=OFF -DEDITION_NODE="$EDITION_NODE"
cmake --build build-trial --target app partition-table
python3 -B tests/trial.py "$BACKUP"
```

The node name must match exactly one Tailscale peer. The image contains its private address and DNS name. Rebuild if the node changes. API sockets bind to WireGuard. The device code never appears on the panel. The QR uses the pinned HTTPS hostname and short user code. Edition has a separate access record in unencrypted internal NVS shared with CrossPoint. The token is scoped locally to the selected server address. No Edition requests go through the Evener Hub.

To reproduce the integration tests, start in Distraction with the ESP-IDF environment and Playdate path from the [build instructions](README.md#build-the-firmware). Configure the project once so the component manager fetches libsodium and cJSON. Use a C++20 compiler and the Go toolchain from [Edition’s go.mod](https://github.com/obra/edition/blob/1b8d6baf90ba9bdc468bb191c98d31414a6fbf19/go.mod). The overlay starts a disposable Go test server on loopback. The tests drive the real C++ screens, use a temporary owner and verify the resulting server state. No production credentials or live feeds are needed.

```sh
make assets
cmake -S . -B build -G Ninja
git clone https://github.com/obra/edition.git ../edition-reader
git -C ../edition-reader checkout --detach 1b8d6baf90ba9bdc468bb191c98d31414a6fbf19
make edition-check archive-check offline-check EDITION_SOURCE=../edition-reader
make test
build-host/voice/bin/python -B tests/qr.py
```

Keep firmware and full backups private. Use the [dual-slot procedure](trial/README.md) and preserve the first boot record and app0. A normal upload can overwrite the fallback.

## Local verification on 24 December 2026 UTC

The Plus reader at `0c24a6e` passed live and offline integration with Edition `8c81fcd`. The live path also passed against `a67fefd`. These runs used disposable loopback databases. The Google Reader adapter completed two-way read and star sync in an isolated NetNewsWire 7.4.1 iOS simulator. See Edition’s `docs/google-reader.md` for that client’s setup and protocol subset.

The ESP32-S31 Home image `home-0c24a6e` measured 5,960,688 bytes, leaving 592,912 bytes in app1. The offline RV32 exercise verified selection, rollback, manual recovery, rejected images and exact restoration of the 16 MiB fixture.

The newspaper build `0c640a9` passed the renderer, network, privacy, card and integration suites with Edition `877e6a4`. The fixture covers the written lead, multiple pages of topic briefs, a two-source overview, tap and side-key paging, sign-in and article read state. The panel can open topics and stories without calling the network worker. A rendered fixture demonstrates layout, not a measurement of physical tap latency.

## Physical verification on 24 December 2026 UTC

### Incremental sync and newspaper

The test used the paired Plus, its existing 64 MiB setting and a live Edition library. The timestamps below are from the Mac’s filtered serial log, rounded to whole seconds.

| Build and event | Measured result |
| --- | --- |
| `fc3fe30` with 5 local articles | 365 seconds from Tailscale online to the first additional checkpoint |
| `b160102` with 69 local articles | 19 seconds to 80 posts, 84 seconds to 251 and 269 seconds to 505 |
| `b160102` after 307 seconds | 578 posts with nonempty text, a net gain of 509 |
| `b160102` after restart | 578 posts mounted 21 seconds after Home appeared |
| `0c640a9` after installation | 1,127 posts mounted 3 seconds after Home appeared. The 35-section paper was saved 14 seconds after Tailscale came online. The next article checkpoint was at 29 seconds. |
| `0c640a9` after restart | 35 sections and 1,178 posts restored in 3 seconds from Home, before Wi-Fi associated. 1,173 bodies were nonempty and no reads were queued. |

The last run restored the paper at 02:38:22 UTC. Tailscale connected at 02:39:01. The reader saved a fresh copy of the paper eight seconds later and committed 1,181 posts at 02:39:17 without a manual sync. The published edition was dated 23 December and covered 154 articles. A read-only reconstruction of the server’s response budget yielded one lead, 13 topic briefs and 21 story overviews. The set of recent stories can change between requests. The counts above include only indexed posts with a file of the recorded length. Text integrity is checked on open. These runs used different starting counts and live network conditions. They measure checkpoints and startup, not every tap or a full-library download.

### Read reconciliation

Edition `8c81fcd` ran on the existing data volume after two database backups and a migration rehearsal on a restored copy. The migrated library passed a foreign-key check. The Plus reused its existing pairing and selected a 64 MiB card limit.

The one-boot check fetched five posts, stopped Tailscale and the Wi-Fi driver, reopened the card cache and displayed an article. Edition still reported unread at revision zero. **Read & next** wrote one pending decision. The card was reopened and the same decision was present. The driver dropped its reconnect target during suspension, so resuming the driver alone left the article pending. The corrected diagnostic requests that network explicitly. It passed compilation and the bootloader exercise. The live test continued across a restart into daily Home.

At 01:46:47 UTC, `home-fc3fe30` mounted all five posts with one queued read before Wi-Fi associated. At 01:47:17 Tailscale came online and the paired Hub reported navigation and speech readiness. At 01:47:20 the reader reported one submitted, one applied and zero waiting after saving the acknowledgement. An independent query confirmed the read at revision one. A conditional update restored only that article to unread after checking for concurrent changes. A fresh query confirmed revision two, no read time and the original save flag.

The initial download made five posts available about 18 seconds after the tunnel connected. On the daily boot, the first additional article reached a card checkpoint at 01:53:22, six minutes after replay. That build checked metadata across its whole candidate window before the next round of text downloads. At 01:54:17 the card held 53 posts. Another normal boot mounted 53 posts with no pending reads before Wi-Fi associated. These timings measure this library and connection. The full 64 MiB cache was not timed.

## Verification on 23 December 2026

The Plus ran Home build `b803f97` after selecting **Open Evener** in CrossPoint `4671f10`. A full 16 MiB comparison before restart matched the fresh backup with only the app1 sector range changed. The reader restored Wi-Fi and Tailscale. The first sign-in request preceded tunnel readiness. The next request timed out with no WireGuard handshake or data at the Edition peer even though the interface was up.

An inbound Tailscale probe let the Plus receive a real device code and display its QR. After approval the panel reported five inbox items. On a subsequent cold start with per-destination handshakes, the Hub loaded six sessions but the Edition peer saw zero bytes. MicroLink connects to a single DERP region. Its default differed from the Edition host’s region. Use the region reported by the peer lookup above and recheck it if the host moves. Direct UDP can still carry the other connections.

On the same Plus with the matching region, build `9295870` reached both services from cold start without an inbound probe. The Edition host confirmed a handshake 0.31 seconds after the reader requested the relay. The Plus restored its own credential, displayed five headlines and an article, returned to the list, loaded Feeds and returned Home. The test exercised real requests through the normal controls without saving or marking anything read. The first directory load took about 15 seconds. Subsequent directory navigation uses the in-memory list until explicit refresh. Hub navigation and speech availability were also confirmed.

On build `f7d2892` the same physical test followed the book test. The Plus reported five real headlines, a full article, the directory and Home. The directory took about 15 seconds to appear on the first request. Automatic taps were disabled for the persistent build.

The isolated API tests passed on Edition `v2026.12.07` and `v2026.12.19`. They exercise a temporary token, Saved, filtering, reading individual sources, multi-page text and resuming through Home. No live article state was changed by these tests.
