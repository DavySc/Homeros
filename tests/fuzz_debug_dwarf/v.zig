const E = error{ Bad, Worse };
const P = packed struct { a: u3, b: u5, c: bool };
fn f(o: ?u32, r: E!u16, s: []const u8, p: P) u32 {
    var t: u32 = @intCast(s.len);
    if (o) |v| t += v;
    if (r) |v| t += v else |_| t += 1;
    return t + p.a;
}
pub export fn _start() callconv(.c) noreturn {
    const x = f(7, error.Worse, "hi", .{ .a = 5, .b = 17, .c = true });
    asm volatile ("syscall" : : [n] "{rax}" (60), [c] "{rdi}" (x));
    unreachable;
}
