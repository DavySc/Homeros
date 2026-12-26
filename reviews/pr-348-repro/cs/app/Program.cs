using System;
class MyEx : Exception {}
enum Color { Red, Green }
struct P { public int X, Y; }
class Program {
    static int Inner(int a) {
        int b = a + 1;
        return b;
    }
    static void Vals(string mode) {
        double d = 0.1 + 0.2;
        float f = 1.5f;
        char c = 'é';
        string longs = new string('x', 100);
        string s64 = new string('y', 64);
        string s63 = new string('z', 63);
        Color col = Color.Green;
        decimal m = 12.5m;
        P p = new P { X = 1, Y = 2 };
        int? ni = 5;
        object o = null;
        long big = long.MinValue;
        ulong ubig = ulong.MaxValue;
        sbyte sb = -3;
        bool t = true;
        Console.WriteLine("vals");
    }
    static void Main(string[] args) {
        string mode = args.Length > 0 ? args[0] : "";
        if (mode == "vals") Vals(mode);
        int r = Inner(1);
        r += Inner(2);
        r += L.Lib.Twice(r);
        Console.WriteLine("r " + r);
        if (mode == "ex") throw new Exception();
        if (mode == "myex") throw new MyEx();
        if (mode == "long") throw new ArgumentOutOfRangeException("index");
        if (mode == "nre") { string z = null; Console.WriteLine(z.Length); }
        if (mode == "flood") while (true) Console.WriteLine("flooding the output pipe with lines");
        if (mode == "spin") while (true) System.Threading.Thread.Sleep(50);
        if (mode == "read") Console.WriteLine("read: " + Console.ReadLine());
        if (mode == "caught") { try { throw new MyEx(); } catch (MyEx) { Console.WriteLine("caught"); } }
        Console.WriteLine("end");
    }
}
