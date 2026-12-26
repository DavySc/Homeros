const std = @import("std");
const Point = struct { x: i32, y: i32 };
const E = error{ Bad, Worse };
const Color = enum(u8) { red, green = 5, blue };
const Tagged = union(enum) { int: i64, pt: Point, none: void };
const Packed = packed struct { a: u3, b: u5, c: bool, d: u7 };
const Ext = extern struct { a: u8, b: u32 };
fn g(fail: bool) E!u16 { return if (fail) error.Worse else 9; }
fn h(fail: bool) E!void { if (fail) return error.Bad; }
var global: u32 = 1234;
fn f(s: []const u8, sl: []i64, o: ?u32, no: ?u32, p: ?Point, bad: E!u16, good: E!u16, a: [3]u8) usize {
    var t: usize = s.len + sl.len + a[0];
    var u1v: u1 = 1; var u3v: u3 = 5; var u24v: u24 = 0xabcdef; var i7v: i7 = -3; var u128v: u128 = (1 << 100) + 7; var i128v: i128 = -5;
    var f16v: f16 = 1.5; var f32v: f32 = 2.5; var f64v: f64 = -3.25; var f80v: f80 = 4.5; var f128v: f128 = 5.5;
    var col: Color = .green; var tg: Tagged = .{ .pt = .{ .x = 1, .y = 2 } }; var tg2: Tagged = .none;
    var pk: Packed = .{ .a = 5, .b = 17, .c = true, .d = 100 }; var ex: Ext = .{ .a = 1, .b = 2 };
    var optp: ?*Point = null; var pt: Point = .{ .x = 8, .y = 9 }; var optp2: ?*Point = &pt; var ptr: *Point = &pt;
    var str: [:0]const u8 = "zero"; var cstr: [*:0]const u8 = "cstr"; var many: [*]const i64 = sl.ptr;
    var empty: []const u8 = ""; var nonascii: []const u8 = "h\xc3\xa9 \"q\"\n"; var long: []const u8 = "01234567890123456789012345678901234567890123456789012345678901234567890123456789";
    var slsl: []const []const u8 = &.{ "ab", "cd" }; var osl: ?[]const u8 = "opt"; var onull: ?[]const u8 = null;
    var eopt: E!?u32 = 5; var oo: ??u32 = @as(?u32, null); var ev: E!void = h(true); var err: E = error.Bad; var anyerr: anyerror = error.Worse;
    var b: bool = true; var tup = .{ @as(u8, 1), @as(i32, -2) }; var arr2: [2][2]u16 = .{ .{ 1, 2 }, .{ 3, 4 } }; var vec: @Vector(4, i32) = .{ 1, 2, 3, 4 };
    var us: usize = 42; var is: isize = -42; var ch: u8 = 'A'; var i8v: i8 = -8; var u16v: u16 = 65000; var cint: c_int = -1;
    var ps: []Point = @constCast(&[_]Point{ .{ .x = 1, .y = 2 }, .{ .x = 3, .y = 4 } }); var u0v: u0 = 0; var vd: void = {};
    _ = .{ &u1v, &u3v, &u24v, &i7v, &u128v, &i128v, &f16v, &f32v, &f64v, &f80v, &f128v, &col, &tg, &tg2, &pk, &ex, &optp, &optp2, &ptr, &str, &cstr, &many, &empty, &nonascii, &long, &slsl, &osl, &onull, &eopt, &oo, &ev, &err, &anyerr, &b, &tup, &arr2, &vec, &us, &is, &ch, &i8v, &u16v, &cint, &ps, &u0v, &vd };
    if (o) |v| t += v;
    if (no) |v| t += v;
    if (p) |q| t += @intCast(q.y);
    if (bad) |v| t += v else |_| t += 1;
    if (good) |v| t += v else |_| t += 1;
    global += 1;
    return t + global;
}
pub fn main() void {
    var nums = [_]i64{ 10, -20, 30 };
    std.debug.print("{}\n", .{f("hello", nums[0..], 7, null, .{ .x = 5, .y = 6 }, g(true), g(false), .{ 1, 2, 3 })});
}
