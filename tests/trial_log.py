"""Exercise the Plus serial filter with synthetic ESP-IDF console output."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from trial_log import status


def panic_details():
    panic = status("Guru Meditation Error: Core  1 panic'ed (Stack protection fault).")
    assert panic and "Stack protection fault" in panic and "1" in panic
    task = status('Detected in task "ml_coord" at 0x400125fe')
    assert task and "ml_coord" in task and "0x400125fe" in task
    registers = status("MEPC    : 0x400125fc  RA      : 0x40031428  SP      : 0x30003ffe")
    assert registers and "0x400125fc" in registers and "0x40031428" in registers
    assert "0x30003ffe" not in registers
    cause = status("MSTATUS : 0x00001800  MTVEC   : 0x40000000  MCAUSE  : 0x00000005  MTVAL   : 0xdeadbeef")
    assert cause and "0x00000005" in cause and "deadbeef" not in cause
    assert "example.c:71" in status("assert failed: worker example.c:71 (private-expression)")
    assert "0x40012120" in status("abort() was called at PC 0x40012120 on core 0")
    assert "ml_net_io" in status("***ERROR*** A stack overflow in task ml_net_io has been detected.")


def private_data():
    for event in ("paper=saved sections=34", "paper=restored sections=2", "news_ms=471",
                  "paper_gap_ms=86", "section_ms=46 rows=42", "article_ms=75 bytes=1354 image=1 citation=1 indexed=7401",
                  "lead_ms=233 first_frame_ms=2941",
                  "images=26 downloaded=21 hits=4 skipped=1",
                  "layout_ms=653 moved=94", "catalog_ms=2800 pages=66 used=97701201 budget=128 psram=8510032",
                  "topic_batch=13 changed=1 reused=12 rows=355 prepare_ms=230 request_ms=1824 apply_ms=70",
                  "topics=13 sources=417 present=399",
                  "cache=mounted posts=5 waiting=1", "reads=1 applied=1 waiting=0",
                  "cache=checkpoint posts=128 waiting=0 text=114", "cache=updated posts=5 waiting=0"):
        assert status(f"I (12) Evener: {event} private-title") == event
    assert status("I (12) Evener: probe_target=1234") is None
    for line in ("I (10) wifi:connected with private-network, aid = 3",
                 "W (15) ml_coord: Login required: https://login.tailscale.com/a/private-login",
                 "password=private-password", "A0      : 0xdeadbeef  A1      : 0x12345678",
                 "30004100: 0xdeadbeef 0x12345678"):
        result = status(line) or ""
        assert "private" not in result and "deadbeef" not in result and "12345678" not in result


def network_progress():
    for phase in ("home", "signin", "approval", "inbox", "feeds", "article", "failed"):
        assert status(f"I (4) Evener: edition={phase} rows=5 private-title") == f"edition={phase} rows=5"
    assert not status("I (4) Evener: edition=private-code rows=5")
    assert "Wi-Fi" in status("I (21) PocketWifi: CONNECTED ip_valid=1")
    assert "approval" in status("I (22) Evener: stage=3 internal_min=43400")
    assert "online" in status("I (23) Evener: stage=4 internal_min=42000")
    assert "CrossPoint" in status("Starting CrossPoint version 2.1.0")


def setup_sound():
    for result in ("listening", "received", "unavailable", "interrupted", "timeout", "cancelled"):
        event = status(f"I (24) Evener: setup_sound={result} private-invitation")
        assert event and result in event and "private" not in event
    assert not status("I (25) Evener: setup_sound=private-audio")
    for cause in ("overflow", "short", "timeout", "driver"):
        event = status(f"I (26) Evener: mic_read={cause} bytes=1280 private-audio")
        assert event and cause in event and "1280" in event and "private" not in event
    assert not status("I (27) Evener: mic_read=private-audio")


def display_recovery():
    warning = "W (30) PlusHal: frame=77 result=0x10; one clear/GC16 retry"
    success = "I (31) PlusHal: frame=77 mode=GC16 changed=1 result=0x0 partials=0 elapsed=1200ms"
    assert status(success.replace("GC16","GL16")) == "display 77 GL16 result=0x0"
    assert status(warning + " private-title") == "display_retry=77 result=0x10"
    assert status(success) == "display 77 GC16 result=0x0"
    assert not status(warning.replace("77", "12345678901"))
    assert not status(warning.replace("0x10", "0x123456789"))
    assert not status(warning.replace("0x10", "private-title"))


def reader():
    for event in ("navigation rows=6 more=1", "paired rows=6 error=0", "voice=conversation",
                  "voice=recording", "capture_ms=35", "voice=transcribing samples=104160", "voice=draft", "voice=empty",
                  "relay=missing", "relay=uninstalled", "relay=direct", "relay=derp", "scroll=up", "scroll=down", "speech=ready", "speech=unavailable"):
        assert status("I (28) Evener: " + event + " private") == event
    for event in ("paint_us=30000 draw=2750 rotate=21123", "ink_us=456780 expand=68000 power=85000 wave=294000",
                  "refresh=off", "panel_reuse=1", "turn_check=interrupted", "press_us=392541 step=150 baseline=0", "prime_us=103502", "maintenance_fast=1",
                  "panel_off=1 retries=0", "panel_mv=1200 measured=1",
                  "settle_us=48020 ok=1", "erased_permille=212 clean=0",
                  "drop_map=1111 peers=7 eligible=4 installed=2", "drop_peer=1111", "transfer=denied", "transfer=accepted", "transfer=authorized", "transfer=verified", "transfer=listening",
                  "startup_clear_ms=1300 white=1 queued=1", "clear_us=1450833", "panel_ready_ms=820", "board_ms=900 font_ms=103", "japanese_stack=40960", "japanese_crc=9417d4a3 render_ms=140 panel_ms=1680",
                  "turn_us=480067", "home=confirmed", "home=selected", "books=restored", "books=illustrated", "books=stored", "books=contents", "books=page",
                  "book_ms=21 hit=1 card=1 stack=44000"):
        assert status("I (28) Evener: " + event + " private-title") == event
    for key in ("books", "book_ms", "transfer", "voice", "speech", "draft_digest", "comparison_digest", "scroll", "navigation rows"):
        assert not status("I (29) Evener: " + key + "=private")


panic_details()
private_data()
network_progress()
setup_sound()
display_recovery()
reader()
print("Serial diagnostics passed")
