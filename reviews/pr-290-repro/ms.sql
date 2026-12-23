create database rvdb;
GO
use rvdb;
GO
create table dbo.t (a int);
GO
create view dbo.[v]]x] as select 1 as a;
GO
create view dbo.[my view] as select 2 as a;
GO
create procedure dbo.[it's] as select 3;
GO
create procedure dbo.enc with encryption as select 4;
GO
create schema [s.t];
GO
create view [s.t].[a.b] as select 5 as a;
GO
create function dbo.fn(@a int) returns int as begin return @a end;
GO
