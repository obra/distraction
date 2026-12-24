# Edition catalog benchmark on the Metalio E-Ink 4 Plus

On 24 December 2026 UTC, the Plus ran [this one-boot diagnostic](card_bench.cc) at revision `0a56a05` on its microSD card. The paged prototype took 36% of SQLite’s time to load the rows and 30% of its time to look up 256 scattered keys. Ordered scans took about the same time. These are the two runs of each store in execution order. Times are milliseconds.

| Store | File bytes | Write 8,192 rows | Reopen and read last row | 256 lookups | Scan all rows |
| --- | ---: | ---: | ---: | ---: | ---: |
| Pages | 2,101,248 | 1,595.799 | 4.558 | 273.561 | 552.498 |
| SQLite | 2,113,536 | 4,447.458 | 16.884 | 844.851 | 571.839 |
| SQLite | 2,113,536 | 4,436.705 | 16.158 | 788.948 | 573.791 |
| Pages | 2,101,248 | 1,578.194 | 3.244 | 222.301 | 550.354 |

Both stores created fresh files on the same mounted volume. Each wrote identical ascending, sparse 64-bit keys and 240-byte payloads in 64 batches of 128, syncing each batch. Write time includes creation and close. Each store reopened its file, read the last row, verified the same 256 scattered lookups and checked every row in order. The card remained powered. Both passes completed and removed their test files.

- SQLite 3.46.0 used a prepared integer primary key statement, 4 KiB pages, an eight-page cache, in-memory temporary storage, a DELETE rollback journal and FULL synchronous writes through a [single-client VFS](card_sqlite.c).
- The prototype held one 4 KiB data page and a 4 KiB sparse directory. Each page contained 16 records plus padding. Each batch flushed the updated directory and data together. It provided no equivalent of SQLite’s rollback journal.

This comparison measures a particular lookup and append workload. It excludes the network, article files, real metadata decoding and power-loss recovery. The [shipping catalog](../main/archive.cc) uses variable-length records, authenticated alternating page copies, readback and a separate root commit. See [how sync allocates space](../edition-offline.md#card-and-scheduling). The table does not predict the speedup for a complete sync.

## Reproducing the diagnostic

Use the [pinned Plus trial toolchain and offline recovery checks](README.md) and a separate build directory with the matching trial SDK configuration. Set `SQLITE_DIR` to the unpacked SQLite 3.46.0 amalgamation directory containing `sqlite3.c` and `sqlite3.h`. CMake verifies the C source digest. The diagnostic omits the Japanese font to make room for SQLite in app1. Daily Home builds exclude the benchmark and SQLite.

```sh
make assets
cmake -S . -B build-card -G Ninja -DSDKCONFIG="$PWD/build-card/sdkconfig" \
    -DEVENER_TRIAL=ON -DEVENER_CARD_SQLITE="$SQLITE_DIR"
cmake --build build-card --target app partition-table
python3 -B tests/trial.py "$BACKUP" --card
```

These commands build and verify a diagnostic offline. The hardware run requires a verified recovery slot, a fresh full backup, an isolated one-boot install and a writable card. Record the four `cardbench` timing lines and check for `complete=1`.
