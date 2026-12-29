void* noxdb_open(const char* path);
const char* noxdb_open_error(void);
const char* noxdb_exec(void* db, const char* sql);
const char* noxdb_exec_params(void* db, const char* sql, const char* parameters_json);
int noxdb_in_transaction(void* db);
int noxdb_total_changes(void* db);
int noxdb_busy_timeout(void* db, int milliseconds);
const char* noxdb_sqlite_version(void);
void noxdb_close(void* db);
