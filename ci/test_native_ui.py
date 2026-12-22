from pathlib import Path
import subprocess, tempfile
source=(Path(__file__).resolve().parents[1]/"src/NativePhone.cpp").read_text()
script=source.split("<script>",1)[1].split("</script>",1)[0]
with tempfile.TemporaryDirectory() as d:
    path=Path(d)/"native.js"
    path.write_text(script)
    subprocess.run(["node","--check",str(path)],check=True)
print("Native UI syntax passed")
