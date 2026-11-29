#nullable enable
#pragma warning disable CS8618
#define TRACE2
using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Threading.Tasks;
using static System.Math;
using Dict = System.Collections.Generic.Dictionary<string, int>;
global using global::System.Text;

[assembly: InternalsVisibleTo("Tests")]

namespace Review.Probe;

/// <summary>
/// A point. <see cref="Shape"/> and <paramref name="x"/>.
/// </summary>
/// <typeparam name="T">number</typeparam>
public readonly record struct Point<T>(T X, T Y) where T : struct, IComparable<T>;

public abstract record Shape(string Name)
{
    public abstract double Area { get; }
    public virtual string Describe() => $"{Name} of area {Area:F2} and {{braces}}";
}

public sealed record Circle(double R) : Shape("circle")
{
    public override double Area => PI * R * R;
}

public interface IRepo<in TKey, out TValue> where TKey : notnull
{
    TValue? Find(TKey key);
    static abstract int Count { get; }
    void Log(string s) { Console.WriteLine(s); }
}

[Flags]
public enum Mode : byte { None = 0, Read = 1 << 0, Write = 1 << 1, All = Read | Write }

public delegate TResult Fn<in T, out TResult>(T arg);

public unsafe struct Buf
{
    public fixed byte Data[16];
    public int* P;
}

file static class Ext
{
    public static bool IsEmpty<T>(this IEnumerable<T>? xs) => xs is null || !xs.Any();
    extension(string s) { public int Twice => s.Length * 2; }
}

public partial class Engine<T>(int size, ILogger? log = null) : IDisposable, IAsyncDisposable
    where T : class, new()
{
    private const int Max = 0x7FFF_FFFF;
    private static readonly int[] primes = [2, 3, 5, 7, .. more];
    private readonly Dictionary<string, List<T>> map = new();
    public required string Id { get; init; }
    public event EventHandler<EventArgs>? Changed;
    public T this[int i] { get => items[i]; set => items[i] = value ?? throw new ArgumentNullException(nameof(value)); }
    public int Size { get; private set; } = size;
    public string Verbatim = @"C:\path\""quoted""";
    public string Raw = """
        {"json": [1, 2, 3], "s": "x"}
        """;
    public string RawInterp = $$"""
        { "v": {{size + 1}}, "t": "{{typeof(T).Name}}" }
        """;
    public char C = '\u00e9', Q = '\'';
    public decimal D = 1_000.50m; public float F = 1e-3f; public ulong U = 0b1010_0101UL;

    ~Engine() { Dispose(false); }

    public static Engine<T> operator +(Engine<T> a, Engine<T> b) => a;
    public static implicit operator int(Engine<T> e) => e.Size;
    public static explicit operator checked long(Engine<T> e) => e.Size;

    public async Task<int> RunAsync(IAsyncEnumerable<T> src, CancellationToken ct = default)
    {
        var n = 0;
        await foreach (var x in src.WithCancellation(ct).ConfigureAwait(false))
        {
            if (x is not null and { } y) n++;
            else continue;
        }
        await using var d = new Engine<T>(1) { Id = "x" };
        using (var s = new System.IO.MemoryStream())
        {
            lock (map) { checked { n += 1; } unchecked { n -= 1; } }
        }
        return n;
    }

    public string Classify(object? o) => o switch
    {
        null => "null",
        int i when i > 0 => "positive",
        int and < 0 => "negative",
        string { Length: > 3 } s => s[..3] + s[^1],
        (int a, int b) => $"{a},{b}",
        Point<int> { X: 0, Y: var y } => $"on axis {y}",
        IEnumerable<int> xs and [1, .., var last] => last.ToString(),
        Circle(var r) c => $"{c.Name} {r,8:F1} {(r > 1 ? "big" : "small")}",
        _ => throw new NotSupportedException($@"no ""{o.GetType()}"" here"),
    };

    public IEnumerable<(string Key, int Count)> Query(IEnumerable<string> words)
    {
        var q = from w in words
                where w.Length > 2
                let u = w.ToUpperInvariant()
                group u by u[0] into g
                orderby g.Key descending, g.Count()
                join p in primes on g.Count() equals p into ps
                select (Key: g.Key.ToString(), Count: g.Count());
        foreach (var (k, c) in q) yield return (k, c);
        yield break;
    }

    public ref readonly int Find(in int[] xs, scoped ref int idx, out bool ok, params ReadOnlySpan<int> rest)
    {
        ok = xs?.Length > 0 && xs[0] is var first && first >= default(int);
        Span<int> tmp = stackalloc int[4];
        int? maybe = null; maybe ??= 3;
        Func<int, int, int> add = static (a, b) => a + b;
        var typed = int (int a) => a * 2;
        int Local(int v) => v << 2 >>> 1;
        goto done;
    done:
        try { _ = checked(xs![idx]); }
        catch (IndexOutOfRangeException e) when (e.Message.Contains("x")) { throw; }
        catch { }
        finally { idx = 0; }
        do { idx++; } while (idx < 3);
        for (int i = 0, j = 1; i < j; i++, j--) { if (i == 2) break; }
        switch (idx) { case 1: case 2 when ok: break; default: return ref xs[0]; }
        return ref xs[idx];
    }

#if DEBUG && !TRACE2
    [Conditional("DEBUG"), Obsolete("old", error: true)]
    private void Dump<[DynamicallyAccessedMembers(All)] U>([CallerMemberName] string? who = null) { }
#elif NET9_0_OR_GREATER
    private void Dump() { }
#else
#error unsupported
#endif

    #region Disposal
    protected virtual void Dispose(bool disposing) { /* nothing */ }
    public void Dispose() { Dispose(true); GC.SuppressFinalize(this); }
    public ValueTask DisposeAsync() => default;
    #endregion

    private T[] items = new T[size];
    private object @class = new { A = 1, B = "two" };
    private dynamic dyn = typeof(Dictionary<,>);
    private nint native = sizeof(int);
    private delegate*<int, void> fp;
}

public interface ILogger { }

internal class Program
{
    [STAThread]
    static async Task<int> Main(string[] args)
    {
        // TODO: a note
        var e = new Engine<object>(args.Length) { Id = "main" };
        Console.WriteLine(e.Classify((1, 2)) + nameof(Engine<object>.Size));
        return await e.RunAsync(null!);
    }
}
