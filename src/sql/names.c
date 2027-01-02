#include "names.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "db.h"

/* Each query gives schema, name, kind, part kind, part and type, in order:
   an object's rows together, its parts in theirs, one row with no part when
   it has none.  A column's type ends in " generated" where only the server
   fills it (snip.c's '*' leaves those out).  Capitals, for a
   case-sensitive SQL Server database. */

/* sys's types as SSMS writes them (nchar's length is in bytes) */
#define MS_TYPE "TYPE_NAME(q.u) + CASE WHEN q.u IN (165, 167, 173, 175) THEN '(' + CASE q.l WHEN -1 THEN 'max' ELSE CAST(q.l AS varchar) END + ')'" \
	" WHEN q.u IN (231, 239) THEN '(' + CASE q.l WHEN -1 THEN 'max' ELSE CAST(q.l / 2 AS varchar) END + ')'" \
	" WHEN q.u IN (106, 108) THEN '(' + CAST(q.r AS varchar) + ', ' + CAST(q.e AS varchar) + ')' WHEN q.u IN (41, 42, 43) THEN '(' + CAST(q.e AS varchar) + ')' ELSE '' END" \
	" + CASE q.z WHEN 0 THEN ' not null' ELSE '' END + CASE q.g WHEN 1 THEN ' generated' ELSE '' END"
#define MS_OBJ(all) "SELECT SCHEMA_NAME(o.schema_id) s, o.name t, CASE WHEN o.type IN ('P', 'PC', 'X') THEN 'P' WHEN o.type IN ('FN', 'FS', 'AF') THEN 'S'" \
	" WHEN o.type IN ('IF', 'TF', 'FT') THEN 'F' WHEN o.type = 'V' THEN 'V' WHEN o.type = 'SO' THEN 'Q' ELSE 'T' END k, ISNULL(q.p, '') p, ISNULL(q.c, '') c, ISNULL(" MS_TYPE ", '') d, q.n" \
	" FROM sys." all "objects o OUTER APPLY (SELECT CASE a.parameter_id WHEN 0 THEN 'r' ELSE 'p' END p, a.name c, a.user_type_id u, a.max_length l, a.precision r, a.scale e, 1 z, 0 g, a.parameter_id - 9999 n" \
	" FROM sys." all "parameters a WHERE a.object_id = o.object_id" \
	" UNION ALL SELECT 'c', c.name, c.user_type_id, c.max_length, c.precision, c.scale, c.is_nullable, CASE WHEN c.is_identity = 1 OR c.is_computed = 1 OR c.user_type_id = 189 OR c.user_type_id = 42 AND COLUMNPROPERTY(o.object_id, c.name, 'GeneratedAlwaysType') > 0 THEN 1 ELSE 0 END, c.column_id FROM sys." all "columns c WHERE c.object_id = o.object_id) q" \
	" WHERE o.type IN ('U', 'V', 'P', 'PC', 'X', 'FN', 'FS', 'AF', 'IF', 'TF', 'FT', 'SO')"
static const char *const ms[] = {
	"SELECT s, t, k, p, c, d FROM (" MS_OBJ("")
	" UNION ALL SELECT SCHEMA_NAME(schema_id), name, 'Y', 'r', '', base_object_name, 0 FROM sys.synonyms"
	" UNION ALL SELECT SCHEMA_NAME(schema_id), name, 'U', '', '', '', 0 FROM sys.types WHERE is_user_defined = 1"
	" UNION ALL SELECT '', SCHEMA_NAME(), 'H', '', '', '', 0"
	" UNION ALL SELECT '', name COLLATE DATABASE_DEFAULT, 'D', '', '', '', 0 FROM sys.databases"   /* a database's own collation is not the server's */
	") x ORDER BY s, t, k, n",
	"SELECT s, t, k, p, c, d FROM (" MS_OBJ("all_") " AND o.is_ms_shipped = 1 AND o.schema_id IN (SCHEMA_ID('sys'), SCHEMA_ID('INFORMATION_SCHEMA'))) x ORDER BY s, t, k, n",
};

/* the columns no INSERT may set, as sql.c's PGIN; identities came with
   version 10, generated columns with 12 */
#define PG_GEN "(a.atthasdef OR a.attnotnull) AND concat(to_jsonb(a)->>'attidentity', to_jsonb(a)->>'attgenerated') NOT IN ('', 'd')"
#define PG_REL(which) "SELECT n.nspname::text s, c.relname::text t, CASE relkind WHEN 'S' THEN 'Q' WHEN 'v' THEN 'V' WHEN 'm' THEN 'V' ELSE 'T' END k, CASE WHEN a.attnum IS NULL THEN '' ELSE 'c' END p," \
	" coalesce(a.attname::text, '') c, coalesce(format_type(a.atttypid, a.atttypmod) || CASE WHEN a.attnotnull THEN ' not null' ELSE '' END || CASE WHEN " PG_GEN " THEN ' generated' ELSE '' END, '') d, 0::bigint o, coalesce(a.attnum, 0)::int i" \
	" FROM pg_catalog.pg_class c JOIN pg_catalog.pg_namespace n ON n.oid = c.relnamespace" \
	" LEFT JOIN pg_catalog.pg_attribute a ON a.attrelid = c.oid AND a.attnum > 0 AND NOT a.attisdropped AND c.relkind <> 'S'" \
	" WHERE c.relkind IN ('r', 'p', 'v', 'm', 'f', 'S') AND n.nspname " which " ('pg_catalog', 'information_schema') AND n.nspname !~ '^pg_(toast|temp)'"
static const char *const pg[] = {
	"SELECT s, t, k, p, c, d FROM (" PG_REL("NOT IN")
	/* a routine: its arguments, its OUT and TABLE ones columns, and the
	   columns of the row type it returns; prokind came with version 11 */
	" UNION ALL SELECT s, t, k, CASE WHEN x.i IS NULL THEN '' ELSE x.p END, coalesce(x.c, ''), coalesce(x.d, ''), o, coalesce(x.i, 0) FROM (SELECT n.nspname::text s, p.proname::text t, p.oid::bigint o, p.*,"
	" CASE WHEN to_jsonb(p)->>'prokind' = 'p' THEN 'P' WHEN p.proretset THEN 'F' ELSE 'S' END k FROM pg_catalog.pg_proc p JOIN pg_catalog.pg_namespace n ON n.oid = p.pronamespace"
	" WHERE n.nspname NOT IN ('pg_catalog', 'information_schema') AND n.nspname !~ '^pg_(toast|temp)') f LEFT JOIN LATERAL ("
	"SELECT CASE WHEN f.proargmodes[i] = 't' OR (f.proargmodes[i] = 'o' AND f.k <> 'P') THEN 'c' ELSE 'p' END p, coalesce(f.proargnames[i], '') c, format_type(y, NULL) d, i::int i"
	" FROM unnest(coalesce(f.proallargtypes, f.proargtypes::oid[])) WITH ORDINALITY u(y, i)"
	" UNION ALL SELECT 'r', '', pg_catalog.pg_get_function_result(f.o::oid), 0 WHERE f.k = 'S'"
	" UNION ALL SELECT 'c', a.attname::text, format_type(a.atttypid, a.atttypmod), 1000 + a.attnum FROM pg_catalog.pg_type y JOIN pg_catalog.pg_attribute a ON a.attrelid = y.typrelid"
	" WHERE f.k = 'F' AND y.oid = f.prorettype AND a.attnum > 0 AND NOT a.attisdropped) x ON true"
	" UNION ALL SELECT n.nspname::text, y.typname::text, 'U', '', '', '', 0, 0 FROM pg_catalog.pg_type y JOIN pg_catalog.pg_namespace n ON n.oid = y.typnamespace"
	" LEFT JOIN pg_catalog.pg_class c ON c.oid = y.typrelid WHERE (y.typtype IN ('e', 'd', 'r') OR c.relkind = 'c') AND n.nspname NOT IN ('pg_catalog', 'information_schema') AND n.nspname !~ '^pg_(toast|temp)'"
	" UNION ALL SELECT '', h::text, 'H', '', '', '', 0, 0 FROM unnest(current_schemas(false)) h"
	" UNION ALL SELECT '', datname::text, 'D', '', '', '', 0, 0 FROM pg_catalog.pg_database WHERE datallowconn AND NOT datistemplate) x ORDER BY s, t, k, o, i",
	"SELECT s, t, k, p, c, d FROM (" PG_REL("IN") ") x ORDER BY s, t, k, o, i",
	/* the functions a query calls: not those behind an operator, a type, a
	   cast, an index or an aggregate, nor on internal types */
	"SELECT DISTINCT '', p.proname::text, CASE WHEN p.proretset THEN 'f' ELSE 'B' END, '', '', '' FROM pg_catalog.pg_proc p WHERE p.pronamespace = 'pg_catalog'::regnamespace AND p.proname !~ '^(pg_stat_get|binary_upgrade|RI_FKey|_)|(_send|_recv|typmodin|typmodout)$'"
	" AND NOT (p.prorettype::regtype::text ~ '^(internal|cstring|trigger|event_trigger|.*_handler)$' OR 'internal'::regtype = ANY (p.proargtypes) OR 'cstring'::regtype = ANY (p.proargtypes))"
	" AND p.oid NOT IN (SELECT oprcode FROM pg_operator) AND p.oid NOT IN (SELECT amproc FROM pg_amproc) AND p.oid NOT IN (SELECT castfunc FROM pg_cast)"
	" AND p.oid NOT IN (SELECT aggtransfn FROM pg_aggregate) AND p.oid NOT IN (SELECT aggfinalfn FROM pg_aggregate) AND p.oid NOT IN (SELECT oprrest FROM pg_operator) AND p.oid NOT IN (SELECT oprjoin FROM pg_operator) ORDER BY 2",
};

/* Oracle: the login's schema and those Oracle does not maintain; a
   package's routine is an object of the "schema" the package's name is,
   as a query writes it; of Oracle's own packages the ones people call */
#define ORA_OWN(o) "(" o " = USER OR " o " NOT IN (SELECT username FROM all_users WHERE oracle_maintained = 'Y'))"
#define ORA_TYPE "CASE WHEN data_type IN ('VARCHAR2', 'NVARCHAR2', 'CHAR', 'NCHAR') THEN data_type || '(' || char_length || ')' WHEN data_type = 'RAW' THEN 'RAW(' || data_length || ')'" \
	" WHEN data_type = 'NUMBER' AND data_precision IS NOT NULL THEN 'NUMBER(' || data_precision || CASE WHEN data_scale <> 0 THEN ',' || data_scale END || ')' ELSE data_type END"
static const char *const ora[] = {
	"SELECT s, t, k, p, c, d FROM (SELECT owner s, table_name t, 'T' k, 'c' p, column_name c, " ORA_TYPE " || CASE nullable WHEN 'N' THEN ' not null' END || CASE WHEN identity_column = 'YES' OR virtual_column = 'YES' THEN ' generated' END d, column_id n FROM all_tab_cols WHERE user_generated = 'YES' AND " ORA_OWN("owner")
	" UNION ALL SELECT ' ', SYS_CONTEXT('USERENV', 'CURRENT_SCHEMA'), 'H', ' ', ' ', ' ', 0 FROM dual) ORDER BY s, t, k, n",
	"SELECT s, t, k, p, c, d FROM (SELECT NVL2(p.procedure_name, p.object_name, p.owner) s, NVL(p.procedure_name, p.object_name) t, CASE WHEN p.object_type = 'PACKAGE' AND p.procedure_name IS NULL THEN 'G'"
	" WHEN MIN(a.position) OVER (PARTITION BY p.object_id, p.subprogram_id) = 0 THEN 'S' ELSE 'P' END k, CASE WHEN a.position = 0 THEN 'r' WHEN a.argument_name IS NULL THEN ' ' ELSE 'p' END p,"
	" NVL(a.argument_name, ' ') c, NVL(a.data_type, ' ') d, p.subprogram_id v, a.sequence n FROM all_procedures p LEFT JOIN all_arguments a ON a.object_id = p.object_id AND a.subprogram_id = p.subprogram_id AND a.data_level = 0"
	" WHERE p.object_type IN ('PROCEDURE', 'FUNCTION', 'PACKAGE') AND (" ORA_OWN("p.owner")
	" OR p.owner = 'SYS' AND p.object_name IN ('DBMS_APPLICATION_INFO', 'DBMS_CRYPTO', 'DBMS_JOB', 'DBMS_LOB', 'DBMS_LOCK', 'DBMS_METADATA', 'DBMS_OUTPUT', 'DBMS_RANDOM', 'DBMS_SCHEDULER', 'DBMS_SESSION',"
	" 'DBMS_SQL', 'DBMS_STATS', 'DBMS_UTILITY', 'DBMS_XPLAN', 'UTL_FILE', 'UTL_HTTP', 'UTL_MATCH', 'UTL_RAW'))"
	" UNION ALL SELECT owner, synonym_name, 'Y', 'r', ' ', CASE WHEN table_owner IS NULL THEN '' ELSE table_owner || '.' END || table_name, 0, 0 FROM all_synonyms WHERE " ORA_OWN("owner") " AND owner <> 'PUBLIC'"
	" UNION ALL SELECT owner, type_name, 'U', ' ', ' ', ' ', 0, 0 FROM all_types WHERE owner IS NOT NULL AND " ORA_OWN("owner")
	" UNION ALL SELECT sequence_owner, sequence_name, 'Q', ' ', ' ', ' ', 0, 0 FROM all_sequences WHERE " ORA_OWN("sequence_owner") ") ORDER BY s, t, k, v, n",
	/* what STANDARD declares, and the dictionary's views */
	("SELECT DISTINCT ' ', procedure_name, 'B', ' ', ' ', ' ' FROM all_procedures WHERE owner = 'SYS' AND object_name = 'STANDARD' AND REGEXP_LIKE(procedure_name, '^[A-Z][A-Z0-9_]*$') AND procedure_name NOT LIKE 'SYS$%'"
	" UNION ALL SELECT 'SYS', table_name, 'V', ' ', ' ', ' ' FROM dictionary WHERE table_name NOT LIKE 'GV$%' AND table_name NOT LIKE 'CDB@_%' ESCAPE '@' ORDER BY 1, 2"),
};

/* Db2 for i (QSYS2, IBM's SQL reference): the default schema's only, as
   QSYS2 holds every library's; %s its literal */
#define D2_COL D2TYPE " || CASE IS_NULLABLE WHEN 'N' THEN ' not null' ELSE '' END || CASE WHEN HAS_DEFAULT IN ('N', 'Y') THEN '' ELSE ' generated' END"
static const char *const db2[] = {
	"SELECT TABLE_SCHEMA, TABLE_NAME, 'T', 'c', COLUMN_NAME, " D2_COL " FROM QSYS2.SYSCOLUMNS WHERE TABLE_SCHEMA = %s ORDER BY 1, 2, ORDINAL_POSITION",
	"SELECT R.ROUTINE_SCHEMA, R.ROUTINE_NAME, CASE WHEN R.ROUTINE_TYPE = 'PROCEDURE' THEN 'P' WHEN R.FUNCTION_TYPE = 'T' THEN 'F' ELSE 'S' END,"
	" CASE WHEN A.PARAMETER_NAME IS NULL THEN '' WHEN COALESCE(A.ROW_TYPE, 'P') = 'P' THEN 'p' ELSE 'c' END, COALESCE(A.PARAMETER_NAME, ''), COALESCE(" D2TYPE ", '')"
	" FROM QSYS2.SYSROUTINES R LEFT JOIN QSYS2.SYSPARMS A ON A.SPECIFIC_SCHEMA = R.SPECIFIC_SCHEMA AND A.SPECIFIC_NAME = R.SPECIFIC_NAME WHERE R.ROUTINE_SCHEMA = %s ORDER BY 1, 2, 3, R.SPECIFIC_NAME, A.ORDINAL_POSITION",
};

const char *const names_keys[] = {
	/* an alias type (CREATE TYPE, PostgreSQL's CREATE DOMAIN) as the type it
	   is of: CAST takes no other on SQL Server */
	[DB_TDS] = "WITH o AS (SELECT * FROM sys.objects WHERE type IN ('U', 'V') AND name IN (%s))"
	" SELECT k, t, n, a, b, c FROM (SELECT 1 k, object_id t, 0 n, SCHEMA_NAME(schema_id) a, name b, CASE OBJECT_ID(QUOTENAME(name)) WHEN object_id THEN 1 ELSE 0 END c, 0 i FROM o"
	" UNION ALL SELECT 2, q.t, q.i, q.c, " MS_TYPE ", 0, 0 FROM (SELECT object_id t, column_id i, name c, CASE WHEN user_type_id < 257 THEN user_type_id ELSE system_type_id END u, max_length l, precision r, scale e, is_nullable z, 0 g"
	" FROM sys.columns WHERE object_id IN (SELECT object_id FROM o)) q"
	" UNION ALL SELECT 3, i.object_id, i.index_id, CAST(c.column_id AS varchar), '', 1, c.key_ordinal FROM sys.indexes i JOIN sys.index_columns c ON c.object_id = i.object_id AND c.index_id = i.index_id"
	" WHERE i.is_unique = 1 AND i.has_filter = 0 AND i.is_disabled = 0 AND c.key_ordinal > 0 AND i.object_id IN (SELECT object_id FROM o)"
	" UNION ALL SELECT 4, parent_object_id, constraint_object_id, CAST(parent_column_id AS varchar), CAST(referenced_object_id AS varchar), referenced_column_id, constraint_column_id FROM sys.foreign_key_columns"
	" WHERE parent_object_id IN (SELECT object_id FROM o) AND referenced_object_id IN (SELECT object_id FROM o)) x ORDER BY k, t, n, i",
	[DB_PG] = "WITH o AS (SELECT c.oid, c.relname, n.nspname FROM pg_catalog.pg_class c JOIN pg_catalog.pg_namespace n ON n.oid = c.relnamespace WHERE c.relkind IN ('r', 'p', 'v', 'm', 'f') AND c.relname IN (%s))"
	" SELECT 1 k, oid t, 0::oid n, nspname::text a, relname::text b, pg_catalog.pg_table_is_visible(oid)::int::text c, 0 i FROM o"
	" UNION ALL SELECT 2, attrelid, attnum::int::oid, attname::text, format_type(y.b, CASE typtype WHEN 'd' THEN typtypmod ELSE atttypmod END) || CASE WHEN attnotnull OR typnotnull THEN ' not null' ELSE '' END,"
	" array_to_string(ARRAY(SELECT enumlabel::text FROM pg_catalog.pg_enum WHERE enumtypid = y.b ORDER BY enumsortorder), '|'), attnum"
	" FROM pg_catalog.pg_attribute JOIN pg_catalog.pg_type p ON p.oid = atttypid, LATERAL (SELECT CASE typtype WHEN 'd' THEN typbasetype ELSE p.oid END b) y WHERE attrelid IN (SELECT oid FROM o) AND attnum > 0 AND NOT attisdropped"
	" UNION ALL SELECT 3, indrelid, indexrelid, k::text, '', CASE to_jsonb(x)->>'indnullsnotdistinct' WHEN 'true' THEN '1' ELSE '0' END, j::int FROM pg_catalog.pg_index x, unnest(indkey::int[]) WITH ORDINALITY u(k, j) WHERE indisunique AND indpred IS NULL AND indexprs IS NULL AND j <= indnkeyatts AND indrelid IN (SELECT oid FROM o)"
	" UNION ALL SELECT 4, conrelid, oid, k::text, confrelid::text, r::text, j::int FROM pg_catalog.pg_constraint, unnest(conkey, confkey) WITH ORDINALITY u(k, r, j) WHERE contype = 'f' AND conrelid IN (SELECT oid FROM o) AND confrelid IN (SELECT oid FROM o) ORDER BY 1, 2, 3, 7",
};

/* ClickHouse, whose databases are its schemas; its words come with the names */
static const char *const ch[] = {
	"SELECT s, t, k, p, c, d FROM (SELECT database s, table t, if((database, table) IN (SELECT database, name FROM system.tables WHERE engine LIKE '%View'), 'V', 'T') k, 'c' p, name c, type d, position n"
	" FROM system.columns WHERE lower(database) <> 'information_schema' UNION ALL SELECT '', currentDatabase(), 'H', '', '', '', 0 UNION ALL SELECT '', name, 'D', '', '', '', 0 FROM system.databases) ORDER BY s, t, k, n",
	"SELECT '', name, 'B', '', '', '' FROM system.functions UNION ALL SELECT '', name, 'f', '', '', '' FROM system.table_functions"
	" UNION ALL SELECT DISTINCT '', arrayJoin(splitByChar(' ', lower(keyword))) w, 'K', '', '', '' FROM system.keywords WHERE match(w, '^[a-z_][a-z0-9_]*$') ORDER BY 2, 3",
};

static const char *const *const all[] = { [DB_TDS] = ms, [DB_PG] = pg, [DB_DB2] = db2, [DB_ORA] = ora, [DB_CH] = ch };
static const int count[] = { [DB_TDS] = sizeof ms / sizeof *ms, [DB_PG] = sizeof pg / sizeof *pg, [DB_DB2] = sizeof db2 / sizeof *db2, [DB_ORA] = sizeof ora / sizeof *ora, [DB_CH] = sizeof ch / sizeof *ch };

const char *names_query(int kind, int i, const char *schema)
{
	static char q[1024];   /* Db2 for i's: a schema's literal has 130 bytes at most */
	if (i >= count[kind]) return NULL;
	return kind == DB_DB2 ? snprintf(q, sizeof q, all[kind][i], schema), q : all[kind][i];
}

int names_take(Names *n, Str *out)
{
	char *f[6], *was[3] = { "", "", "" };
	size_t len = out->n ? net_plain(out->s, out->n) : 0;   /* the layout's marks (net.h) */
	char *p = out->s, *z = p + len, *head = NULL;
	for (char *e; p < z && (e = memchr(p, '\n', (size_t)(z - p))); p = e + 1) {
		int k = 0;
		*e = 0;
		for (char *t = p; k < 6 && t; k++) f[k] = t, t = strchr(t, '\t') ? strchr(t, '\t') + 1 : NULL;
		if (k < 6) continue;   /* no row: the client's own words */
		if (!head) { head = p; continue; }   /* the header's */
		for (int i = 0; i < 6; i++) {
			f[i][i < 5 ? f[i + 1] - f[i] - 1 : e - f[i]] = 0;
			f[i][net_unesc(f[i], strlen(f[i]))] = 0;   /* a tab in a name came escaped */
			if (!strcmp(f[i], " ")) *f[i] = 0;   /* Oracle has no empty text */
		}
		if (strcmp(f[0], was[0]) || strcmp(f[1], was[1]) || strcmp(f[2], was[2])) {   /* an object's first row; an 'r' part is its type */
			size_t at = n->s.n;
			if (str_add(&n->at, (const char *)&at, sizeof at) || str_add(&n->s, f[2], 1) || str_add(&n->s, f[0], strlen(f[0]) + 1)
			    || str_add(&n->s, f[1], strlen(f[1]) + 1) || str_add(&n->s, *f[3] == 'r' ? f[5] : "", *f[3] == 'r' ? strlen(f[5]) + 1 : 1)) return -1;
			memcpy(was, f, sizeof was);
		}
		if (*f[3] && *f[3] != 'r' && *f[4] && (str_add(&n->s, f[3], 1) || str_add(&n->s, f[4], strlen(f[4]) + 1) || str_add(&n->s, f[5], strlen(f[5]) + 1))) return -1;
	}
	return 0;
}

int names_at(const Names *n, size_t i, SqlName *o)
{
	if (i >= n->at.n / sizeof(size_t)) return 0;
	const char *p = n->s.s + ((const size_t *)(const void *)n->at.s)[i];
	*o = (SqlName){ .kind = *p, .schema = p + 1 };
	o->name = o->schema + strlen(o->schema) + 1, o->type = o->name + strlen(o->name) + 1;
	return 1;
}

int names_each(const Names *n, const char *name, void (*fn)(void *ctx, const SqlName *o), void *ctx)
{
	SqlName o;
	int got = 0;
	for (size_t i = 0; names_at(n, i, &o); i++) {
		if (name && strcasecmp(o.name, name)) continue;
		const char *p = o.type + strlen(o.type) + 1, *z = i + 1 < n->at.n / sizeof(size_t) ? n->s.s + ((const size_t *)(const void *)n->at.s)[i + 1] : n->s.s + n->s.n;
		fn(ctx, &o), got++;
		if (name) for (; p < z; p = o.type + strlen(o.type) + 1) o.pkind = *p, o.part = p + 1, o.type = o.part + strlen(o.part) + 1, fn(ctx, &o), got++;
	}
	return got;
}

void names_free(Names *n)
{
	str_free(&n->s), str_free(&n->at);
}
