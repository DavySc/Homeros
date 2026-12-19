drop procedure if exists dbo.hkp258, dbo.[My proc], hkenc, lowerp, cmtp, oralter, [we]]ird], alterp
drop function if exists dbo.hkf258, dbo.hktvf
drop view if exists dbo.hkv258
drop table if exists hkt258
go
create procedure dbo.hkp258 @a int = 1 as select @a as a
go
create function dbo.hkf258(@x int) returns int as begin return @x + 1 end
go
create function dbo.hktvf(@x int) returns table as return select @x as x
go
create view dbo.hkv258 as select 1 as one
go
create procedure dbo.[My proc] as select 'it''s' as q
go
create table hkt258(a int)
go
create procedure hkenc with encryption as select 1
go
    create   proc lowerp as select 'create procedure' as s
go
/* create procedure fake */
-- another
	CREATE /* in between */ PROCEDURE cmtp as select 3
go
Create Or Alter Procedure oralter as select 4
go
create procedure [we]]ird] as select 5
go
create procedure alterp as select 6
go
alter procedure alterp as select 7
go
if db_id('hk258db') is null create database hk258db
go
use hk258db
go
create or alter procedure dbo.other as select db_name() as db
go
create or alter procedure dbo.hkp258 as select 'the one in hk258db' as w
go
use master
