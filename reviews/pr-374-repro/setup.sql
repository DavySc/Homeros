-- SQL Server, each block a batch of its own (sqlcmd -Q), database rv:
create database rv
create table t (a int, b int, c varchar(max)); insert t values (1,1,'x'),(2,2,'y'); create table u (a int); insert u values (1),(2),(3); create sequence dbo.s start with 1; create table tx (a int, c text); insert tx values (1,'hello');
create schema s2
create table s2.t (a int, b int); insert s2.t values (100, 1), (200, 2), (300, 3);
create queue q1; create queue q2; create service sv1 on queue q1 ([DEFAULT]); create service sv2 on queue q2 ([DEFAULT]);
declare @h uniqueidentifier; begin dialog @h from service sv1 to service 'sv2' on contract [DEFAULT] with encryption = off; send on conversation @h ('hi');
-- the text pointer for WRITETEXT: select convert(varchar(40), textptr(c), 1) from tx
-- PostgreSQL:
-- create table rvt (a int, c text); insert into rvt values (1, 'x'), (2, ''''); create table rvu (a int, c text); insert into rvu values (1,'p'),(2,'q'),(3,'r'); create sequence rvs;
