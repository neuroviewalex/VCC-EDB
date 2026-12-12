"""Native Windows FD502 and MPI DLL regression with disposable DSK images.
Direct and routed cartridge ABI coverage; does not claim guest EDB runtime coverage.
"""
import ctypes as C
import pathlib
import sys
import tempfile
import struct

fd502_path = pathlib.Path(sys.argv[1]).resolve()
via_mpi = len(sys.argv) > 2
# Never mistake a skipped or wrong-bitness DLL load for qualification.
header = fd502_path.read_bytes()
pe = struct.unpack_from("<I",header,0x3c)[0]
machine = struct.unpack_from("<H",header,pe+4)[0]
assert machine == (0x8664 if C.sizeof(C.c_void_p)==8 else 0x14c)
print("Native DLL qualification:", C.sizeof(C.c_void_p)*8, "bit", flush=True)
dll = C.CDLL(str(pathlib.Path(sys.argv[2]).resolve() if via_mpi else fd502_path))
B, W, Z, P = C.c_ubyte, C.c_ushort, C.c_size_t, C.c_void_p
IRQ = C.CFUNCTYPE(None, Z, C.c_int, C.c_int)
LINE = C.CFUNCTYPE(None, Z, C.c_bool)
WRITE = C.CFUNCTYPE(None, Z, B, W)
READ = C.CFUNCTYPE(B, Z, W)
WATCH = C.CFUNCTYPE(None, Z, W, C.c_bool)
class Callbacks(C.Structure):
    _fields_ = [('irq', IRQ), ('line', LINE), ('write', WRITE), ('read', READ), ('watch', WATCH)]
watches = []
cb = Callbacks(IRQ(lambda *args: None), LINE(lambda *args: None),
               WRITE(lambda *args: None), READ(lambda *args: 0),
               WATCH(lambda slot, addr, enabled: watches.append((slot, addr, enabled))))
def bind(name, args, result=None):
    fn = getattr(dll, name)
    fn.argtypes, fn.restype = args, result
    return fn
init = bind('PakInitialize', [Z, C.c_char_p, P, C.POINTER(Callbacks)])
terminate = bind('PakTerminate', [])
reset = bind('PakReset', [])
heartbeat = bind('PakProcessHorizontalSync', [])
poke = bind('PakCpuMemoryWrite', [B, W])
read = bind('PakCpuMemoryRead', [W, C.POINTER(B)], C.c_bool)
write_port = bind('PakWritePort', [B, B])
read_port = bind('PakReadPort', [B], B)
BASE = 0x7f00
def peek(offset):
    out = B()
    assert read(BASE + offset, C.byref(out)), f"register {offset} inaccessible"
    return out.value
def request(index, expected, current):
    generation = peek(7)
    poke(index, BASE)
    assert peek(3) == 1, "not pending"
    heartbeat()
    assert peek(3) == expected, (index, peek(3), expected)
    assert peek(1) == current, (index, peek(1), current)
    assert peek(7) == ((generation + 1) & 255), "generation"
def sector():
    write_port(0x40, 0x48) # drive 3 + motor
    write_port(0x49, 0)
    write_port(0x4a, 1)
    write_port(0x48, 0x80)
    data = bytes(read_port(0x4b) for _ in range(256))
    heartbeat()
    assert not read_port(0x48) & 5, "sector completion BUSY/LOSTDATA"
    return data
with tempfile.TemporaryDirectory(prefix='vcc-edb-test-') as temp:
    root = pathlib.Path(temp)
    a, b, missing = (root / name for name in ('a.dsk', 'b.dsk', 'missing.dsk'))
    a.write_bytes(bytes([0x31]) * 161280)
    b.write_bytes(bytes([0x42]) * 161280)
    ini = root / 'test.ini'
    ini.write_text('[FD-502 AutoSequence]\nMemoryAddress=32512\nWrap=1\nPlaylistCount=3\nCurrentEntry=0\n'
                   f'Entry001={a}\nEntry002={b}\nEntry003={missing}\n', encoding='ascii')
    if via_mpi:
        with ini.open('a', encoding='ascii') as handle:
            handle.write(f'\n[MPI]\nSWPOSITION=3\nSLOT4={fd502_path}\n')
    init(0, str(ini).encode('mbcs'), None, C.byref(cb))
    try:
        assert (4 if via_mpi else 0, BASE, True) in watches, watches
        if via_mpi:
            # Verify MPI suppresses the virtual overlay until guest activation.
            out = B()
            assert not read(BASE+5, C.byref(out))
            write_port(0x7f, 0xff) # SCS/CTS slot 4
        poke(0xed, BASE+2)
        assert (peek(2), peek(5), peek(6)) == (3, 0xed, 1)
        assert peek(1)==1, "empty FD3 must seed from playlist"
        request(1, 2, 1)
        assert sector() == bytes([0x31]) * 256
        request(2, 2, 2)
        assert sector() == bytes([0x42]) * 256
        request(3, 4, 2)
        assert sector() == bytes([0x42]) * 256, "failed mount changed media"
        poke(0, BASE+1)
        heartbeat()
        assert (peek(3), peek(1)) == (2, 1)
        request(4, 3, 1)
        # Active read must keep the old disk until the complete transfer.
        write_port(0x49, 0); write_port(0x4a, 1); write_port(0x48, 0x80)
        poke(2, BASE); heartbeat()
        assert (peek(3), peek(1)) == (1, 1)
        assert bytes(read_port(0x4b) for _ in range(256)) == bytes([0x31])*256
        heartbeat()
        assert (peek(3), peek(1)) == (2, 2)
        # An abandoned partial write must not hold the playlist BUSY or
        # leak buffered bytes into the next mounted disk.
        write_port(0x49, 0); write_port(0x4a, 1); write_port(0x48, 0xa0)
        for _ in range(32): write_port(0x4b, 0xee)
        poke(1, BASE); heartbeat()
        assert (peek(3), peek(1)) == (1, 2)
        write_port(0x40, 0) # motor off / deselect
        heartbeat()
        assert (peek(3), peek(1)) == (2, 1)
        assert sector() == bytes([0x31])*256
        request(2, 2, 2)
        assert sector() == bytes([0x42])*256
        # Incomplete track writes must never commit a valid prefix followed
        # by timeout-filled data. Force a timeout using the actual heartbeat.
        write_port(0x49, 0); write_port(0x4a, 1); write_port(0x48, 0xf0)
        for value in bytes([0xfe,0,0,1,1,0,0,0xfb])+bytes([0x99])*256:
            write_port(0x4b,value)
        for _ in range(40000):
            heartbeat()
            if not read_port(0x48)&1: break
        assert not read_port(0x48)&1 and read_port(0x48)&4
        assert sector()==bytes([0x42])*256, "partial track write modified image"
        # Reject out-of-range sector without aliasing adjacent tracks.
        for invalid in (0,19,255):
            write_port(0x49,0); write_port(0x4a,invalid); write_port(0x48,0x80)
            read_port(0x4b); heartbeat()
            assert read_port(0x48)&0x10, ("invalid sector read",invalid)
            write_port(0x49,0); write_port(0x4a,invalid); write_port(0x48,0xa0)
            write_port(0x4b,0xee); heartbeat()
            assert read_port(0x48)&0x10, ("invalid sector write",invalid)
        assert sector()==bytes([0x42])*256
        # Full malformed track: valid first sector must not be written.
        write_port(0x49,0); write_port(0x4a,1); write_port(0x48,0xf0)
        malformed=bytes([0xfe,0,0,1,1,0xf7,0xfb])+bytes([0x99])*256+bytes([0xf7])
        malformed+=bytes([0xfe,0,0,19,1,0xf7])
        for value in malformed.ljust(6272,b'\x4e'): write_port(0x4b,value)
        for _ in range(8):
            heartbeat()
            if not read_port(0x48)&1: break
        assert not read_port(0x48)&1 and read_port(0x48)&4, "malformed format must fail"
        assert sector()==bytes([0x42])*256
        # Single-sector register is retained; multi-sector read continues.
        assert read_port(0x4a)==1
        write_port(0x48,0x90)
        assert bytes(read_port(0x4b) for _ in range(256))==bytes([0x42])*256
        heartbeat()
        assert read_port(0x4a)==2 and read_port(0x48)&1
        assert bytes(read_port(0x4b) for _ in range(256))==bytes([0x42])*256
        heartbeat()
        assert read_port(0x4a)==3
        write_port(0x48,0xd0)
        assert not read_port(0x48)&1
        # A complete sector write finishes without an extra guest byte.
        write_port(0x49, 0); write_port(0x4a, 1); write_port(0x48, 0xa0)
        for _ in range(256): write_port(0x4b, 0x73)
        for _ in range(6): heartbeat()
        assert not read_port(0x48) & 5
        assert sector() == bytes([0x73])*256
        # Cancel pending mount on reset; preserve mounted media.
        poke(1, BASE); reset(); heartbeat(); poke(0xed, BASE+2)
        assert (peek(3), peek(1)) == (0, 2)
        assert sector() == bytes([0x73])*256
        request(1, 2, 1)
        assert sector() == bytes([0x31])*256
        print('PASS ' + ('MPI-routed' if via_mpi else 'direct') + ' FD502 ABI: watch, signature, selection, sector bytes, failure rollback, previous, invalid, busy defer, write completion, reset cancellation')
    finally:
        terminate()
    assert a.read_bytes() == bytes([0x31])*161280
    assert b.read_bytes() == bytes([0x73])*256 + bytes([0x42])*(161280-256)

# Separate initialization case: stale saved index, missing first entry, path
# alias and duplicate index selection. Do not depend on a manually seeded FD3.
with tempfile.TemporaryDirectory(prefix='vcc-edb-init-') as temp:
    root=pathlib.Path(temp)
    disk=root/'disk.dsk'
    disk.write_bytes(bytes([0x55])*161280)
    sub=root/'sub'; sub.mkdir()
    alias=str(sub)+r'\..\disk.dsk'
    ini=root/'test.ini'
    ini.write_text('[FD-502 AutoSequence]\nMemoryAddress=32512\nWrap=1\nPlaylistCount=3\nCurrentEntry=1\n'
        f'Entry001={root/"missing.dsk"}\nEntry002={alias}\nEntry003={disk}\n',encoding='ascii')
    if via_mpi:
        with ini.open('a',encoding='ascii') as h:
            h.write(f'\n[MPI]\nSWPOSITION=3\nSLOT4={fd502_path}\n')
    init(0,str(ini).encode('mbcs'),None,C.byref(cb))
    try:
        if via_mpi: write_port(0x7f,0xff)
        poke(0xed,BASE+2)
        assert peek(1)==2, "initialization skips missing first entry"
        assert sector()==bytes([0x55])*256
        request(3,2,3)
        assert sector()==bytes([0x55])*256
        request(2,2,2)
        print('PASS initial seed, missing entry fallback, path alias and legacy duplicate index receipt')
    finally:
        terminate()
    assert disk.read_bytes()==bytes([0x55])*161280

# Complete track formatting and multi-sector writing on independent media.
with tempfile.TemporaryDirectory(prefix='vcc-edb-format-') as temp:
    root=pathlib.Path(temp); disk=root/'format.dsk'
    disk.write_bytes(bytes([0x33])*161280)
    ini=root/'test.ini'
    ini.write_text('[FD-502 AutoSequence]\nMemoryAddress=32512\nWrap=1\nPlaylistCount=1\n'
        f'Entry001={disk}\n',encoding='ascii')
    if via_mpi:
        with ini.open('a',encoding='ascii') as h:
            h.write(f'\n[MPI]\nSWPOSITION=3\nSLOT4={fd502_path}\n')
    init(0,str(ini).encode('mbcs'),None,C.byref(cb))
    try:
        if via_mpi: write_port(0x7f,0xff)
        poke(0xed,BASE+2)
        assert peek(1)==1
        write_port(0x40,0x48); write_port(0x49,0)
        write_port(0x48,0xf0)
        track=b''.join(bytes([0xfe,0,0,i,1,0xf7,0xfb])+bytes([i])*256+bytes([0xf7])
                       for i in range(1,19))
        for value in track.ljust(6272,b'\x4e'): write_port(0x4b,value)
        for _ in range(8):
            heartbeat()
            if not read_port(0x48)&1: break
        assert not read_port(0x48)&5, "complete format failed"
        assert sector()==bytes([1])*256
        write_port(0x4a,1); write_port(0x48,0xb0)
        for i in (0x71,0x72):
            expected_sector=read_port(0x4a)+1
            for _ in range(256): write_port(0x4b,i)
            for _ in range(8):
                heartbeat()
                if read_port(0x4a)==expected_sector: break
            assert read_port(0x4a)==expected_sector and read_port(0x48)&1
        assert read_port(0x4a)==3 and read_port(0x48)&1
        write_port(0x48,0xd0)
        assert not read_port(0x48)&1
        print('PASS validated complete track format and multi-sector write')
    finally:
        terminate()
    expected=bytes([0x71])*256+bytes([0x72])*256+b''.join(bytes([i])*256 for i in range(3,19))
    assert disk.read_bytes()==expected+bytes([0x33])*(161280-4608)

# R8: actual production modal dialog, not a synthetic INI save operation.
# The direct cartridge API exposes the same menu handler used by VCC.
if not via_mpi:
    import threading
    import time
    import os
    from ctypes import wintypes as WT
    u=C.WinDLL('user32',use_last_error=True)
    enum_cb=C.WINFUNCTYPE(WT.BOOL,WT.HWND,WT.LPARAM)
    u.EnumThreadWindows.argtypes=[WT.DWORD,enum_cb,WT.LPARAM]
    u.GetWindowTextW.argtypes=[WT.HWND,WT.LPWSTR,C.c_int]
    u.GetDlgItem.argtypes=[WT.HWND,C.c_int]; u.GetDlgItem.restype=WT.HWND
    u.SendMessageTimeoutW.argtypes=[WT.HWND,WT.UINT,WT.WPARAM,WT.LPARAM,WT.UINT,WT.UINT,C.POINTER(C.c_size_t)]
    u.SendMessageTimeoutW.restype=C.c_ssize_t
    u.PostMessageW.argtypes=[WT.HWND,WT.UINT,WT.WPARAM,WT.LPARAM];u.PostMessageW.restype=WT.BOOL
    menu=bind('PakMenuItemClicked',[B])
    def msg(hwnd,code,w=0,l=0):
        result=C.c_size_t()
        assert u.SendMessageTimeoutW(hwnd,code,w,l,2,3000,C.byref(result)), 'dialog message timeout'
        return result.value
    def dialog():
        worker=threading.Thread(target=menu,args=(19,),daemon=True)
        worker.start()
        for _ in range(100):
            found=[]
            @enum_cb
            def inspect(hwnd,_):
                title=C.create_unicode_buffer(256)
                u.GetWindowTextW(hwnd,title,256)
                if title.value=='Drive 3 AutoSequence Playlist': found.append(hwnd)
                return True
            if worker.native_id: u.EnumThreadWindows(worker.native_id,inspect,0)
            if found: return worker,found[0]
            if not worker.is_alive(): break
            time.sleep(.05)
        print('FAIL actual playlist dialog unavailable or closed unexpectedly',flush=True)
        os._exit(1)
    def click(hwnd,control):
        assert u.PostMessageW(hwnd,0x111,control,0)
    def close(worker,hwnd,control):
        click(hwnd,control)
        worker.join(5)
        if worker.is_alive():
            print('FAIL modal playlist dialog did not close',flush=True);os._exit(1)
    with tempfile.TemporaryDirectory(prefix='vcc-edb-gui-') as temp:
        root=pathlib.Path(temp);a=root/'a.dsk';b=root/'b.dsk'
        a.write_bytes(bytes([0x11])*161280);b.write_bytes(bytes([0x22])*161280)
        ini=root/'test.ini'
        ini.write_text('[FD-502 AutoSequence]\nMemoryAddress=32512\nWrap=1\nPlaylistCount=2\n'
                       f'Entry001={a}\nEntry002={b}\n',encoding='ascii')
        init(0,str(ini).encode('mbcs'),None,C.byref(cb))
        try:
            poke(0xed,BASE+2); assert peek(1)==1
            worker,hwnd=dialog()
            lb=u.GetDlgItem(hwnd,1038);assert lb and msg(lb,0x18b)==2
            msg(lb,0x186,0); click(hwnd,1040) # remove from draft
            # Message queue barrier: the posted command must finish.
            for _ in range(50):
                if msg(lb,0x18b)==1: break
                time.sleep(.02)
            assert msg(lb,0x18b)==1
            close(worker,hwnd,2) # Cancel
            assert peek(2)==2 and peek(1)==1
            menu(18) # eject FD3 through actual menu command
            assert peek(1)==0
            worker,hwnd=dialog();lb=u.GetDlgItem(hwnd,1038)
            assert msg(lb,0x18b)==2
            msg(lb,0x186,1);click(hwnd,1041) # move B up
            time.sleep(.1)
            close(worker,hwnd,1) # Save, seeds empty FD3
            poke(0xed,BASE+2)
            assert peek(1)==1 and peek(2)==2 and sector()==bytes([0x22])*256
            request(2,2,2)
            assert sector()==bytes([0x11])*256
            print('PASS actual AutoSequence modal Cancel, reorder, eject and Save with FD3 initialization')
        finally:
            terminate()
        assert a.read_bytes()==bytes([0x11])*161280 and b.read_bytes()==bytes([0x22])*161280

# Blank persisted slots must never renumber later SEQ indices.
with tempfile.TemporaryDirectory(prefix='vcc-edb-hole-') as temp:
    root=pathlib.Path(temp); disk=root/'third.dsk'
    disk.write_bytes(bytes([0x61])*161280)
    ini=root/'test.ini'
    ini.write_text('[FD-502 AutoSequence]\nMemoryAddress=32512\nWrap=1\nPlaylistCount=3\n'
                   f'CurrentEntry=1\nEntry003={disk}\n',encoding='ascii')
    if via_mpi:
        with ini.open('a',encoding='ascii') as h: h.write(f'\n[MPI]\nSWPOSITION=3\nSLOT4={fd502_path}\n')
    init(0,str(ini).encode('mbcs'),None,C.byref(cb))
    try:
        if via_mpi: write_port(0x7f,0xff)
        poke(0xed,BASE+2)
        assert peek(2)==3 and peek(1)==3
        request(1,4,3); request(2,4,3); request(3,2,3)
        assert sector()==bytes([0x61])*256
        print('PASS missing INI entries preserve numbered slots and mounted media')
    finally:
        terminate()
    assert disk.read_bytes()==bytes([0x61])*161280
