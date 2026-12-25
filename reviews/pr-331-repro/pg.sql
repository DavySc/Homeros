create schema if not exists sc2; create schema if not exists "Mixed Schema";
create table if not exists sc2."Order" ("Group" int, "MiXed" int, plain int);
create table if not exists sc2.twin (theirs int); create table if not exists twin (mine int);
create table if not exists "Mixed Schema"."Tab""q" ("a b" int, "user" int, "limit" int, "name" int, "key" int, ok_col int);
create table if not exists arr (tags int[], idx int, n int);
create table if not exists "window" ("end" int, "offset" int, "analyse" int, "public" int);
create table if not exists "user" (id int);
create table if not exists sc2."public" (id int);
