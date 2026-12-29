# Native bridge

`noxdb_native.dll` exports a small C interface over SQLite. `noxdb.c` dynamically loads the adjacent `sqlite3.dll`, so the bridge does not include Nox headers or link against Nox internals. The Nox module loads the C header with the public `clib` FFI.

The checked-in DLLs target Windows x64. To rebuild the bridge with MinGW GCC from this directory:

```powershell
gcc -shared -O2 -o noxdb_native.dll noxdb.c
```

Keep a compatible SQLite runtime named `sqlite3.dll` beside `noxdb_native.dll`. For other operating systems, build the same exported C interface as a shared library and adapt the platform loading code in `noxdb.c`.
