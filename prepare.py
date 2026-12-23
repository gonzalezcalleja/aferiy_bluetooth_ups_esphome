"""Prepara la dependencia BLE fijada para ESPHome. Requiere Python 3 y Git."""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent
UPSTREAM = "https://github.com/ulope/esphome-p180.git"
REV = "2950cc7b33b149a21e6e97f937ac03e5bd9950d5"
DEST = ROOT / "components" / "p180"


def main():
    with tempfile.TemporaryDirectory(dir=ROOT) as temp:
        def git(*args):
            subprocess.run(["git", *args], cwd=temp, check=True)

        git("init", "--quiet")
        git("fetch", "--quiet", "--depth=1", UPSTREAM, REV)
        git("checkout", REV, "--", "components/p180")
        git("apply", "--unidiff-zero", "--index", str(ROOT / "p180.patch"))
        source = Path(temp) / "components" / "p180"
        for name in ("ble_health.h", "h27_limit.h", "rack_modes.h"):
            shutil.copy2(ROOT / "extensions" / name, source / name)
        if DEST.exists():
            if any(not (DEST / f.name).is_file() or
                   f.read_bytes() != (DEST / f.name).read_bytes() for f in source.iterdir()):
                raise SystemExit("components/p180 difiere. Guarda la carpeta fuera del proyecto y vuelve a ejecutar.")
        else:
            source.rename(DEST)
    print("Componente P180 listo en components/p180")


if __name__ == "__main__":
    main()
