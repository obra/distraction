"""Run with python3 ports/tests/volume.py [additional EPUB files ...]."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import zipfile

root = Path(__file__).resolve().parents[2]
sanitizers = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
container = '<container><rootfiles><rootfile full-path="OPS/Book.opf"/></rootfiles></container>'
package = """<opf:package xmlns:opf="http://www.idpf.org/2007/opf">
<opf:manifest>
<opf:item id="last" href="end.xhtml" media-type="application/xhtml+xml"/>
<opf:item id="first" href="../one%20two.xhtml" media-type="application/xhtml+xml"/>
<opf:item id="skip" href="skip.xhtml" media-type="application/xhtml+xml"/>
</opf:manifest><opf:spine>
<opf:itemref idref='first'/><opf:itemref idref='skip' linear='no'/><opf:itemref idref='last'/>
</opf:spine></opf:package>"""


def make_book(path, body, opf=package):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("META-INF/container.xml", container)
        archive.writestr("OPS/Book.opf", opf)
        archive.writestr("OPS/end.xhtml", "<body>最後の頁</body>", zipfile.ZIP_STORED)
        archive.writestr("one two.xhtml", b"<html><body>" + body + b"</body></html>")
        archive.writestr("OPS/skip.xhtml", "<body>Skipped</body>")


def check(tmp):
    tool = tmp / "volume"
    cache = tmp / "cache"
    cache.mkdir()
    book = tmp / "book.epub"
    output = cache / "volume.txt"
    if not (root / "main/generated/railway.cc").exists():
        subprocess.run([sys.executable, "-B", "tools/railway.py"], cwd=root, check=True)
    subprocess.run(["cc", "-std=gnu11", *sanitizers, "-I", "main/books", "-c", "main/books/codec.c",
                    "-o", tmp / "codec.o"], cwd=root, check=True)
    subprocess.run(["c++", "-std=c++20", "-Wall", "-Wextra", "-Werror", *sanitizers, "-I", "main",
                    "-I", "main/books", "-I", "ports/main", "ports/tests/volume.cc", "ports/main/volume.cc",
                    "main/generated/railway.cc", tmp / "codec.o", "-o", tool], cwd=root, check=True)

    def read(path=book, success=True):
        result = subprocess.run([tool, path, cache], capture_output=True,
                                env={**os.environ, "UBSAN_OPTIONS": "halt_on_error=1:exitcode=98"})
        assert result.returncode == (0 if success else 1), result.stderr
        assert b"Sanitizer" not in result.stderr, result.stderr
        return result.stdout.decode()

    sample = read(":railway")
    assert sample.startswith("The last train\n") and "\n\nLow water\n" in sample
    assert sample.endswith("Return to the pier")
    phrase = "<p>Night&shy;fall<!-- > --> on <i title='a > b'>海</i>&nbsp;&amp; &#x1f30a;.</p>"
    # A large deflate member exercises both the sliding window and bounded input.
    make_book(book, ("<script>ignore</script><style>omit</style>" + phrase*22000).encode())
    expected = "Nightfall on 海 & 🌊.\n"*22000 + "\n最後の頁"
    assert read() == expected
    os.utime(output, (100, 100))
    assert read() == expected and output.stat().st_mtime == 100
    output.write_bytes(output.read_bytes()[:-700])
    assert read() == expected
    make_book(book, b"<p>Today</p>")
    assert read() == "Today\n\n最後の頁" and output.stat().st_size < 100
    make_book(book, b"<p>Never</p>")
    assert read() == "Never\n\n最後の頁"
    assert list(cache.iterdir()) == [output]

    for bad in (b"\xf0\x80\x80\x80", b"&#xd800;", b"a"*(8*1024*1024)):
        make_book(book, bad)
        read(success=False)
    for path in ("../../../outside", "https://invalid/", "../one%GGtwo.xhtml"):
        make_book(book, b"bad", package.replace("../one%20two.xhtml", path))
        read(success=False)
    item = "<opf:itemref idref='first'/>"
    make_book(book, b"x"*(6*1024*1024), package.replace(item, item*4))
    read(success=False)
    with book.open("wb") as oversized:
        oversized.truncate(128*1024*1024+1)
    read(success=False)
    make_book(book, b"OK")
    book.write_bytes(book.read_bytes().replace("最後".encode(), "最初".encode()))
    read(success=False)
    make_book(book, b"OK")
    assert read() == "OK\n\n最後の頁"
    with zipfile.ZipFile(book, "a") as archive:
        for i in range(500):
            archive.writestr(f"extra{i}", b"")
    read(success=False)
    owned = tmp / "other-cache.txt"
    output.rename(owned)
    before = owned.read_bytes()
    output.symlink_to(owned)
    read(":railway", success=False)
    assert owned.read_bytes() == before
    output.unlink()
    output.write_text("Unrelated file")
    read(":railway", success=False)
    assert output.read_text() == "Unrelated file"
    output.unlink()
    for path in sys.argv[1:]:
        text = read(path)
        assert text.strip()
        print(Path(path).name, len(text.encode()), "UTF-8 bytes")
    print("EPUB streaming, reading order, cache reuse, recovery and limits passed.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as scratch:
        check(Path(scratch))
