"""Run isolated native emulator tests; never modify distributed disks."""
import hashlib
import pathlib
import subprocess
import sys
import tempfile
import urllib.request

exe = pathlib.Path(sys.argv[1]).resolve()
out = pathlib.Path(sys.argv[2]).resolve()
out.mkdir(parents=True, exist_ok=True)
release = "https://github.com/neuroviewalex/Enhanced-DOS-BASIC-for-CoCo3/releases/download/v15-20261210/"
hashes = {
    "boot": "3802ba78fa57a9939bb75f5d1d87f6c84a02ed86dd69e4b2a5e9327e63a6f2a6",
    "tools": "28f1fdc5ac24bd7227666545381facce2e50a0f8aded441d48ba90f1a4c75f60",
    "bench": "8998a5f1a5d6560fe52de27a998052eb3fd373c8fd42f36aa448a663812caa13",
}
def run(root, name, entries, mounted=(), boot=False):
    ini = root / (name + ".ini")
    report = out / (name + ".txt")
    text = "[Audio]\nRate=0\n[Memory]\nRamSize=3\n[CPU]\nCpuType=1\n[Qualification]\nBoot=" + str(int(boot)) + "\n"
    text += "[FD-502]\n" + "".join(f"Disk#{i}={p}\n" for i,p in enumerate(mounted) if p is not None)
    text += "[FD-502 AutoSequence]\nMemoryAddress=32512\nWrap=1\nCurrentEntry=0\n"
    text += f"PlaylistCount={len(entries)}\n" + "".join(f"Entry{i+1:03}={p}\n" for i,p in enumerate(entries))
    ini.write_text(text, encoding="ascii")
    try:
        result = subprocess.run([str(exe), "-i", str(ini), "-q", str(report)], cwd=exe.parent, timeout=240)
    finally:
        if report.exists():
            print(report.read_text(errors="replace"), flush=True)
    assert result.returncode == 0 and report.exists(), (name, result.returncode)
    assert "FAIL" not in report.read_text(), name
with tempfile.TemporaryDirectory(prefix="edb-guest-") as tmp:
    root = pathlib.Path(tmp)
    a,b = root/"a.dsk",root/"b.dsk"
    a.write_bytes(bytes([0x31])*161280); b.write_bytes(bytes([0x42])*161280)
    run(root,"native-guest",[a,b])
    assert a.read_bytes()==bytes([0x31])*161280
    assert b.read_bytes()==bytes([0x42])*161280
    for name,digest in hashes.items():
        p=root/(name+".dsk")
        with urllib.request.urlopen(release+f"EDB_v15_512k_{name}.dsk",timeout=60) as response:
            data=response.read()
        assert hashlib.sha256(data).hexdigest()==digest, name
        p.write_bytes(data)
        print("Verified release disk:",name,digest,flush=True)
    # CDSEQ requires a real current FD3 playlist entry before a search.
    # Duplicate TOOLS under a different path to avoid exclusive-open conflict.
    seed = root/"playlist-tools.dsk"
    seed.write_bytes((root/"tools.dsk").read_bytes())
    run(root,"release-boot",[seed,root/"bench.dsk"],[root/"boot.dsk",root/"tools.dsk",None,seed],True)
