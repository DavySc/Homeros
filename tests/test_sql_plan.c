/* requirements (design/FEATURES.md): F5.3 */
/* SQL Server's showplan XML as a tree (src/sql/plan.c): the plans
   tests/fuzz_sql_plan/ holds, four from the test server (SET SHOWPLAN_XML
   and SET STATISTICS XML, SQL Server 2022) and one written by hand (two
   threads' actual rows summed, a rebind, a warning as an attribute and as
   an element, an estimate 100 times off, a missing index's three column
   groups, entities, a statement with no plan), each against its lines. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "../src/sql/plan.h"

static const struct { const char *file, *want; } T[] = {
	{ "synthetic",
		"Query 1: Query cost (relative to the batch): 75%\n"
		"select a from t where b = 'x'\n"
		"Cost  Est rows  Act rows  Operator\n"
		"  0%         2            SELECT\n"
		" 67%         2        42    ! Nested Loops (Inner Join)   NoJoinPredicate\n"
		" 33%         2       200      ! Table Scan  [t]   estimate off by 100x\n"
		"Missing Index (Impact 50.5): CREATE NONCLUSTERED INDEX [<Name of Missing Index, sysname,>] ON [s].[t] ([b],[c]) INCLUDE ([a],[e])\n"
		"\n"
		"Query 2: Query cost (relative to the batch): 0%\n"
		"set nocount on\n"
		"Cost  Est rows  Operator\n"
		"  0%         0  SET ON/OFF\n"
		"\n"
		"Query 3: Query cost (relative to the batch): 25%\n"
		"select 1\n"
		"Cost  Est rows  Operator\n"
		"  0%         1  ! SELECT   SpillToTempDb\n"
		"100%         1    Constant Scan\n"
		"\n" },
	{ "actual-warning",
		"Query 1: Query cost (relative to the batch): 100%\n"
		"select t from #o where v = 3\n"
		"Cost  Est rows  Act rows  Operator\n"
		"  0%      2000            ! SELECT   PlanAffectingConvert\n"
		"100%      2000      1501    Clustered Index Scan  [#o].[PK__#o________3213E83F97CBCE70]\n"
		"\n" },
	{ "missing-index",
		"Query 1: Query cost (relative to the batch): 100%\n"
		"select c, sum(t) from dbo.po where c between 3 and 9 and v = '4' group by c\n"
		"Cost  Est rows  Operator\n"
		"  0%       7.0  SELECT\n"
		"  0%       7.0    Compute Scalar\n"
		"  0%       7.0      Stream Aggregate (Aggregate)\n"
		" 26%      69.8        Sort\n"
		" 74%      69.8          Clustered Index Scan  [po].[PK__po__3213E83F34CC24A0]\n"
		"Missing Index (Impact 95.1436): CREATE NONCLUSTERED INDEX [<Name of Missing Index, sysname,>] ON [dbo].[po] ([v],[c]) INCLUDE ([t])\n"
		"\n" },
	{ "no-statistics",   /* a warning's reason is the element under Warnings, not its ColumnReference (PR 230's review) */
		"Query 1: Query cost (relative to the batch): 100%\n"
		"select x.a from nst x join nst y on x.b = y.b where x.a = 5 option (use hint('FORCE_LEGACY_CARDINALITY_ESTIMATION'))\n"
		"Cost  Est rows  Operator\n"
		"  0%   1458120  SELECT\n"
		" 40%   1458120    Merge Join (Inner Join)\n"
		" 53%     12405      Sort\n"
		"  2%     12405        ! Table Scan  [nst]   ColumnsWithNoStatistics\n"
		"  2%      1175      Sort\n"
		"  2%      1175        ! Table Scan  [nst]   ColumnsWithNoStatistics\n"
		"\n" },
	{ "estimated",
		"Query 1: Query cost (relative to the batch): 100%\n"
		"select o.name, count(*) from sys.objects o join sys.columns c on c.object_id = o.object_id where o.type = 'U' group by o.name order by 2 desc\n"
		"Cost  Est rows  Operator\n"
		"  0%      11.0  SELECT\n"
		" 10%      11.0    Sort\n"
		"  0%      11.0      Compute Scalar\n"
		"  0%      11.0        Stream Aggregate (Aggregate)\n"
		"  0%       119          Nested Loops (Left Outer Join)\n"
		"  0%       118            Nested Loops (Inner Join)\n"
		" 10%      11.0              Sort\n"
		"  5%      11.0                Filter\n"
		" 33%      11.0                  Clustered Index Scan  [sysschobjs].[clst]\n"
		"  0%       118              Filter\n"
		" 21%       118                Index Seek  [syscolpars].[nc]\n"
		" 20%       118            Clustered Index Seek  [sysobjvalues].[clst]\n"
		"\n" },
};

int main(void)
{
	static char x[1 << 16];
	for (size_t i = 0; i < sizeof T / sizeof *T; i++) {
		char p[128];
		snprintf(p, sizeof p, "tests/fuzz_sql_plan/%s", T[i].file);
		FILE *f = fopen(p, "rb");
		size_t n = f ? fread(x, 1, sizeof x, f) : 0;
		Str o = { 0 };
		CHECK(f && !fclose(f) && n < sizeof x && !plan_ms(x, n, &o) && o.n == strlen(T[i].want) && !memcmp(o.s, T[i].want, o.n));
		if (o.n != strlen(T[i].want) || memcmp(o.s, T[i].want, o.n)) fprintf(stderr, "%s:\n%.*s", p, (int)o.n, o.s);
		str_free(&o);
	}
	Str o = { 0 };   /* an operator with no PhysicalOp and an empty LogicalOp: no name (PR 233's fuzzer) */
	CHECK(!plan_ms(x, (size_t)sprintf(x, "<StmtSimple StatementText=\"s\" StatementSubTreeCost=\"1\"><RelOp LogicalOp=\"\" EstimatedTotalSubtreeCost=\"1\"></RelOp></StmtSimple>"), &o) && memmem(o.s, o.n, "100%", 4));
	str_free(&o);
	return 0;
}
