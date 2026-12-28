\set ON_ERROR_STOP 0
select sum(upper(cast(qty as int)::text)) over () from sales;
select sum(upper(cast(qty as int))) over (partition by region) as total_u from sales;
select sum(concat(region, cast(qty as int))) over (partition by region) as total_c from sales;
select qty varying from sales limit 1;
select sum(-qty::int) over (partition by region) as total_neg, sum(qty::text::int) over () b, sum(abs(cast(qty as int))) over () ab from sales limit 1;
