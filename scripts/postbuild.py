#!/usr/bin/env python3
"""Finish the Bloodroot executable after `blood build`.

1. Marks the PE as a Windows GUI program (subsystem 2), so starting the app
   does not open an extra console window. The CLI commands keep working when
   stdout/stderr are redirected or inherited from a terminal.
2. Embeds packaging/AppIcon.ico as the executable's icon resource (group icon
   id 1): Explorer shows it and native/win_icon.c loads it for the window.

Usage: scripts/postbuild.py dist/bloodroot.exe
"""
import ctypes
import os
import struct
import sys

PE_SUBSYSTEM_OFFSET = 0x5C  # e_lfanew + PE signature + COFF header + OptionalHeader.Subsystem
IMAGE_SUBSYSTEM_WINDOWS_GUI = 2
IMAGE_SUBSYSTEM_WINDOWS_CUI = 3
RT_ICON = 3
RT_GROUP_ICON = 14
GROUP_ICON_ID = 1
RT_RCDATA = 10
HOOK_DLL_ID = 101
LOAD_LIBRARY_AS_DATAFILE = 0x2


def patch_subsystem(path):
    with open(path, "r+b") as exe:
        dos = exe.read(0x40)
        if len(dos) < 0x40 or dos[:2] != b"MZ":
            raise SystemExit(f"{path} is not a PE executable")
        pe = struct.unpack_from("<I", dos, 0x3C)[0]
        exe.seek(pe)
        if exe.read(4) != b"PE\0\0":
            raise SystemExit(f"{path} has no PE signature")
        exe.seek(pe + PE_SUBSYSTEM_OFFSET)
        current = struct.unpack("<H", exe.read(2))[0]
        if current == IMAGE_SUBSYSTEM_WINDOWS_GUI:
            return "gui (already)"
        if current != IMAGE_SUBSYSTEM_WINDOWS_CUI:
            raise SystemExit(f"{path} has unexpected PE subsystem {current}")
        exe.seek(pe + PE_SUBSYSTEM_OFFSET)
        exe.write(struct.pack("<H", IMAGE_SUBSYSTEM_WINDOWS_GUI))
        return "console -> gui"


def read_subsystem(path):
    with open(path, "rb") as exe:
        dos = exe.read(0x40)
        if len(dos) < 0x40 or dos[:2] != b"MZ":
            raise SystemExit(f"{path} is not a PE executable")
        pe = struct.unpack_from("<I", dos, 0x3C)[0]
        exe.seek(pe)
        if exe.read(4) != b"PE\0\0":
            raise SystemExit(f"{path} has no PE signature")
        exe.seek(pe + PE_SUBSYSTEM_OFFSET)
        return struct.unpack("<H", exe.read(2))[0]


def verify_exe(path):
    """Fail closed when a release/installer EXE skipped postbuild."""
    if not os.path.isfile(path):
        raise SystemExit(f"missing {path}; build it first")
    errors = []
    if read_subsystem(path) != IMAGE_SUBSYSTEM_WINDOWS_GUI:
        errors.append("subsystem is not Windows GUI (console window would open)")
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    k32.LoadLibraryExW.argtypes = [ctypes.c_wchar_p, ctypes.c_void_p, ctypes.c_uint]
    k32.LoadLibraryExW.restype = ctypes.c_void_p
    k32.FindResourceW.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p]
    k32.FindResourceW.restype = ctypes.c_void_p
    k32.SizeofResource.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
    k32.SizeofResource.restype = ctypes.c_uint
    k32.FreeLibrary.argtypes = [ctypes.c_void_p]
    h = k32.LoadLibraryExW(os.path.abspath(path), None, LOAD_LIBRARY_AS_DATAFILE)
    icon_size = 0
    hook_size = 0
    if not h:
        errors.append("could not read PE resources")
    else:
        try:
            group = k32.FindResourceW(h, ctypes.c_void_p(GROUP_ICON_ID), ctypes.c_void_p(RT_GROUP_ICON))
            if not group:
                errors.append(f"missing embedded icon (RT_GROUP_ICON id {GROUP_ICON_ID})")
            else:
                icon_size = k32.SizeofResource(h, group)
                if icon_size <= 0:
                    errors.append("embedded icon resource is empty")
            hook = k32.FindResourceW(h, ctypes.c_void_p(HOOK_DLL_ID), ctypes.c_void_p(RT_RCDATA))
            if not hook:
                errors.append(f"missing embedded Explorer hook (RT_RCDATA id {HOOK_DLL_ID})")
            else:
                hook_size = k32.SizeofResource(h, hook)
                if hook_size < 100_000:
                    errors.append(f"embedded Explorer hook looks truncated ({hook_size} bytes)")
        finally:
            k32.FreeLibrary(h)
    if errors:
        raise SystemExit("postbuild check failed: " + "; ".join(errors))
    print(f"postbuild check: GUI subsystem, icon group ({icon_size} bytes) and hook payload ({hook_size} bytes) present")


def read_ico(path):
    raw = open(path, "rb").read()
    reserved, kind, count = struct.unpack_from("<HHH", raw, 0)
    if reserved != 0 or kind != 1 or count == 0:
        raise SystemExit(f"{path} is not a Windows icon")
    images = []
    for i in range(count):
        width, height, colors, unused, planes, bits, size, offset = struct.unpack_from("<BBBBHHII", raw, 6 + 16 * i)
        if offset + size > len(raw):
            raise SystemExit(f"{path} has a truncated image")
        images.append((width, height, colors, unused, planes, bits, raw[offset:offset + size]))
    return images


def embed_icon(path, images):
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    k32.BeginUpdateResourceW.argtypes = [ctypes.c_wchar_p, ctypes.c_bool]
    k32.BeginUpdateResourceW.restype = ctypes.c_void_p
    k32.UpdateResourceW.argtypes = [
        ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p,
        ctypes.c_ushort, ctypes.c_void_p, ctypes.c_uint,
    ]
    k32.UpdateResourceW.restype = ctypes.c_bool
    k32.EndUpdateResourceW.argtypes = [ctypes.c_void_p, ctypes.c_bool]
    k32.EndUpdateResourceW.restype = ctypes.c_bool

    update = k32.BeginUpdateResourceW(os.path.abspath(path), False)
    if not update:
        raise OSError(ctypes.get_last_error(), "BeginUpdateResourceW failed")
    ok = False
    try:
        group = bytearray(struct.pack("<HHH", 0, 1, len(images)))
        for index, (width, height, colors, unused, planes, bits, blob) in enumerate(images):
            icon_id = index + 1
            data = ctypes.create_string_buffer(blob, len(blob))
            if not k32.UpdateResourceW(update, RT_ICON, icon_id, 0, data, len(blob)):
                raise OSError(ctypes.get_last_error(), "UpdateResourceW(RT_ICON) failed")
            group += struct.pack("<BBBBHHIH", width, height, colors, unused, planes, bits, len(blob), icon_id)
        data = ctypes.create_string_buffer(bytes(group), len(group))
        if not k32.UpdateResourceW(update, RT_GROUP_ICON, GROUP_ICON_ID, 0, data, len(group)):
            raise OSError(ctypes.get_last_error(), "UpdateResourceW(RT_GROUP_ICON) failed")
        if not k32.EndUpdateResourceW(update, False):
            raise OSError(ctypes.get_last_error(), "EndUpdateResourceW failed")
        ok = True
    finally:
        if not ok:
            k32.EndUpdateResourceW(update, True)


def embed_payload(path, resource_id, blob):
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    k32.BeginUpdateResourceW.argtypes = [ctypes.c_wchar_p, ctypes.c_bool]
    k32.BeginUpdateResourceW.restype = ctypes.c_void_p
    k32.UpdateResourceW.argtypes = [
        ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p,
        ctypes.c_ushort, ctypes.c_void_p, ctypes.c_uint,
    ]
    k32.UpdateResourceW.restype = ctypes.c_bool
    k32.EndUpdateResourceW.argtypes = [ctypes.c_void_p, ctypes.c_bool]
    k32.EndUpdateResourceW.restype = ctypes.c_bool
    update = k32.BeginUpdateResourceW(os.path.abspath(path), False)
    if not update:
        raise OSError(ctypes.get_last_error(), "BeginUpdateResourceW failed")
    ok = False
    try:
        data = ctypes.create_string_buffer(blob, len(blob))
        if not k32.UpdateResourceW(update, RT_RCDATA, resource_id, 0, data, len(blob)):
            raise OSError(ctypes.get_last_error(), "UpdateResourceW(RT_RCDATA) failed")
        if not k32.EndUpdateResourceW(update, False):
            raise OSError(ctypes.get_last_error(), "EndUpdateResourceW failed")
        ok = True
    finally:
        if not ok:
            k32.EndUpdateResourceW(update, True)


def main():
    raw_args = sys.argv[1:]
    check = "--check" in raw_args
    args = [a for a in raw_args if a != "--check"]
    exe = args[0] if args else os.path.join("dist", "bloodroot.exe")
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    if check:
        verify_exe(exe)
        return
    ico = os.path.join(root, "packaging", "AppIcon.ico")
    hook_dll = os.path.join(root, "dist", "BloodrootExplorerHook.dll")
    if not os.path.isfile(exe):
        raise SystemExit(f"missing {exe}; build it first")
    if not os.path.isfile(ico):
        raise SystemExit(f"missing {ico}; run scripts/make-icon.py packaging")
    if not os.path.isfile(hook_dll):
        raise SystemExit(f"missing {hook_dll}; run scripts/build-explorer-hook.ps1 first")
    images = read_ico(ico)
    subsystem = patch_subsystem(exe)
    embed_icon(exe, images)
    hook_blob = open(hook_dll, "rb").read()
    embed_payload(exe, HOOK_DLL_ID, hook_blob)
    print(f"postbuild: subsystem {subsystem}; embedded {len(images)} icon sizes from {os.path.basename(ico)} and {len(hook_blob)} bytes from {os.path.basename(hook_dll)}")


if __name__ == "__main__":
    main()
