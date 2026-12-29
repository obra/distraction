"""Filter an existing Plus console stream. Never open or reset a device."""
import re
import sys


# Order follows Stage in main/network.h. Login details can contain a bearer URL.
STAGES = ("offline", "waiting for clock", "connecting", "approval requested",
          "online", "access denied", "failed", "stopping")
EVENTS = {
    "ESP-ROM:": "ROM startup",
    "Calling app_main": "application entered",
    "metalio_touch: ok": "touch initialized",
    "PlusHal: ready native=": "board ready",
    "wifi:mode : sta": "Wi-Fi station started",
    "wifi:connected with": "Wi-Fi associated",
    "PocketWifi: CONNECTED ip_valid=1": "Wi-Fi IP acquired",
    "DERP handshake complete, connected": "DERP connected",
    "Starting CrossPoint version": "CrossPoint startup",
}


def status(line):
    line = re.sub(r"\x1b\[[0-9;]*m", "", line).strip()
    # Keep symbolizable locations. Stack words and general registers can hold secrets.
    if line.startswith("Guru Meditation Error:"):
        reason = re.match(r"Guru Meditation Error: Core\s+(\d+).*?\(([A-Za-z0-9 -]{1,64})\)", line)
        return f"panic core {reason[1]}: {reason[2]}" if reason else "firmware panic"
    if line.startswith(("Detected in task ", "***ERROR*** A stack overflow in task ")):
        task = re.search(r'task "?([\w-]{1,16})"?(?: at (0x[\da-fA-F]{8}))?\b', line)
        return f"stack fault: {task[1]} {task[2] or ''}".rstrip() if task else "stack fault"
    if line.startswith(("MEPC ", "MSTATUS ")):
        fields = re.findall(r"\b(MEPC|RA|MCAUSE)\s*:\s*(0x[\da-fA-F]{8})\b", line)
        return " ".join(f"{name}={value}" for name, value in fields)
    if line.startswith("assert failed:"):
        location = re.search(r"\b(?:[\w.-]+\.(?:c|cc|cpp|h|hpp):\d+|0x[\da-fA-F]{8})\b", line)
        return f"assertion at {location[0]}" if location else "assertion failed"
    if line.startswith(("abort()", "ESP_ERROR_CHECK failed")):
        pc = re.search(r"\b(?:PC|at)\s+(0x[\da-fA-F]{8})\b", line)
        return "abort at " + pc[1] if pc else "assertion or abort"

    timing = re.search(r"(?:Evener|PlusHal): (paint_us=\d{1,8} draw=\d{1,8} rotate=\d{1,8}|"
                       r"refresh=off|panel_reuse=[01]|turn_check=interrupted|press_us=\d{1,8} step=\d{1,3} baseline=[01]|prime_us=\d{1,8}|maintenance_fast=[01]|"
                       r"panel_off=[01] retries=[0-2]|panel_mv=\d{3,4} measured=[01]|"
                       r"settle_us=\d{1,8} ok=[01]|erased_permille=\d{1,4} clean=[01]|"
                       r"startup_clear_ms=\d{1,5} white=[01] queued=[01]|"
                       r"clear_us=\d{1,8}|panel_ready_ms=\d{1,5}|board_ms=\d{1,5} font_ms=\d{1,5}|"
                       r"japanese_stack=\d{1,6}|japanese_crc=[0-9a-f]{8} render_ms=\d{1,5} panel_ms=\d{1,5}|"
                       r"ink_us=\d{1,8} expand=\d{1,8} power=\d{1,8} wave=\d{1,8}|turn_us=\d{1,8})\b", line)
    if timing:
        return timing[1]
    drop = re.search(r"Evener: (drop_map=[01]{4} peers=\d{1,5} eligible=\d{1,5} installed=\d{1,4}|"
                     r"drop_peer=[01]{4}|drop_fields=[01]{8}|drop_reset)\b", line)
    if drop:
        return drop[1]
    transfer = re.search(r"Evener: (transfer=(?:denied|accepted|authorized|listening|verified|failed|retained))\b", line)
    if transfer:
        return transfer[1]
    book = re.search(r"Evener: (home=(?:confirmed|selected)|books=(?:opening|illustrated|page|contents|menu|shelf|stored|restored|failed)|"
                     r"book_ms=\d{1,6} hit=[01] card=[01] stack=\d{1,6})\b", line)
    if book:
        return book[1]
    paper = re.search(r"Evener: (paper=(?:saved|restored|visible) sections=\d{1,3}|news_ms=\d{1,6}|"
                      r"paper_gap_ms=\d{1,7}|section_ms=\d{1,7} rows=\d{1,3}|article_ms=\d{1,7} bytes=\d{1,6} image=[01] citation=[01] indexed=\d{1,7}|"
                      r"lead_ms=\d{1,7} first_frame_ms=\d{1,7}|"
                      r"topic_batch=\d{1,2} changed=\d{1,2} reused=\d{1,2} rows=\d{1,3} prepare_ms=\d{1,8} request_ms=\d{1,8} apply_ms=\d{1,8}|"
                      r"topics=\d{1,2} sources=\d{1,4} present=\d{1,4})\b", line)
    if paper:
        return paper[1]
    pictures = re.search(r"Evener: (images=\d{1,3} downloaded=\d{1,3} hits=\d{1,3} skipped=\d{1,3})\b", line)
    if pictures:
        return pictures[1]
    catalog = re.search(r"Evener: (layout_ms=\d{1,8} moved=\d{1,4}|"
                        r"catalog_ms=\d{1,8} pages=\d{1,6} used=\d{1,10} budget=\d{1,4} psram=\d{1,9})\b", line)
    if catalog:
        return catalog[1]
    cache = re.search(r"Evener: ((?:cache=(?:mounted|imported|checkpoint|updated) posts=\d{1,6}|"
                      r"reads=\d{1,2} applied=\d{1,2}) waiting=\d{1,4}(?: text=\d{1,6})?)\b", line)
    if cache:
        return cache[1]
    edition = re.search(r"Evener: (edition=(?:home|signin|approval|inbox|feeds|article|failed) rows=[0-9])\b", line)
    if edition:
        return edition[1]
    stage = re.search(r"Evener: stage=([0-7])\b", line)
    if stage:
        metrics = re.findall(r"\b(?:internal_min|largest_dma|psram|worker_stack)=\d+\b", line)
        return " ".join(["Tailscale", STAGES[int(stage[1])], *metrics])
    sound = re.search(r"Evener: setup_sound=(listening|received|unavailable|interrupted|timeout|cancelled)\b", line)
    if sound:
        return f"Hub setup sound {sound[1]}"
    mic = re.search(r"Evener: mic_read=(overflow|short|timeout|driver) bytes=(\d{1,4})\b", line)
    if mic:
        return f"Microphone {mic[1]} bytes={mic[2]}"
    reader = re.search(r"Evener: (navigation rows=[0-6] more=[01]|paired rows=[0-6] error=[01]|"
                       r"capture_ms=\d{1,5}|speech=(?:ready|unavailable)|voice=(?:conversation|recording|transcribing samples=\d{1,6}|empty|draft)|"
                       r"relay=(?:missing|uninstalled|direct|derp)|scroll=(?:up|down))\b", line)
    if reader:
        return reader[1]
    retry = re.search(r"PlusHal: frame=([0-9]{1,10}) result=(0x[0-9a-fA-F]{1,8}); one clear/GC16 retry\b", line)
    if retry:
        return f"display_retry={retry[1]} result={retry[2]}"
    frame = re.search(r"PlusHal: frame=(\d+) mode=(GC16|GL16|DU) .*?result=(0x[\da-fA-F]+)", line)
    if frame:
        return f"display {frame[1]} {frame[2]} result={frame[3]}"
    for needle, event in EVENTS.items():
        if needle in line:
            return event
    code = re.search(r"\b(?:rst:0x[\da-fA-F]+|PocketWifi: CONNECT_FAILED reason=-?\d+)\b", line)
    if code:
        return code[0]
    warning = re.match(r"([WE]) \(\d+\) (ml_\w+|wifi|Evener|PocketWifi):", line)
    if warning:
        return f"{warning[1]} {warning[2]}"


if __name__ == "__main__":
    for raw in sys.stdin.buffer:
        event = status(raw.decode(errors="replace"))
        if event:
            print(event, flush=True)
