#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct sqlite3 sqlite3;
typedef struct sqlite3_stmt sqlite3_stmt;

typedef int (__cdecl *open_fn)(const char *, sqlite3 **);
typedef int (__cdecl *close_fn)(sqlite3 *);
typedef const char *(__cdecl *errmsg_fn)(sqlite3 *);
typedef int (__cdecl *prepare_fn)(sqlite3 *, const char *, int, sqlite3_stmt **, const char **);
typedef int (__cdecl *step_fn)(sqlite3_stmt *);
typedef int (__cdecl *finalize_fn)(sqlite3_stmt *);
typedef int (__cdecl *column_count_fn)(sqlite3_stmt *);
typedef const char *(__cdecl *column_name_fn)(sqlite3_stmt *, int);
typedef int (__cdecl *column_type_fn)(sqlite3_stmt *, int);
typedef int64_t (__cdecl *column_int64_fn)(sqlite3_stmt *, int);
typedef double (__cdecl *column_double_fn)(sqlite3_stmt *, int);
typedef const unsigned char *(__cdecl *column_text_fn)(sqlite3_stmt *, int);
typedef const void *(__cdecl *column_blob_fn)(sqlite3_stmt *, int);
typedef int (__cdecl *column_bytes_fn)(sqlite3_stmt *, int);
typedef int (__cdecl *changes_fn)(sqlite3 *);
typedef int64_t (__cdecl *last_id_fn)(sqlite3 *);
typedef int (__cdecl *bind_count_fn)(sqlite3_stmt *);
typedef int (__cdecl *bind_index_fn)(sqlite3_stmt *, const char *);
typedef int (__cdecl *bind_null_fn)(sqlite3_stmt *, int);
typedef int (__cdecl *bind_int64_fn)(sqlite3_stmt *, int, int64_t);
typedef int (__cdecl *bind_double_fn)(sqlite3_stmt *, int, double);
typedef int (__cdecl *bind_text_fn)(sqlite3_stmt *, int, const char *, int, void (__cdecl *)(void *));
typedef int (__cdecl *get_autocommit_fn)(sqlite3 *);
typedef int (__cdecl *total_changes_fn)(sqlite3 *);
typedef int (__cdecl *error_code_fn)(sqlite3 *);
typedef int (__cdecl *busy_timeout_fn)(sqlite3 *, int);
typedef int (__cdecl *initialize_fn)(void);
typedef const char *(__cdecl *version_fn)(void);

static HMODULE sqlite_module;
static open_fn sqlite_open;
static close_fn sqlite_close;
static errmsg_fn sqlite_errmsg;
static prepare_fn sqlite_prepare;
static step_fn sqlite_step;
static finalize_fn sqlite_finalize;
static column_count_fn sqlite_column_count;
static column_name_fn sqlite_column_name;
static column_type_fn sqlite_column_type;
static column_int64_fn sqlite_column_int64;
static column_double_fn sqlite_column_double;
static column_text_fn sqlite_column_text;
static column_blob_fn sqlite_column_blob;
static column_bytes_fn sqlite_column_bytes;
static changes_fn sqlite_changes;
static last_id_fn sqlite_last_id;
static bind_count_fn sqlite_bind_count;
static bind_index_fn sqlite_bind_index;
static bind_null_fn sqlite_bind_null;
static bind_int64_fn sqlite_bind_int64;
static bind_double_fn sqlite_bind_double;
static bind_text_fn sqlite_bind_text;
static get_autocommit_fn sqlite_get_autocommit;
static total_changes_fn sqlite_total_changes;
static error_code_fn sqlite_error_code;
static busy_timeout_fn sqlite_busy_timeout;
static initialize_fn sqlite_initialize;
static version_fn sqlite_version;
static char open_error[512] = "";
static char *output;

typedef struct { char *data; size_t len; size_t cap; int failed; } buffer;

static int reserve(buffer *b, size_t more) {
    if (b->failed) return 0;
    if (b->len + more + 1 <= b->cap) return 1;
    size_t cap = b->cap ? b->cap : 512;
    while (cap < b->len + more + 1) cap *= 2;
    char *p = (char *)realloc(b->data, cap);
    if (!p) { b->failed = 1; return 0; }
    b->data = p; b->cap = cap;
    return 1;
}

static void raw_n(buffer *b, const char *s, size_t n) {
    if (reserve(b, n)) { memcpy(b->data + b->len, s, n); b->len += n; b->data[b->len] = 0; }
}

static void raw(buffer *b, const char *s) { raw_n(b, s, strlen(s)); }

static void json_string(buffer *b, const unsigned char *s, int n) {
    static const char hex[] = "0123456789abcdef";
    if (!reserve(b, (size_t)n * 6 + 2)) return;
    b->data[b->len++] = '"';
    for (int i = 0; i < n; i++) {
        unsigned char c = s ? s[i] : 0;
        if (c == '"' || c == '\\') { b->data[b->len++] = '\\'; b->data[b->len++] = (char)c; }
        else if (c < 0x20) { b->data[b->len++] = '\\'; b->data[b->len++] = 'u'; b->data[b->len++] = '0'; b->data[b->len++] = '0'; b->data[b->len++] = hex[c >> 4]; b->data[b->len++] = hex[c & 15]; }
        else b->data[b->len++] = (char)c;
    }
    b->data[b->len++] = '"'; b->data[b->len] = 0;
}

static const char *skip_ws(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void utf8_append(buffer *b, unsigned int cp) {
    if (cp <= 0x7f) { char x = (char)cp; raw_n(b, &x, 1); }
    else if (cp <= 0x7ff) { char x[2] = {(char)(0xc0 | (cp >> 6)), (char)(0x80 | (cp & 63))}; raw_n(b, x, 2); }
    else if (cp <= 0xffff) { char x[3] = {(char)(0xe0 | (cp >> 12)), (char)(0x80 | ((cp >> 6) & 63)), (char)(0x80 | (cp & 63))}; raw_n(b, x, 3); }
    else { char x[4] = {(char)(0xf0 | (cp >> 18)), (char)(0x80 | ((cp >> 12) & 63)), (char)(0x80 | ((cp >> 6) & 63)), (char)(0x80 | (cp & 63))}; raw_n(b, x, 4); }
}

static char *parse_json_string(const char **source, int *out_len) {
    const char *p = skip_ws(*source);
    if (*p != '"') return NULL;
    p++;
    buffer b = {0};
    while (*p && *p != '"') {
        if (*p != '\\') { char x = *p++; raw_n(&b, &x, 1); continue; }
        p++;
        char c = *p++;
        if (c == '"' || c == '\\' || c == '/') { char x[2] = {c, 0}; raw(&b, x); }
        else if (c == 'b') raw(&b, "\b"); else if (c == 'f') raw(&b, "\f");
        else if (c == 'n') raw(&b, "\n"); else if (c == 'r') raw(&b, "\r"); else if (c == 't') raw(&b, "\t");
        else if (c == 'u') {
            unsigned int cp = 0;
            for (int i = 0; i < 4; i++) { int h = hex_value(*p++); if (h < 0) { b.failed = 1; break; } cp = (cp << 4) | (unsigned int)h; }
            if (cp >= 0xd800 && cp <= 0xdbff && p[0] == '\\' && p[1] == 'u') {
                p += 2; unsigned int low = 0;
                for (int i = 0; i < 4; i++) { int h = hex_value(*p++); if (h < 0) { b.failed = 1; break; } low = (low << 4) | (unsigned int)h; }
                if (low >= 0xdc00 && low <= 0xdfff) cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
            }
            utf8_append(&b, cp);
        } else { b.failed = 1; break; }
    }
    if (*p != '"' || b.failed) { if (b.data) free(b.data); return NULL; }
    p++;
    if (!b.data) b.data = _strdup("");
    *source = p;
    if (out_len) *out_len = (int)b.len;
    return b.data;
}

static int bind_value(sqlite3_stmt *stmt, int index, const char **source, const char **error) {
    const char *p = skip_ws(*source);
    int rc = 0;
    if (*p == '"') {
        int value_len = 0;
        char *value = parse_json_string(&p, &value_len);
        if (!value) { *error = "Invalid string parameter"; return 1; }
        rc = sqlite_bind_text(stmt, index, value, value_len, (void (__cdecl *)(void *))-1);
        free(value);
    } else if (strncmp(p, "null", 4) == 0) { p += 4; rc = sqlite_bind_null(stmt, index); }
    else if (strncmp(p, "true", 4) == 0) { p += 4; rc = sqlite_bind_int64(stmt, index, 1); }
    else if (strncmp(p, "false", 5) == 0) { p += 5; rc = sqlite_bind_int64(stmt, index, 0); }
    else {
        const char *end_number = p;
        while ((*end_number >= '0' && *end_number <= '9') || *end_number == '-' || *end_number == '+' || *end_number == '.' || *end_number == 'e' || *end_number == 'E') end_number++;
        if (end_number == p) { *error = "SQL parameters must be strings, numbers, booleans, or none"; return 1; }
        int is_float = 0;
        for (const char *q = p; q < end_number; q++) if (*q == '.' || *q == 'e' || *q == 'E') is_float = 1;
        char *end = NULL;
        if (is_float) { double value = strtod(p, &end); rc = sqlite_bind_double(stmt, index, value); }
        else { long long value = strtoll(p, &end, 10); rc = sqlite_bind_int64(stmt, index, (int64_t)value); }
        if (end != end_number) { *error = "Invalid numeric SQL parameter"; return 1; }
        p = end;
    }
    if (rc != 0) { *error = "SQLite could not bind a SQL parameter"; return 1; }
    *source = p;
    return 0;
}

static int bind_parameters(sqlite3_stmt *stmt, const char *json, const char **error) {
    const char *p = skip_ws(json);
    int expected = sqlite_bind_count(stmt);
    if (*p == '[') {
        p++;
        int count = 0;
        p = skip_ws(p);
        while (*p && *p != ']') {
            if (count >= expected || bind_value(stmt, count + 1, &p, error)) return 1;
            count++;
            p = skip_ws(p);
            if (*p == ',') { p++; continue; }
            if (*p != ']') { *error = "Invalid parameter sequence"; return 1; }
        }
        if (*p++ != ']' || count != expected) { *error = "Incorrect number of SQL parameters"; return 1; }
    } else if (*p == '{') {
        p++;
        int count = 0;
        p = skip_ws(p);
        while (*p && *p != '}') {
            char *key = parse_json_string(&p, NULL);
            if (!key) { *error = "Invalid named parameter mapping"; return 1; }
            p = skip_ws(p);
            if (*p++ != ':') { free(key); *error = "Invalid named parameter mapping"; return 1; }
            char *name = key;
            if (*name != ':' && *name != '@' && *name != '$') {
                name = (char *)malloc(strlen(key) + 2);
                if (!name) { free(key); *error = "Out of memory"; return 1; }
                name[0] = ':'; strcpy(name + 1, key); free(key);
            }
            int index = sqlite_bind_index(stmt, name);
            free(name);
            if (!index) { *error = "Unknown named SQL parameter"; return 1; }
            if (bind_value(stmt, index, &p, error)) return 1;
            count++;
            p = skip_ws(p);
            if (*p == ',') { p++; continue; }
            if (*p != '}') { *error = "Invalid named parameter mapping"; return 1; }
        }
        if (*p++ != '}' || count != expected) { *error = "Incorrect number of SQL parameters"; return 1; }
    } else if (strncmp(p, "null", 4) != 0) { *error = "SQL parameters must be a list or dictionary"; return 1; }
    else {
        p += 4;
        if (expected != 0) { *error = "Incorrect number of SQL parameters"; return 1; }
    }
    p = skip_ws(p);
    if (*p) { *error = "Invalid trailing data in SQL parameters"; return 1; }
    return 0;
}

static int load_sqlite(void) {
    if (sqlite_module) return 1;
    HMODULE self = NULL;
    wchar_t path[MAX_PATH];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)&load_sqlite, &self)) return 0;
    DWORD n = GetModuleFileNameW(self, path, MAX_PATH);
    if (!n || n >= MAX_PATH) return 0;
    while (n && path[n - 1] != L'\\' && path[n - 1] != L'/') n--;
    if (n + 12 >= MAX_PATH) return 0;
    memcpy(path + n, L"sqlite3.dll", sizeof(L"sqlite3.dll"));
    sqlite_module = LoadLibraryW(path);
    if (!sqlite_module) { snprintf(open_error, sizeof(open_error), "Could not load SQLite runtime (Windows error %lu)", GetLastError()); return 0; }
#define LOAD(var, symbol, type) var = (type)GetProcAddress(sqlite_module, symbol); if (!var) return 0
    LOAD(sqlite_open, "sqlite3_open", open_fn); LOAD(sqlite_close, "sqlite3_close", close_fn); LOAD(sqlite_errmsg, "sqlite3_errmsg", errmsg_fn);
    LOAD(sqlite_prepare, "sqlite3_prepare_v2", prepare_fn); LOAD(sqlite_step, "sqlite3_step", step_fn); LOAD(sqlite_finalize, "sqlite3_finalize", finalize_fn);
    LOAD(sqlite_column_count, "sqlite3_column_count", column_count_fn); LOAD(sqlite_column_name, "sqlite3_column_name", column_name_fn);
    LOAD(sqlite_column_type, "sqlite3_column_type", column_type_fn); LOAD(sqlite_column_int64, "sqlite3_column_int64", column_int64_fn);
    LOAD(sqlite_column_double, "sqlite3_column_double", column_double_fn); LOAD(sqlite_column_text, "sqlite3_column_text", column_text_fn);
    LOAD(sqlite_column_blob, "sqlite3_column_blob", column_blob_fn); LOAD(sqlite_column_bytes, "sqlite3_column_bytes", column_bytes_fn);
    LOAD(sqlite_changes, "sqlite3_changes", changes_fn); LOAD(sqlite_last_id, "sqlite3_last_insert_rowid", last_id_fn);
    LOAD(sqlite_bind_count, "sqlite3_bind_parameter_count", bind_count_fn); LOAD(sqlite_bind_index, "sqlite3_bind_parameter_index", bind_index_fn);
    LOAD(sqlite_bind_null, "sqlite3_bind_null", bind_null_fn); LOAD(sqlite_bind_int64, "sqlite3_bind_int64", bind_int64_fn);
    LOAD(sqlite_bind_double, "sqlite3_bind_double", bind_double_fn); LOAD(sqlite_bind_text, "sqlite3_bind_text", bind_text_fn);
    LOAD(sqlite_get_autocommit, "sqlite3_get_autocommit", get_autocommit_fn); LOAD(sqlite_total_changes, "sqlite3_total_changes", total_changes_fn);
    LOAD(sqlite_error_code, "sqlite3_errcode", error_code_fn); LOAD(sqlite_busy_timeout, "sqlite3_busy_timeout", busy_timeout_fn);
    LOAD(sqlite_initialize, "sqlite3_initialize", initialize_fn);
    LOAD(sqlite_version, "sqlite3_libversion", version_fn);
#undef LOAD
    if (sqlite_initialize() != 0) {
        snprintf(open_error, sizeof(open_error), "SQLite initialization failed");
        return 0;
    }
    return 1;
}

__declspec(dllexport) void *noxdb_open(const char *path) {
    sqlite3 *db = NULL;
    open_error[0] = 0;
    if (!load_sqlite()) { if (!open_error[0]) strcpy(open_error, "Could not load SQLite runtime"); return NULL; }
    int rc = sqlite_open(path, &db);
    if (rc != 0) {
        snprintf(open_error, sizeof(open_error), "%s", db ? sqlite_errmsg(db) : "SQLite open failed");
        if (db) sqlite_close(db);
        return NULL;
    }
    return db;
}

__declspec(dllexport) const char *noxdb_open_error(void) { return open_error; }

__declspec(dllexport) void noxdb_close(void *handle) {
    if (handle && sqlite_close) sqlite_close((sqlite3 *)handle);
}

static const char *run_sql(void *handle, const char *sql, const char *parameters_json) {
    buffer b = {0};
    sqlite3 *db = (sqlite3 *)handle;
    if (!db || !sql) return "{\"ok\":false,\"rows\":[],\"changes\":0,\"last_insert_rowid\":0,\"error\":\"Database is closed or SQL is missing\"}";
    raw(&b, "{\"ok\":true,\"rows\":[");
    const char *cursor = sql;
    const char *custom_error = NULL;
    int error_code = 1;
    int first_row = 1;
    int columns_written = 0;
    int parameters_bound = 0;
    while (*cursor) {
        sqlite3_stmt *stmt = NULL;
        const char *tail = NULL;
        int rc = sqlite_prepare(db, cursor, -1, &stmt, &tail);
        if (rc != 0) { error_code = rc; goto error; }
        if (!stmt) { if (tail && tail > cursor) { cursor = tail; continue; } break; }
        int cols = sqlite_column_count(stmt);
        if (parameters_json) {
            if (parameters_bound) { custom_error = "Parameters can only be used with one SQL statement"; sqlite_finalize(stmt); goto error; }
            if (bind_parameters(stmt, parameters_json, &custom_error)) { error_code = sqlite_error_code(db); sqlite_finalize(stmt); goto error; }
            parameters_bound = 1;
        }
        if (!columns_written) {
            raw(&b, "],\"columns\":[");
            for (int i = 0; i < cols; i++) {
                if (i) raw(&b, ",");
                const char *name = sqlite_column_name(stmt, i);
                json_string(&b, (const unsigned char *)(name ? name : ""), (int)strlen(name ? name : ""));
            }
            raw(&b, "],\"rows\":[");
            columns_written = 1;
        }
        while ((rc = sqlite_step(stmt)) == 100) {
            if (!first_row) raw(&b, ",");
            first_row = 0;
            raw(&b, "[");
            for (int i = 0; i < cols; i++) {
                if (i) raw(&b, ",");
                int type = sqlite_column_type(stmt, i);
                if (type == 1) { char num[64]; snprintf(num, sizeof(num), "%lld", (long long)sqlite_column_int64(stmt, i)); raw(&b, num); }
                else if (type == 2) { char num[64]; snprintf(num, sizeof(num), "%.17g", sqlite_column_double(stmt, i)); raw(&b, num); }
                else if (type == 5) raw(&b, "null");
                else if (type == 4) {
                    static const char hex[] = "0123456789abcdef";
                    const unsigned char *value = (const unsigned char *)sqlite_column_blob(stmt, i);
                    int bytes = sqlite_column_bytes(stmt, i);
                    raw(&b, "\"x'");
                    for (int j = 0; j < bytes; j++) {
                        char pair[2] = {hex[value[j] >> 4], hex[value[j] & 15]};
                        if (reserve(&b, 2)) { b.data[b.len++] = pair[0]; b.data[b.len++] = pair[1]; b.data[b.len] = 0; }
                    }
                    raw(&b, "'\"");
                }
                else {
                    const unsigned char *value = sqlite_column_text(stmt, i);
                    int bytes = sqlite_column_bytes(stmt, i);
                    json_string(&b, value, bytes);
                }
            }
            raw(&b, "]");
        }
        sqlite_finalize(stmt);
        if (rc != 101) { error_code = rc; goto error; }
        if (!tail || tail <= cursor) break;
        cursor = tail;
    }
    {
        char meta[128];
        if (!columns_written) raw(&b, "],\"columns\":[],\"rows\":[");
        snprintf(meta, sizeof(meta), "],\"changes\":%d,\"last_insert_rowid\":%lld,\"in_transaction\":%s,\"total_changes\":%d,\"error\":null}", sqlite_changes(db), (long long)sqlite_last_id(db), sqlite_get_autocommit(db) ? "false" : "true", sqlite_total_changes(db));
        raw(&b, meta);
    }
    goto done;
error:
    if (b.data) { free(b.data); b.data = NULL; b.len = b.cap = 0; b.failed = 0; }
    raw(&b, "{\"ok\":false,\"rows\":[],\"columns\":[],\"changes\":0,\"last_insert_rowid\":0,\"error_code\":");
    { char code[32]; snprintf(code, sizeof(code), "%d,\"error\":", error_code); raw(&b, code); }
    const char *message = custom_error ? custom_error : sqlite_errmsg(db);
    json_string(&b, (const unsigned char *)(message ? message : "SQLite error"), (int)strlen(message ? message : "SQLite error"));
    raw(&b, "}");
done:
    if (b.failed) { if (b.data) free(b.data); return "{\"ok\":false,\"rows\":[],\"changes\":0,\"last_insert_rowid\":0,\"error\":\"Out of memory\"}"; }
    free(output); output = b.data;
    return output ? output : "{}";
}

__declspec(dllexport) const char *noxdb_exec(void *handle, const char *sql) {
    return run_sql(handle, sql, NULL);
}

__declspec(dllexport) const char *noxdb_exec_params(void *handle, const char *sql, const char *parameters_json) {
    return run_sql(handle, sql, parameters_json ? parameters_json : "null");
}

__declspec(dllexport) int noxdb_in_transaction(void *handle) {
    return handle && sqlite_get_autocommit ? !sqlite_get_autocommit((sqlite3 *)handle) : 0;
}

__declspec(dllexport) int noxdb_total_changes(void *handle) {
    return handle && sqlite_total_changes ? sqlite_total_changes((sqlite3 *)handle) : 0;
}

__declspec(dllexport) int noxdb_busy_timeout(void *handle, int milliseconds) {
    return handle && sqlite_busy_timeout ? sqlite_busy_timeout((sqlite3 *)handle, milliseconds) : 21;
}

__declspec(dllexport) const char *noxdb_sqlite_version(void) {
    return load_sqlite() ? sqlite_version() : "unknown";
}
