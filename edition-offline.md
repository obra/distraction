# Edition sync on the Plus

The Plus uses Edition’s Google Reader adapter for subscriptions and item IDs. The same device credential works with the native endpoints for the newspaper, resumable text, library identity and conditional reads. See [Edition’s sync protocol](https://github.com/obra/edition/blob/1b8d6baf90ba9bdc468bb191c98d31414a6fbf19/docs/offline-reader.md), [Google Reader API](https://github.com/obra/edition/blob/1b8d6baf90ba9bdc468bb191c98d31414a6fbf19/docs/google-reader.md) and [tested server checkout](edition.md#building-and-testing).

## On the Plus

1. Insert a microSD card before boot, pair with Edition and choose **••• → Sync** while reading.
2. Select 16, 32, 64, 128 or 256 MiB. Leave the Plus awake to sync. The paper, its sections and their lead pictures come first.
3. Choose **Done** to read. The side buttons move from the lead into **Sections** and back. Tap the brief or its story count to open the list. Choose **Full view** to read in sequence. **••• → Stories** opens the paper’s selection of overviews. Follow an underlined citation or open **••• → Sources** and choose an original.
4. Use **••• → Mark read** to finish a source within a story or **••• → Read & next** to advance through a list. Opening, paging and going back leave the read state alone. An open article holds its position through reconnect.
5. **Sync** shows usage, available posts, queued reads, the last successful sync and **Sync now**. Finish syncing outstanding reads before changing credentials or removing the card.

## How downloads make progress

The reader gets one page of IDs at a time and asks Edition for up to 16 articles per request. It includes each cached version so unchanged text stays on the card. The reply carries current metadata and as many complete, missing short bodies as fit within 64 KiB of decoded JSON. The devices negotiate HTTP deflate compression, with a bounded inflater on the Plus. The reader commits batches to the card as it goes. An interrupted pass rediscovers IDs and reuses completed articles.

Sync saves the paper first and starts with a lead picture for each ranked page. It interleaves the remaining pictures with missing newspaper sources and feed downloads. After the newspaper, the reader follows unread, starred and recent ID streams, one page of up to 128 IDs at a time. When an eligible item cannot fit, it finishes the page and moves on to the next stream. A full unread page cannot hide the next page of saved articles. The reader also rechecks cached articles missed by the streams. Long sources and text that did not fit inline use resumable downloads.

**Read & next** takes priority between requests once the server identity is verified. The reader resumes the interrupted scan from its current position. **Sync** shows progress at milestones so each reply does not cause an e-ink refresh. The total includes feed items that supply a title without body text.

## Why use two APIs?

We tested the service queries from [2026.12.07](https://github.com/obra/edition/tree/a67fefd571c040ec7777688d41bfccc2a94da6ae) and [2026.12.19](https://github.com/obra/edition/tree/d62c9488f7bdffc863079c4c12e89c1ea4d6a01d) on synthetic databases with eight and nine migrations respectively. Both reproduced the cases below.

The [browser client](https://github.com/obra/edition/blob/d62c9488f7bdffc863079c4c12e89c1ea4d6a01d/web/src/lib/syncEngine.ts#L219-L265) has an offline queue. The Plus has a [768 KiB response limit](main/wire.cc) and holds a parsed response in memory. The following cases were reproduced using Edition's SQLite migrations and service queries in memory.

| Synthetic case | Result | Consequence |
| --- | --- | --- |
| Snapshot limit 1, 50 saved posts with 16 KiB of text each | 51 posts, 816 KiB of text before JSON overhead | [Saved and grouped articles bypass the recent-post limit](https://github.com/obra/edition/blob/d62c9488f7bdffc863079c4c12e89c1ea4d6a01d/internal/service/sync.go#L365-L390). A lower limit cannot bound the response. |
| 701 eligible changes older than the five-second overlap | The 600-row delta left 101 out of the next poll | [The delta query](https://github.com/obra/edition/blob/d62c9488f7bdffc863079c4c12e89c1ea4d6a01d/internal/service/sync.go#L406-L443) has no continuation through a truncated result. |
| Read succeeded, reply lost, phone marked unread, Plus retried | [SetArticleRead](https://github.com/obra/edition/blob/d62c9488f7bdffc863079c4c12e89c1ea4d6a01d/internal/service/mutations.go#L28-L53) replaced that newer choice | A timestamp on the Plus cannot resolve this race. |

The live Plus check also showed why offline browsing must remain responsive. On `8254037` the inbox displayed five rows after roughly 14.5 seconds and an article opened. The directory then reached the 20-second request deadline and showed an error. The failure location within the request is unresolved. The reader and the server had matching relay regions. The Mac could reach the service directly. These observations do not distinguish server work from network delay.

## Server contract

[The sync worker](main/edition_sync.cc) uses the existing Edition pairing. Standard Google Reader edits apply in arrival order. A disconnected Plus submits its read decisions through the conditional API. The service checks the revision at the time of the update so a later **Mark unread** in Edition or NetNewsWire wins.

| Request | Use on the Plus |
| --- | --- |
| `GET /api/greader.php/reader/api/0/subscription/list` | Retrieve active subscriptions and folder labels. |
| `GET /api/greader.php/reader/api/0/stream/items/ids` | Follow continuation tokens for unread, starred and recent IDs. |
| `GET /api/offline/paper` | Fetch the latest dated paper and verify the library identity and generation before sending pending reads. |
| `POST /api/offline/topics` | Refresh first pages in paper order. Send cached versions, process the returned prefix and continue with the remaining sections. |
| `GET /api/offline/topics/{id}` | Fetch the web’s ranked unread items with ordered sources. Use the returned cursor to continue online. |
| `GET /api/offline/images/{id}?version=…` | Download a versioned, downsized lead picture during sync. |
| `GET /api/offline/articles/{id}` | Send the content version and UTF-8 byte offset. Resume at the returned offset. Each chunk has at most 10 KiB of text. Revalidate on a version conflict. |
| `POST /api/offline/revalidate` | Send up to 16 IDs with matching `known_versions` entries. An empty version requests missing text. Validate identity, status, byte length and metadata. Retire missing stories only on an authoritative response. |
| `POST /api/offline/read` | Send up to 16 explicit decisions with their original read revisions. Keep later unread choices intact. |

Native offline responses fit in 64 KiB except when the Plus requests a larger section batch. The subscription list must fit the reader’s 768 KiB transport limit. A new database has its own generation. After restoring a database snapshot, an operator must rotate the generation as described in Edition’s wire reference before clients reconnect.

## Reconciliation rules

Keep a durable record per explicit action, including library identity, generation, article ID and the revision seen by the reader. Leave the original revision intact on retries. Never update a whole cluster for a one-source action. The server must check the revision at write time even after a successful revalidation.

| Server state when the reader reconnects | Reader behavior |
| --- | --- |
| Read or marked unread elsewhere, no local action | Adopt the server state in every view and recompute counts. |
| Local read, unchanged server revision | Submit the conditional read. Retire it only after confirmation. |
| Already read on both devices | Acknowledge without changing the original read time. |
| Newer server unread, including a cluster action | Preserve unread. Explain the conflict and allow a fresh explicit read. |
| Read reply lost or connection dropped | Keep the action and retry with the same revision. |
| Deleted or pruned | Drop the stale action and cached article after an authoritative missing response. |
| Unsubscribed | Refresh membership and retain saved material according to Edition's rules. |
| Pairing revoked or different library or generation | Stop replay and isolate the old cache. Require explicit recovery before disposing of pending work. |

## Card and scheduling

[The card store](main/archive.cc) keeps each pairing in two neighboring directories under `/sdcard/.edition/`. The token and selected quota stay in internal settings. The removable card stores unencrypted text and pictures. Two authenticated generations each of the paper, topic pages, index and read journal protect the most recent complete copy against a torn write. An incomplete text download is hidden until its declared size and version match. Changing the pairing isolates both directories, including any unsent decisions.

At startup the Plus verifies the paired catalog root and the saved paper, including the library and generation, before displaying the lead. This read-only step skips the article buckets and catalog pages. After the first frame, the catalog task prepares the first active section and a downloaded article, including a cited source in a cluster, without moving the reading position. It serves taps between directory batches and catalog pages while the network connects. It hands the catalog to the sync worker without replacing a page in use. Select **••• → Paper** to switch to a newer issue after sync.

At a sync checkpoint, the authenticated root includes compact post IDs and read flags next to each page serial when they fit. These let the reader open a single catalog page and verify the requested article and its body. The pending read journal also applies to section lists. A missing lookup, uncached article or network continuation stays queued for the full worker. Only the full worker can sync or change read and saved state. The compact entries are optional and never reduce the catalog's article capacity.

The directory named by the pairing hash holds the original flat article files. Its sibling with the `-sync` suffix holds the catalog, 16 buckets for new bodies, the journal, paper, section pages, pictures and partial download. FatFs starts at the beginning of a directory for every path lookup. Keeping the active files together avoids scanning past thousands of long filenames for each catalog page.

On upgrade, keep the card inserted and the device powered. Edition checks for name collisions before moving its files and directories on the same card. It checks each destination and authenticates the catalog and read journal when opening them. A restart between moves resumes with the remaining names. A conflicting copy stops the mount. Back up both directories together. Firmware expecting the previous layout cannot open the moved catalog.

The quota applies to the current pairing. It reserves space for both copies, a temporary download and directory entries. Body sizes round up to filesystem allocation units. The usage display counts allocated file space. Reducing the limit removes older read posts first and protects unconfirmed reads. A lower setting can fail if those protected files leave too little space. Old pairing directories remain on the card.

The quota replaces the 3,072-post ceiling. The old index rewrote every title and source at each checkpoint. The [Plus card benchmark](trial/card-benchmark.md) informed the choice of a paged catalog. Each catalog page holds up to 64 records or 96 KiB of metadata. The worker keeps numeric summaries for filtering and sorting, the current page and uncommitted edits in memory. It verifies each changed page before publishing the root. The first mount checks existing body sizes, imports the catalog in place and verifies the new root before retiring the other copy. The conversion retains existing articles and unsent reads.

The quota includes the catalog, read journal, paper, sections, pictures and article bodies. The reader reserves headroom for updates and up to 64 pictures, so sync can stop short of the displayed limit. Opening an existing card within budget does not evict articles for future reservations. The number of articles varies with article sizes, filesystem allocation units and available space. Memory still grows with the number of numeric summaries. A single article is limited to 384 KiB of UTF-8 text and the subscription list to 2,048 feeds.

Upgrade Edition before the reader. On its first sync the reader stores each section’s version together with its authenticated page. Later syncs send those versions in one request for up to 16 active sections. A matching section needs no new page body or card write. Its saved sources and pictures still participate in sync. A missing or damaged page requests a complete replacement. The Plus requests up to 256 KiB per decoded section batch to fit several changed pages together. When the paper takes at least five seconds, the Plus requests at most 128 KiB. If a section reply ends early after HTTP 200, it halves the budget down to 64 KiB and continues at the same section. The A4 and X4 retain the 64 KiB server default. If the changed pages exceed the reply budget, the reader checks the remaining sections in the next request.

For each of the first 16 brief positions, sync caches the first ranked page for an active, unmuted topic. Each page holds up to 50 entries and fits in 64 KiB. Later pages are fetched on demand while connected. Edition resumes at the first unseen story when earlier items have been marked read. If that story has disappeared, or the card still holds an older cursor, the server uses the saved position. The card stores the first pages within the selected quota. Each page must match the library, generation and topic ID. Reordering topics cannot redirect a link to another stream.

Sync selects up to 64 different lead pictures within the same quota. The paper gets first choice of 16, then each cached section gets three. Spare slots go to other stories. If the same picture appears more than once, it uses a single file. The server uses the image URL and rendering settings for its version. If a publisher replaces an image at the same URL, the reader can keep the old version.

The Plus requests pictures from Edition during sync. Edition fetches the original from the publisher and reduces it to a one-bit image up to 576 × 288 pixels. The publisher can see the server’s request. The reader only needs the paired connection to Edition. Opening a story looks for the picture on the card. A missing, damaged or unsupported picture leaves the text available.

Clusters can appear in several topics. Their articles share the same files and read decisions. When space runs short, the reader keeps saved articles first, then newspaper sources, other unread articles and finally read items. The open source and pending reads are protected. It flushes the incoming body before retiring lower-priority entries. A ranked entry can be present before its article body has arrived. When you reopen a topic, a cluster disappears from its unread list once all of its sources are known to be read, even with pending uploads.

The newspaper fits in a 64 KiB decoded response. It contains the latest lead, topic briefs in editorial order and a selection of recent story overviews. The server reserves room for stories and skips sections that would exceed the budget. From the latest 32 clusters with overviews, the server selects a story from each topic before taking a second story from the same topic. It assigns each cluster to the published topic shared by the most members. Confidence and then editorial order settle ties. Unmatched clusters appear under **More stories**. Story sources are limited to 32 per cluster. Source credits contain the outlet and title in the same order as the member IDs. A linked article must be a member of this story to open from the text. The reader requests missing citations early in discovery. The Plus can fetch a missing article over the network. Without a connection, availability depends on article size, subscription, quota and sync progress.

The panel turns newspaper pages and changes sections using an immutable copy in memory. The worker can fetch the next paper without replacing a section while someone is reading. Choose **Paper** to open the latest copy. At startup the reader scans each body directory once. New bodies are spread across 16 directories to shorten FAT filename searches.

The radio worker starts a pass on reconnection, on demand and after 15 minutes while active. The transport supports cancelling a background request on user input. Each step makes at most one HTTP request. The first available page and sync completion can update an empty list. The storage view also updates at count milestones and when the pending count changes. Arrivals leave the open article alone. Saving still uses the live Edition endpoint. Unsaving a manually saved link can delete that bookmark in Edition.

## Verification

Run `make archive-check offline-check EDITION_SOURCE=/path/to/edition`. The [card tests](tests/archive.cc) use temporary files, including a torn journal, removed directory, changed pairing, size limit and interrupted download. The [reader test](tests/offline.cc) drives the production C++ renderer and controller against [a disposable Edition library](tests/edition_test.go). It checks the dated lead, topic and story navigation, the round trip to a source, 132 articles, a grouped story, Unicode chunks, offline navigation and reads, a recreated client, conflict handling, an edit, a deletion, revocation and an independent empty-card sync. A warm-cache test adds 550 Unicode posts and verifies at least 500 complete new bodies from a reopened card after 42 steps, then checks all 681 articles after reconciliation.

A 64 MiB test syncs and reopens 4,282 articles from a disposable server. A separate test stores 4,800 articles with long titles, reopens a catalog larger than 2 MiB and shrinks the quota to 16 MiB while protecting the open article and an unsent read. Other cases cover an interrupted catalog import, a full picture cache, a saved item on the second page of a full card and a partial replacement body.

The [physical check](edition.md#physical-verification-on-24-december-2026-utc) uses the same client with a real card and server. Sudden loss of power during a write remains a separate hardware test.
