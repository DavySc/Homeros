const std = @import("std");
pub fn main() void {
    var long: []const u8 = "01234567890123456789012345678901234567890123456789012345678901234567890123456789";
    var short: u32 = 7; var char: u8 = 'c'; var float: f32 = 1.5; var int: i32 = -1; var unsigned: u32 = 3;
    var name: []const u8 = "0123456789012345678901234567890123456789012345678901234567890123456789"; var quote: []const u8 = "a\"b";
    _ = .{ &long, &short, &char, &float, &int, &unsigned, &name, &quote };
    std.debug.print("{s}\n", .{long});
}
