-- SQL Server 2022: refused (Msg 8120, 8120, 141)
create table sales (region nvarchar(20), city int, sold_on datetime2(0), [Unit Price] money, qty int);
go
select count(*), sum(count(*)) over (order by sold_on rows between unbounded preceding and current row) as running_count from sales;
go
select count(*), row_number() over (order by sold_on) as row_no from sales;
go
declare @x int; select @x = qty, sum(qty) over (order by sold_on rows between unbounded preceding and current row) as running_@x from sales order by sold_on;
go
