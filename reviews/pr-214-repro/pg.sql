create or replace function f(a int) returns int language plpgsql as $$
begin
    if a > 1 then
        return a * 2;
    end if;
    return 0;
end;
$$;
select a::text, b from t limit 5;
