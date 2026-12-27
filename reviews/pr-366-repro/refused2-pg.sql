-- PostgreSQL 17, PR 366 at fb9a33eb: offers still refused (table of refused-pg.sql)
-- a type of two words after :: is cut at its last word: "running total of precision", "previous zone"
select region, qty::double precision, sum(qty::double) over (partition by region order by sold_on rows between unbounded preceding and current row) as running_precision from sales order by region, sold_on;
select region, sold_on::timestamp with time zone, lag(sold_on::timestamp with time) over (partition by region order by sold_on) as previous_zone from sales order by region, sold_on;
-- taken, but another value: character is char(1)
select region, note::character varying, lag(note::character) over (partition by region order by sold_on) as previous_varying from sales order by region, sold_on;
-- new with fb9a33eb: the alias after WITH TIME ZONE is read into the value (071338ac wrote lag(sold_on::timestamp with time zone))
select region, lag(sold_on::timestamp with time zone tz) over (partition by region order by sold_on) as previous_sold_on, sold_on::timestamp with time zone tz from sales order by region, sold_on;
