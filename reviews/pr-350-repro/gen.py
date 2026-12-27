#!/usr/bin/env python3
"""gen.py: the files bench.c times, into the current directory."""
import json
proc = """CREATE OR ALTER PROCEDURE dbo.p%d (@a int, @b nvarchar(50))
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @x int = (SELECT COUNT(*) FROM dbo.t WHERE a = @a);
    IF @x > 0
    BEGIN
        SELECT o.id, o.name, CASE WHEN o.total > 100 THEN 'big' ELSE 'small' END AS size,
               COALESCE(o.note, CONCAT(o.name, ' (', CAST(o.id AS varchar(10)), ')')) AS label
          FROM dbo.orders AS o
          JOIN dbo.customers AS c ON c.id = o.customer_id
         WHERE o.created >= DATEADD(day, -30, GETDATE())
           AND (o.status IN (1, 2, 3) OR c.vip = 1);
    END
    ELSE
    BEGIN
        BEGIN TRY
            INSERT INTO dbo.log (msg) VALUES (CONCAT('none for ', @b));
        END TRY
        BEGIN CATCH
            THROW;
        END CATCH
    END
END
GO

"""
n = 4_600_000 // len(proc)
open('real.sql', 'w').write(''.join(proc % i for i in range(n)))
open('blocks.sql', 'w').write('BEGIN x END\n' * (4_600_000 // 12))
src = open('/home/claude/w350/src/lsp/lsp.c').read()
open('big.c', 'w').write(src * 50)
open('nums.c', 'w').write('int a[] = {\n' + ''.join(f'{k},\n' for k in range(240000)) + '};\nint f(int x) { return (a[x]); }\n')
open('big.json', 'w').write(json.dumps([{"id": k, "tags": ["a", "b", {"c": [1, 2, [3]]}], "o": {"p": {"q": [k]}}} for k in range(60000)], indent=1))
