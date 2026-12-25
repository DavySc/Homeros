if schema_id('rv') is null exec('create schema rv')
go
drop synonym if exists rv.s1; drop synonym if exists rv.s2; drop synonym if exists rv.loopa; drop synonym if exists rv.loopb; drop synonym if exists rv.far;
drop procedure if exists rv.p1; drop function if exists rv.fval; drop function if exists rv.ftab; drop view if exists rv.v1;
drop table if exists rv.t1; drop table if exists rv.[a]]b]; drop table if exists rv.[sel ect]; drop sequence if exists rv.sq; drop table if exists rv.zlast
go
create table rv.t1 (id int not null, name nvarchar(10), [c]]d] int, [order] int)
create table rv.[a]]b] ([x y] int, plain int)
create table rv.[sel ect] (k int)
go
create view rv.v1 as select id, name from rv.t1
go
create procedure rv.p1 @id int, @name nvarchar(5) = null as select 1
go
create function rv.fval (@x int) returns int as begin return 1 end
go
create function rv.ftab (@y int) returns table as return select id, name from rv.t1
go
create synonym rv.s1 for rv.t1
create synonym rv.s2 for rv.s1
create synonym rv.loopa for rv.loopb
create synonym rv.loopb for rv.loopa
create synonym rv.far for msdb.dbo.sysjobs
create sequence rv.sq as int
create table rv.zlast (i int)
