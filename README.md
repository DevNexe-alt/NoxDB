# NoxDB

NoxDB gives Nox programs direct access to the SQLite database engine. It passes SQL to SQLite unchanged, so tables, indexes, joins, transactions, triggers, views, and SQL functions are handled by SQLite itself. Nox does not need a SQL parser or SQL runtime built in.

```nox
connect NoxDB

db = NoxDB.open("app.db", timeout=5)
db.execute("CREATE TABLE IF NOT EXISTS users (id INTEGER PRIMARY KEY, name TEXT)")
cur = db.execute("INSERT INTO users (name) VALUES (?)", ["Ada"])
display(cur.lastrowid)

cur = db.execute("SELECT id, name FROM users WHERE name = :name", {"name": "Ada"})
display(cur.fetchone())
db.close()
```

The connection factory is `NoxDB.open(path, timeout=5)`; `connect` is a reserved Nox keyword. Relative database paths are resolved against the directory of the running `.nox` script, matching NoxWeb's application path behavior. Absolute paths and `":memory:"` keep their usual meaning. It configures SQLite's busy timeout in seconds. The module exposes DB‑API constants `apilevel`, `threadsafety`, `paramstyle`, `sqlite_version`, and `sqlite_version_info`. Connections expose `cursor()`, `execute(sql, parameters)`, `executemany(sql, parameter_sets)`, `executescript(sql)`, `commit()`, `rollback()`, `close()`, and the `in_transaction` and `total_changes` attributes. Cursors expose `execute`, `executemany`, `fetchone`, `fetchmany`, `fetchall`, `close`, `description`, `rowcount`, `lastrowid`, and `arraysize`.

Parameters can be a list for `?` placeholders or a dictionary for `:name`, `@name`, and `$name` placeholders. They are bound by SQLite, so values are not interpolated into SQL text. Rows are tuples by default, like Python `sqlite3`. Set `db.row_factory = NoxDB.Row` for index and column-name lookup, or set it to `NoxDB.dict_row` for dictionaries. Cursors copy the connection's current row factory when created. `description` contains seven-item tuples with the column name followed by six `none` values.

NoxDB defines the DB‑API exception hierarchy (`Warning`, `Error`, `InterfaceError`, `DatabaseError`, `DataError`, `OperationalError`, `IntegrityError`, `InternalError`, `ProgrammingError`, and `NotSupportedError`) using Nox's general user-defined exception support. `executemany` runs its statements inside a transaction when no transaction is already active. A failure rolls back that batch. Use `commit()` and `rollback()` for explicit transaction control. `with db as connection:` commits on normal exit and rolls back if an exception escapes the block.

NoxDB currently includes a Windows x64 SQLite runtime and native bridge. The C bridge source is in `native/noxdb.c`. NoxDB uses Nox's public `clib` FFI to load that bridge; it does not call private interpreter APIs or depend on SQL support inside Nox. Python-specific adapters/converters, backup, and incremental blob handles are not implemented yet.
