"""Run isolated native emulator tests; never modify distributed disks."""
import hashlib
import os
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
def original_disk(name):
    filename = f"EDB_v15_512k_{name}.dsk"
    directory = os.environ.get("EDB_RELEASE_DISKS")
    local = pathlib.Path(directory) / filename if directory else None
    if local and local.is_file():
        data = local.read_bytes()
    else:
        with urllib.request.urlopen(release + filename, timeout=60) as response:
            data = response.read()
    assert hashlib.sha256(data).hexdigest() == hashes[name], name
    return data

def run(root, name, entries, mounted=(), boot=False, ram=3, seed=1, bench=2):
    ini = root / (name + ".ini")
    report = out / (name + ".txt")
    text = "[Audio]\nRate=0\n[Memory]\nRamSize=3\n[CPU]\nCpuType=1\n[Qualification]\nBoot=" + str(int(boot)) + "\n"
    text += f"RamConfig={ram}\nSeedIndex={seed}\nBenchIndex={bench}\n"
    text += "[FD-502]\n" + "".join(f"Disk#{i}={p}\n" for i,p in enumerate(mounted) if p is not None)
    text += f"[FD-502 AutoSequence]\nMemoryAddress=32512\nWrap=1\nCurrentEntry={seed if boot else 0}\n"
    text += f"PlaylistCount={len(entries)}\n" + "".join(f"Entry{i+1:03}={p}\n" for i,p in enumerate(entries))
    ini.write_text(text, encoding="ascii")
    try:
        result = subprocess.run([str(exe), "-i", str(ini), "-q", str(report)], cwd=exe.parent, timeout=300)
    finally:
        if report.exists():
            print(report.read_text(errors="replace"), flush=True)
    assert result.returncode == 0 and report.exists(), (name, result.returncode)
    assert "FAIL" not in report.read_text(), name
with tempfile.TemporaryDirectory(prefix="edb-guest-") as tmp:
    root = pathlib.Path(tmp)
    a,b = root/"a.dsk",root/"b.dsk"
    a.write_bytes(bytes([0x31])*161280); b.write_bytes(bytes([0x42])*161280)
    # Populate all values involved in the boot collision with valid entries.
    extras = []
    for i in range(3,129):
        extra = root/f"entry-{i:03}.dsk"
        extra.write_bytes(bytes([i])*161280)
        extras.append(extra)
    run(root,"native-guest",[a,b]+extras)
    assert a.read_bytes()==bytes([0x31])*161280
    assert b.read_bytes()==bytes([0x42])*161280
    for name,digest in hashes.items():
        p=root/(name+".dsk")
        data=original_disk(name)
        p.write_bytes(data)
        print("Verified release disk:",name,digest,flush=True)
    # CDSEQ requires a real current FD3 playlist entry before a search.
    # Duplicate TOOLS under a different path to avoid exclusive-open conflict.
    seed = root/"playlist-tools.dsk"
    seed.write_bytes((root/"tools.dsk").read_bytes())
    # Independent disposable copies for each configuration. The large
    # playlist makes the accidental $66/$7E commands valid indices.
    run(root,"release-boot-8mib",[seed,root/"bench.dsk"]+extras,
        [root/"boot.dsk",root/"tools.dsk"],True)
    other = root/"release-512k"
    other.mkdir()
    for name in hashes:
        # Re-read immutable verified originals; never reuse guest-modified media.
        data=original_disk(name)
        (other/(name+".dsk")).write_bytes(data)
    seed512=other/"playlist-tools.dsk"
    seed512.write_bytes((other/"tools.dsk").read_bytes())
    run(other,"release-boot-512k-reversed",[other/"bench.dsk",seed512]+extras,
        [other/"boot.dsk",other/"tools.dsk"],True,ram=1,seed=2,bench=1)
