"""Pack the IDPF sample trees without altering their sources."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import sys

dest = Path("build-host/public-books")
dest.mkdir(exist_ok=True)
for source in Path(sys.argv[1]).iterdir():
    if not (source / "mimetype").is_file():
        continue
    with ZipFile(dest / (source.name + ".epub"), "w") as out:
        out.write(source / "mimetype", "mimetype")
        for item in sorted(source.rglob("*")):
            if item.is_file() and item.name != "mimetype":
                out.write(item, str(item.relative_to(source)), ZIP_DEFLATED)
