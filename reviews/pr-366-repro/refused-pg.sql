-- PostgreSQL 17: each statement is the query plus one offer of PR 366 at 071338ac; all are refused
create table sales (region text, city text, sold_on date, amount numeric(10,2), qty int, note text);
insert into sales values ('N','a','2026-01-01',10,1,'x'),('N','b','2026-01-02',20,2,'y'),('Z','a','2026-01-01',5,3,null);
-- an aggregate and no GROUP BY: "running total of count(*)", "running total of amount", "row number"
select count(*), sum(count(*)) over (order by sold_on rows between unbounded preceding and current row) as running_count from sales;
select count(*), sum(amount) over (order by sold_on rows between unbounded preceding and current row) as running_amount from sales;
select count(*), row_number() over (order by sold_on) as row_no from sales;
-- an item that ends in a name after LIKE, COLLATE, AT TIME ZONE: "running total of city", "previous "C"", "previous note"
select region, note like city, sum(note like) over (partition by region order by sold_on rows between unbounded preceding and current row) as running_city from sales order by region, sold_on;
select region, note collate "C", lag(note collate) over (partition by region order by sold_on) as "previous_C" from sales order by region, sold_on;
select region, sold_on at time zone note, lag(sold_on at time zone) over (partition by region order by sold_on) as previous_note from sales order by region, sold_on;
-- a truth value summed: "running total of qty = 1 and amount > qty"
select region, qty = 1 and amount > qty, sum(qty = 1 and amount > qty) over (partition by region order by sold_on rows between unbounded preceding and current row) as running_qty from sales order by region, sold_on;
