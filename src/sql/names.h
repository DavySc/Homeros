/* The names a connection's server knows, for completion (sql_catalog):
   the queries that ask for them, and their answers kept packed. */
#ifndef SQL_NAMES_H
#define SQL_NAMES_H
#include "sql.h"
#include "str.h"

/* s: an object after the other, each its kind, then schema, name and type,
   NUL-ended, then its parts, each its kind, name and type; at: where each
   object starts, as size_t */
typedef struct { Str s, at; } Names;
/* Query i for a server of db_open's kind (schema: Db2 for i's, a literal),
   NULL past the last; the first answers what completion cannot do without,
   one that fails after it costs only its own names. */
const char *names_query(int kind, int i, const char *schema);
/* What a database made up for a query must respect (same.c), for the tables
   and views named in %s (literals): rows of k t n a b c, t the table: 1 its
   schema, its name, 1 when its name alone finds it; 2 column n, its name and
   its type; 3 unique key n has column a; 4 foreign key n has column a, which
   is table b's column c.  DB_TDS's and DB_PG's only. */
extern const char *const names_keys[];
/* The rows of a query's answer (a client's text, changed in place) added
   to n; 0 ok, -1 out of memory. */
int  names_take(Names *n, Str *out);
/* Object i of n; 0 when there is none */
int  names_at(const Names *n, size_t i, SqlName *o);
/* fn gets each object of n named name (NULL: each object alone) and after
   it its parts; returns how many it got */
int  names_each(const Names *n, const char *name, void (*fn)(void *ctx, const SqlName *o), void *ctx);
void names_free(Names *n);
/* a column's or parameter's type as Db2 for i's catalog gives it */
#define D2TYPE "DATA_TYPE || CASE WHEN DATA_TYPE IN ('DECIMAL', 'NUMERIC') THEN '(' || VARCHAR(NUMERIC_PRECISION) || ',' || VARCHAR(NUMERIC_SCALE) || ')' WHEN CHARACTER_MAXIMUM_LENGTH > 0 THEN '(' || VARCHAR(CHARACTER_MAXIMUM_LENGTH) || ')' ELSE '' END"
#endif
